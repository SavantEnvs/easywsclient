// Fuzzes everything easywsclient takes from a WebSocket *server*: the bytes of the HTTP upgrade
// reply (status line, headers) parsed in from_url(), then the frame stream parsed by
// poll()/dispatch() (_dispatchBinary: header, 16/64-bit length, mask, fragmentation, ping/close).
//
// The whole input is the server's byte stream, delivered through the in-process network of
// mock_net.cpp. Seeds carry a valid "HTTP/1.1 101 ...\r\n\r\n" prefix followed by frames.
#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

#include "easywsclient.hpp"
#include "mock_net.h"

using easywsclient::WebSocket;

namespace {
struct Sink {
    size_t bytes = 0;
    void operator()(const std::string& m) { bytes += m.size(); }
};
}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    // The mock delivers the stream through a socketpair buffer (~200 KiB); longer inputs would be
    // cut. Reject instead of truncating silently.
    if (size > 65536) return -1;
    mocknet::reset();
    mocknet::response.assign(reinterpret_cast<const char*>(data), size);

    WebSocket::pointer ws = WebSocket::from_url("ws://127.0.0.1:8080/chat");
    if (!ws) return 0;
    ws->send("hello");
    ws->sendPing();
    Sink sink;
    for (int i = 0; i < 64 && ws->getReadyState() != WebSocket::CLOSED; ++i) {
        ws->poll(0);
        ws->dispatch(sink);
    }
    ws->close();
    ws->poll(0);
    delete ws;
    mocknet::reset();
    return 0;
}
