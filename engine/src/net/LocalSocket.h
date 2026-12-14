#pragma once
// A small TCP socket for tools that talk to a running engine on the same machine
// (the editor's remote control, the MCP server in tools/mcp). Servers listen on
// 127.0.0.1 only. Messages are lines of text (one JSON object per line).
//
//   auto server = net::LocalSocket::listen(47321, &error);   // non-blocking
//   if (net::LocalSocket client = server.accept()) ...       // once per frame
//
//   auto conn = net::LocalSocket::connect(47321, 2000, &error);
//   conn.sendAll(request + "\n");
//   std::string reply;
//   conn.readLine(reply, 30000);
#include <cstdint>
#include <string>
#include <string_view>

namespace sd::net {

class LocalSocket {
public:
    LocalSocket() = default;
    ~LocalSocket();
    LocalSocket(LocalSocket&& other) noexcept;
    LocalSocket& operator=(LocalSocket&& other) noexcept;
    LocalSocket(const LocalSocket&) = delete;
    LocalSocket& operator=(const LocalSocket&) = delete;

    // Listens on 127.0.0.1:port. The socket and the connections it accepts are non-blocking.
    static LocalSocket listen(uint16_t port, std::string* error = nullptr);
    // Connects to 127.0.0.1:port (blocking, with a timeout). The result is blocking.
    static LocalSocket connect(uint16_t port, int timeoutMs, std::string* error = nullptr);

    bool valid() const { return m_handle != kInvalid; }
    explicit operator bool() const { return valid(); }
    void close();

    // Listening socket: the next waiting connection, or an invalid socket.
    LocalSocket accept();

    // Non-blocking read: appends what has arrived. Returns false once the peer
    // has closed the connection or it failed.
    bool receive(std::string& buffer);
    // Blocking read of one line (without the '\n'); false on timeout or close.
    // Bytes after the line stay buffered for the next call.
    bool readLine(std::string& line, int timeoutMs);
    // Sends everything (waits while the peer is slow to read).
    bool sendAll(std::string_view data);

private:
    static constexpr intptr_t kInvalid = -1;
    explicit LocalSocket(intptr_t handle) : m_handle(handle) {}
    intptr_t m_handle = kInvalid;
    std::string m_pending; // readLine: bytes received past the last line
};

} // namespace sd::net
