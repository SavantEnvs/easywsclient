// In-process stand-in for the network, used by the fuzz harnesses and the oracle test.
//
// easywsclient only ever talks to a server through hostname_connect() -> getaddrinfo()+socket()+connect().
// mock_net.cpp defines getaddrinfo/freeaddrinfo/connect in the executable (libc's are shadowed), so that
// connect() turns the freshly created client socket into one end of a socketpair. The other end already
// holds `response` (the bytes a "server" sends: HTTP upgrade reply + frames) and is half-closed for
// writing, so the client reads the bytes and then sees EOF. Everything the client sends stays readable
// from peer_read(). No threads, no real sockets, no DNS.
#pragma once
#include <string>

namespace mocknet {
extern std::string response; 
extern bool half_close;              // true (default): server shuts down its write side, client sees EOF after the bytes
         // what the next connect() will make the server send
void reset();                          // drop the previous connection (call before each iteration)
std::string peer_read();               // everything the client has sent so far
}
