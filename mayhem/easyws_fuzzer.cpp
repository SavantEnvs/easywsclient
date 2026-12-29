// Fuzzes WebSocket::from_url(): the URL (and Origin) parsing with sscanf into fixed buffers, then
// the connect and handshake. Ported from upstream's OSS-Fuzz harness (same target name); the network
// is the in-process stand-in of mock_net.cpp (every host resolves to a socketpair whose server end
// answers with a valid upgrade reply), so no input triggers real DNS or a real connection.
#include <stddef.h>
#include <stdint.h>

#include <string>

#include "easywsclient.hpp"
#include "mock_net.h"

using easywsclient::WebSocket;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    std::string str(reinterpret_cast<const char*>(data), size);
    mocknet::reset();
    mocknet::response = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n\r\n";
    WebSocket::pointer ws = WebSocket::from_url(str);
    if (ws) {
        ws->poll(0);
        delete ws;
    }
    mocknet::reset();
    // Same input as Origin header value.
    mocknet::response = "HTTP/1.1 101 Switching Protocols\r\n\r\n";
    ws = WebSocket::from_url_no_mask("ws://localhost:9/x", str);
    if (ws) delete ws;
    mocknet::reset();
    return 0;
}
