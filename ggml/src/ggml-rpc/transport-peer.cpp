// RPC transport over WebRTC data channels for browsers (LLMlet).
//
// Connections are provided by the embedding JavaScript (see libllmlet.js and
// llmlet.js in https://github.com/ktock/llmlet) which manages PeerJS
// connections. An endpoint is a PeerJS peer ID instead of host:port.

#include "transport.h"
#include "log.h"

#include <algorithm>
#include <cstring>

extern "C" {
    int send_peer(int, const void *, int);
    int recv_peer(int, void *, int);
    int connect_peer(void *, int);
    int accept_peer(void);
    void close_peer(int);
}

// Data is passed to JS in smaller pieces to bound the JS-side buffering.
static constexpr size_t PEER_CHUNK_SIZE = 100ull * 1024ull * 1024ull; // 100 MiB

struct socket_t::impl {
    explicit impl(int fd) : fd(fd) {}
    ~impl() {
        if (fd >= 0) {
            LOG_DBG("[%s] closing peer connection %d\n", __func__, fd);
            close_peer(fd);
        }
    }
    int fd; // -1 for the listener
};

socket_t::socket_t(std::unique_ptr<impl> p) : pimpl(std::move(p)) {}

socket_t::~socket_t() = default;

bool socket_t::send_data(const void * data, size_t size) {
    LOG_DBG3("[%s] transport: WebRTC, size: %s\n", __func__, rpc_log_format_size(size).c_str());
    size_t bytes_sent = 0;
    while (bytes_sent < size) {
        const int size_to_send = (int) std::min(size - bytes_sent, PEER_CHUNK_SIZE);
        const int n = send_peer(pimpl->fd, (const char *) data + bytes_sent, size_to_send);
        if (n < 0) {
            LOG_ERROR("send failed (bytes_sent=%zu, size_to_send=%d)\n", bytes_sent, size_to_send);
            return false;
        }
        bytes_sent += (size_t) n;
    }
    return true;
}

bool socket_t::recv_data(void * data, size_t size) {
    LOG_DBG3("[%s] transport: WebRTC, size: %s\n", __func__, rpc_log_format_size(size).c_str());
    size_t bytes_recv = 0;
    while (bytes_recv < size) {
        const int size_to_recv = (int) std::min(size - bytes_recv, PEER_CHUNK_SIZE);
        // blocks until some data is available
        const int n = recv_peer(pimpl->fd, (char *) data + bytes_recv, size_to_recv);
        if (n < 0) {
            // the peer closed the connection
            LOG_DBG("recv failed (bytes_recv=%zu, size_to_recv=%d)\n", bytes_recv, size_to_recv);
            return false;
        }
        bytes_recv += (size_t) n;
    }
    return true;
}

bool socket_t::flush() {
    return true;
}

void socket_t::get_caps(uint8_t * local_caps) {
    // no transport upgrades are available
    memset(local_caps, 0, RPC_CONN_CAPS_SIZE);
}

void socket_t::update_caps(const uint8_t * remote_caps) {
    (void) remote_caps;
}

const char * socket_t::transport_name() const {
    return "WebRTC";
}

socket_ptr socket_t::accept() {
    const int fd = accept_peer();
    if (fd < 0) {
        return nullptr;
    }
    return socket_ptr(new socket_t(std::make_unique<impl>(fd)));
}

// host is the peer ID to listen as; it's managed by JS so nothing to do here.
socket_ptr socket_t::create_server(const char * host, int port) {
    (void) host;
    (void) port;
    return socket_ptr(new socket_t(std::make_unique<impl>(-1)));
}

// host is the peer ID to connect to; port is unused.
socket_ptr socket_t::connect(const char * host, int port) {
    (void) port;
    const int fd = connect_peer((void *) host, (int) strlen(host));
    if (fd < 0) {
        return nullptr;
    }
    return socket_ptr(new socket_t(std::make_unique<impl>(fd)));
}

bool rpc_transport_init() {
    return true;
}

void rpc_transport_shutdown() {
}
