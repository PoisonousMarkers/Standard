#include "net/LocalSocket.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
using SockLen = int;
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
using SockLen = socklen_t;
#endif

#include <chrono>
#include <cstring>

namespace sd::net {

namespace {

#ifdef _WIN32
using Native = SOCKET;
constexpr Native kBad = INVALID_SOCKET;
bool wouldBlock() {
    int e = WSAGetLastError();
    return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS;
}
void closeNative(Native s) { closesocket(s); }
std::string lastError() { return "socket error " + std::to_string(WSAGetLastError()); }
int pollOne(Native s, short events, int timeoutMs) {
    WSAPOLLFD p{};
    p.fd = s;
    p.events = events;
    return WSAPoll(&p, 1, timeoutMs);
}
void startup() {
    static bool started = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    (void)started;
}
void setNonBlocking(Native s, bool on) {
    u_long mode = on ? 1 : 0;
    ioctlsocket(s, FIONBIO, &mode);
}
#else
using Native = int;
constexpr Native kBad = -1;
bool wouldBlock() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS; }
void closeNative(Native s) { ::close(s); }
std::string lastError() { return std::strerror(errno); }
int pollOne(Native s, short events, int timeoutMs) {
    pollfd p{};
    p.fd = s;
    p.events = events;
    return ::poll(&p, 1, timeoutMs);
}
void startup() {}
void setNonBlocking(Native s, bool on) {
    int flags = fcntl(s, F_GETFL, 0);
    fcntl(s, F_SETFL, on ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK));
}
#endif

Native native(intptr_t h) { return static_cast<Native>(h); }

sockaddr_in loopback(uint16_t port) {
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return addr;
}

void noDelay(Native s) {
    int one = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&one), sizeof(one));
#ifdef SO_NOSIGPIPE
    setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
}

} // namespace

LocalSocket::~LocalSocket() { close(); }

LocalSocket::LocalSocket(LocalSocket&& other) noexcept : m_handle(other.m_handle), m_pending(std::move(other.m_pending)) {
    other.m_handle = kInvalid;
}

LocalSocket& LocalSocket::operator=(LocalSocket&& other) noexcept {
    if (this != &other) {
        close();
        m_handle = other.m_handle;
        m_pending = std::move(other.m_pending);
        other.m_handle = kInvalid;
    }
    return *this;
}

void LocalSocket::close() {
    if (m_handle != kInvalid) closeNative(native(m_handle));
    m_handle = kInvalid;
    m_pending.clear();
}

LocalSocket LocalSocket::listen(uint16_t port, std::string* error) {
    startup();
    Native s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == kBad) {
        if (error) *error = lastError();
        return {};
    }
#ifdef _WIN32
    // Refuse a second editor on the same port instead of sharing it.
    int exclusive = 1;
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive), sizeof(exclusive));
#else
    int reuse = 1; // restart quickly after a crash (TIME_WAIT)
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
#endif
    sockaddr_in addr = loopback(port);
    if (::bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || ::listen(s, 4) != 0) {
        if (error) *error = lastError();
        closeNative(s);
        return {};
    }
    setNonBlocking(s, true);
    return LocalSocket(static_cast<intptr_t>(s));
}

LocalSocket LocalSocket::connect(uint16_t port, int timeoutMs, std::string* error) {
    startup();
    Native s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == kBad) {
        if (error) *error = lastError();
        return {};
    }
    setNonBlocking(s, true);
    sockaddr_in addr = loopback(port);
    if (::connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        if (!wouldBlock()) {
            if (error) *error = lastError();
            closeNative(s);
            return {};
        }
        int ready = pollOne(s, POLLOUT, timeoutMs);
        int soError = 0;
        SockLen len = sizeof(soError);
        getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soError), &len);
        if (ready <= 0 || soError != 0) {
            if (error) *error = ready <= 0 ? "connection timed out" : "connection refused";
            closeNative(s);
            return {};
        }
    }
    setNonBlocking(s, false);
    noDelay(s);
    return LocalSocket(static_cast<intptr_t>(s));
}

LocalSocket LocalSocket::accept() {
    if (!valid()) return {};
    Native c = ::accept(native(m_handle), nullptr, nullptr);
    if (c == kBad) return {};
    setNonBlocking(c, true);
    noDelay(c);
    return LocalSocket(static_cast<intptr_t>(c));
}

bool LocalSocket::receive(std::string& buffer) {
    if (!valid()) return false;
    char chunk[16384];
    for (;;) {
        auto n = ::recv(native(m_handle), chunk, static_cast<int>(sizeof(chunk)), 0);
        if (n > 0) {
            buffer.append(chunk, static_cast<size_t>(n));
            continue;
        }
        if (n == 0) return false; // closed
        return wouldBlock();
    }
}

bool LocalSocket::readLine(std::string& line, int timeoutMs) {
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    for (;;) {
        if (size_t nl = m_pending.find('\n'); nl != std::string::npos) {
            line.assign(m_pending, 0, nl);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            m_pending.erase(0, nl + 1);
            return true;
        }
        if (!valid()) return false;
        int left = static_cast<int>(
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count());
        if (left <= 0) return false;
        if (pollOne(native(m_handle), POLLIN, left) <= 0) continue;
        char chunk[16384];
        auto n = ::recv(native(m_handle), chunk, static_cast<int>(sizeof(chunk)), 0);
        if (n <= 0) {
            if (n < 0 && wouldBlock()) continue;
            close();
            return false;
        }
        m_pending.append(chunk, static_cast<size_t>(n));
    }
}

bool LocalSocket::sendAll(std::string_view data) {
#ifdef MSG_NOSIGNAL
    constexpr int kFlags = MSG_NOSIGNAL;
#else
    constexpr int kFlags = 0;
#endif
    while (!data.empty() && valid()) {
        auto n = ::send(native(m_handle), data.data(), static_cast<int>(data.size()), kFlags);
        if (n > 0) {
            data.remove_prefix(static_cast<size_t>(n));
        } else if (n < 0 && wouldBlock()) {
            pollOne(native(m_handle), POLLOUT, 100);
        } else {
            return false;
        }
    }
    return data.empty();
}

} // namespace sd::net
