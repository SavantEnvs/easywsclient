#include "mock_net.h"

#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

namespace mocknet {

std::string response;
bool half_close = true;

namespace {
int g_peer = -1;       // server end of the current connection
int g_client = -1;     // client fd number that connect() was given
dev_t g_client_dev;
ino_t g_client_ino;

struct IgnoreSigpipe {
    IgnoreSigpipe() { signal(SIGPIPE, SIG_IGN); }
} g_ignore_sigpipe;
}  // namespace

void reset() {
    if (g_peer >= 0) { close(g_peer); g_peer = -1; }
    // easywsclient leaks the socket when the handshake fails or when the WebSocket is deleted without
    // having seen EOF. Close it here, but only if the fd still is the very socket connect() created
    // (the library may already have closed it, and the number may since have been reused).
    if (g_client >= 0) {
        struct stat st;
        if (fstat(g_client, &st) == 0 && st.st_dev == g_client_dev && st.st_ino == g_client_ino &&
            S_ISSOCK(st.st_mode)) {
            close(g_client);
        }
        g_client = -1;
    }
}

std::string peer_read() {
    std::string out;
    if (g_peer < 0) return out;
    char buf[4096];
    for (;;) {
        ssize_t n = recv(g_peer, buf, sizeof buf, MSG_DONTWAIT);
        if (n <= 0) break;
        out.append(buf, (size_t)n);
    }
    return out;
}

}  // namespace mocknet

extern "C" {

int getaddrinfo(const char*, const char* service, const struct addrinfo*, struct addrinfo** res) {
    struct Block {
        struct addrinfo ai;
        struct sockaddr_in sa;
    };
    Block* b = (Block*)calloc(1, sizeof(Block));
    if (!b) return EAI_MEMORY;
    b->sa.sin_family = AF_INET;
    b->sa.sin_port = htons((uint16_t)(service ? atoi(service) : 0));
    b->sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    b->ai.ai_family = AF_INET;
    b->ai.ai_socktype = SOCK_STREAM;
    b->ai.ai_protocol = IPPROTO_TCP;
    b->ai.ai_addrlen = sizeof b->sa;
    b->ai.ai_addr = (struct sockaddr*)&b->sa;
    *res = &b->ai;
    return 0;
}

void freeaddrinfo(struct addrinfo* ai) { free(ai); }

int connect(int fd, const struct sockaddr*, socklen_t) {
    mocknet::reset();
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0) return -1;
    // Non-blocking so an oversized response is cut at the socket buffer instead of blocking.
    ssize_t off = 0;
    while ((size_t)off < mocknet::response.size()) {
        ssize_t n = send(sv[1], mocknet::response.data() + off, mocknet::response.size() - off,
                         MSG_DONTWAIT | MSG_NOSIGNAL);
        if (n <= 0) break;
        off += n;
    }
    if (mocknet::half_close) shutdown(sv[1], SHUT_WR);
    if (dup2(sv[0], fd) < 0) { close(sv[0]); close(sv[1]); return -1; }
    close(sv[0]);
    mocknet::g_peer = sv[1];
    mocknet::g_client = fd;
    struct stat st;
    fstat(fd, &st);
    mocknet::g_client_dev = st.st_dev;
    mocknet::g_client_ino = st.st_ino;
    return 0;
}

}  // extern "C"
