// Known-answer tests for easywsclient, run against the in-process network of mock_net.cpp (the
// upstream suite in test/ needs a node server and the npm `ws` package, which is not available
// offline). Each case scripts the server's bytes and asserts what the client delivers/sends.
// Prints "PASS <name>" / "FAIL <name>"; mayhem/test.sh counts those lines.
#include <stdio.h>
#include <stdint.h>

#include <string>
#include <vector>

#include "easywsclient.hpp"
#include "mock_net.h"

using easywsclient::WebSocket;

namespace {

const std::string kUpgrade = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n\r\n";

struct Collect {
    std::vector<std::string> msgs;
    void operator()(const std::string& m) { msgs.push_back(m); }
};

std::string frame(uint8_t b0, const std::string& payload, bool mask = false) {
    std::string f;
    f.push_back((char)b0);
    uint8_t m = mask ? 0x80 : 0;
    if (payload.size() < 126) {
        f.push_back((char)(m | payload.size()));
    } else {
        f.push_back((char)(m | 126));
        f.push_back((char)(payload.size() >> 8));
        f.push_back((char)(payload.size() & 0xff));
    }
    const char key[4] = {0x01, 0x02, 0x03, 0x04};
    if (mask) f.append(key, 4);
    for (size_t i = 0; i < payload.size(); ++i) f.push_back((char)(payload[i] ^ (mask ? key[i & 3] : 0)));
    return f;
}

int g_failed = 0;
void report(const char* name, bool ok) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) ++g_failed;
}

// Connect with the given server bytes and run poll/dispatch until closed. Returns messages.
bool run(const std::string& server_bytes, Collect& out, std::string* sent = nullptr, bool queue_send = false,
         bool keep_open = false) {
    mocknet::reset();
    mocknet::half_close = !keep_open;
    mocknet::response = server_bytes;
    WebSocket::pointer ws = WebSocket::from_url("ws://127.0.0.1:8080/chat");
    if (!ws) return false;
    if (queue_send) ws->send("hi");
    for (int i = 0; i < 8; ++i) {
        ws->poll(0);
        ws->dispatch([&out](const std::string& m) { out(m); });
    }
    if (sent) *sent = mocknet::peer_read();
    delete ws;
    mocknet::reset();
    mocknet::half_close = true;
    return true;
}

}  // namespace

int main() {
    {
        Collect c;
        bool ok = run(kUpgrade + frame(0x81, "hello"), c);
        report("text_frame", ok && c.msgs.size() == 1 && c.msgs[0] == "hello");
    }
    {
        Collect c;
        bool ok = run(kUpgrade + frame(0x81, "one") + frame(0x81, "two"), c);
        report("two_text_frames_in_order", ok && c.msgs.size() == 2 && c.msgs[0] == "one" && c.msgs[1] == "two");
    }
    {
        Collect c;
        bool ok = run(kUpgrade + frame(0x81, "secret", true), c);
        report("masked_frame_is_unmasked", ok && c.msgs.size() == 1 && c.msgs[0] == "secret");
    }
    {
        Collect c;
        std::string big(300, 'x');
        big[299] = 'y';
        bool ok = run(kUpgrade + frame(0x82, big), c);
        report("extended_16bit_length", ok && c.msgs.size() == 1 && c.msgs[0] == big);
    }
    {
        Collect c;
        bool ok = run(kUpgrade + frame(0x01, "foo") + frame(0x00, "bar") + frame(0x80, "baz"), c);
        report("fragmented_message_is_joined", ok && c.msgs.size() == 1 && c.msgs[0] == "foobarbaz");
    }
    {
        Collect c;
        std::string sent;
        bool ok = run(kUpgrade + frame(0x89, "pp"), c, &sent, false, true);
        // The client answers a ping with a masked pong (0x8a, 0x80|2, key, masked payload).
        const std::string pong = std::string("\x8a\x82\x12\x34\x56\x78", 6) + std::string{(char)('p' ^ 0x12), (char)('p' ^ 0x34)};
        bool pong_ok = sent.size() >= pong.size() && sent.find(pong) != std::string::npos;
        report("ping_is_answered_with_pong", ok && c.msgs.empty() && pong_ok);
    }
    {
        Collect c;
        std::string sent;
        bool ok = run(kUpgrade, c, &sent, true, true);
        const std::string request_line = "GET /chat HTTP/1.1\r\n";
        const std::string text = std::string("\x81\x82\x12\x34\x56\x78", 6) + std::string{(char)('h' ^ 0x12), (char)('i' ^ 0x34)};
        report("handshake_request_and_masked_send",
               ok && sent.compare(0, request_line.size(), request_line) == 0 &&
                   sent.find("Host: 127.0.0.1:8080\r\n") != std::string::npos &&
                   sent.find("Upgrade: websocket\r\n") != std::string::npos &&
                   sent.find(text) != std::string::npos);
    }
    {
        Collect c;
        bool ok = run("HTTP/1.1 404 Not Found\r\n\r\n", c);
        report("non_101_status_is_rejected", !ok);
    }
    {
        Collect c;
        std::string bad = frame(0x81, "never");
        bad[1] = (char)127;  // 64-bit length with the top bit set
        std::string len(8, '\xff');
        bool ok = run(kUpgrade + bad.substr(0, 2) + len + "zz", c);
        report("invalid_64bit_length_closes_without_delivery", ok && c.msgs.empty());
    }
    {
        mocknet::reset();
        WebSocket::pointer ws = WebSocket::from_url("http://example.com/");
        report("non_ws_url_is_rejected", ws == nullptr);
    }
    return g_failed == 0 ? 0 : 1;
}
