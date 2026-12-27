// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// RawWsServer — a WebSocket server on 127.0.0.1 that can drop a connection without a close frame, or leave one unread, for the tests
// of IxWsConnection's reconnection.
//
// A TCP server: raw sockets, one thread. It answers each client's handshake and then reads the client's frames, recording for each
// connection the first two bytes of every frame header as soon as it has read them, and then the frame itself (a text frame's
// payload); it answers a close frame with the same, so that the client's close handshake ends at once. A test can send a text
// frame on a connection, or a close frame with a code and a reason or with neither; drop a connection, which closes its socket with no WebSocket close frame (the client reads the end of the
// stream, or a reset when data that it sent is still unread); and name one connection that the server does not read after its
// handshake, so that a large frame from the client fills the socket buffers and stays partly unwritten in the client. It keeps the
// head of each handshake request (wait_for_head), and can refuse the first few handshakes with a 409, for the tests of the headers
// that IxWsConnection sends.
//
// ix::WebSocketServer, which the file's other tests use, closes a connection with a close frame and always reads, so it can do
// neither. There is no timer: the thread waits in poll() for ever, on the listener, the connections that it reads and a pipe that
// drop() and the destructor write to. A test waits for what it needs on a condition variable that the thread notifies. Connections
// are numbered 1, 2, ... in the order the server accepted them. The kernel picks the port.
//
//   RawWsServer server;
//   ASSERT_TRUE(server.listening());
//   auto conn = std::make_shared<exchange::ws::IxWsConnection>(server.url());

#pragma once

#include <ixwebsocket/IXWebSocketHandshakeKeyGen.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

namespace raw_ws_detail {

// An open file descriptor, closed when it goes out of scope. Moved, never copied.
class Descriptor {
public:
    Descriptor() = default;
    explicit Descriptor(const int fd) : fd_(fd) {}
    ~Descriptor() { reset(); }

    Descriptor(const Descriptor&)            = delete;
    Descriptor& operator=(const Descriptor&) = delete;

    Descriptor(Descriptor&& other) noexcept : fd_(std::exchange(other.fd_, -1)) {}
    Descriptor& operator=(Descriptor&& other) noexcept {
        if (this != &other) {
            reset();
            fd_ = std::exchange(other.fd_, -1);
        }
        return *this;
    }

    int  get() const { return fd_; }
    bool valid() const { return fd_ >= 0; }

    void reset() {
        if (fd_ >= 0)
            ::close(fd_);
        fd_ = -1;
    }

private:
    int fd_{-1};
};

} // namespace raw_ws_detail

class RawWsServer {
public:
    // unread: the number of a connection that the server does not read after its handshake, or 0 for none.
    // refuse: how many connections, counted from the first, have their handshake answered "409 Conflict" and are then closed.
    explicit RawWsServer(const int unread = 0, const int refuse = 0) : unread_(unread), refuse_(refuse) {
        listener_ = Descriptor(::socket(AF_INET, SOCK_STREAM, 0));
        if (!listener_.valid())
            return;
        sockaddr_in address{};
        address.sin_family      = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        address.sin_port        = 0;  // the kernel picks a free port
        socklen_t length        = sizeof address;
        if (::bind(listener_.get(), reinterpret_cast<const sockaddr*>(&address), sizeof address) != 0 ||
            ::listen(listener_.get(), kBacklog) != 0 ||
            ::getsockname(listener_.get(), reinterpret_cast<sockaddr*>(&address), &length) != 0) {
            listener_.reset();
            return;
        }
        port_ = ntohs(address.sin_port);

        std::array<int, 2> wake{-1, -1};
        if (::pipe(wake.data()) != 0) {
            listener_.reset();
            return;
        }
        wake_read_  = Descriptor(wake[0]);
        wake_write_ = Descriptor(wake[1]);

        thread_ = std::thread([this] { run(); });
    }

    // Wakes the thread, which ends, and joins it. The connections it still holds are closed as it goes.
    ~RawWsServer() {
        if (thread_.joinable()) {
            {
                const std::lock_guard<std::mutex> lock(mutex_);
                stopping_ = true;
            }
            wake();
            thread_.join();
        }
    }

    RawWsServer(const RawWsServer&)            = delete;
    RawWsServer& operator=(const RawWsServer&) = delete;

    // False if the socket could not be made, bound or put to listen: the test stops there.
    bool listening() const { return thread_.joinable(); }

    std::string url() const { return "ws://127.0.0.1:" + std::to_string(port_); }

    // Blocks until the head of connection n's handshake request has arrived (its request line and headers, whether the server then
    // accepts or refuses it), and returns it.
    std::string wait_for_head(const int n) {
        std::unique_lock<std::mutex> lock(mutex_);
        changed_.wait(lock, [&] { return !records_[n].head.empty(); });
        return records_[n].head;
    }

    // Blocks until connection n has completed its handshake.
    void wait_for_handshake(const int n) {
        std::unique_lock<std::mutex> lock(mutex_);
        changed_.wait(lock, [&] { return handshakes_ >= n; });
    }

    // Blocks until the server has read the first two bytes of `count` frame headers on connection n, and returns them all, each as
    // two bytes in hex ("81 84": a final text frame, masked, of 4 bytes). A header is recorded before its payload has arrived.
    std::vector<std::string> wait_for_headers(const int n, const std::size_t count) {
        std::unique_lock<std::mutex> lock(mutex_);
        changed_.wait(lock, [&] { return records_[n].headers.size() >= count; });
        return records_[n].headers;
    }

    // Blocks until connection n has received `count` whole frames, and returns them all: a text frame's payload, and "<opcode N>"
    // for another frame.
    std::vector<std::string> wait_for_frames(const int n, const std::size_t count) {
        std::unique_lock<std::mutex> lock(mutex_);
        changed_.wait(lock, [&] { return records_[n].frames.size() >= count; });
        return records_[n].frames;
    }

    // Blocks until the server has closed connection n: drop() asked for it, or the client closed its end.
    void wait_for_closed(const int n) {
        std::unique_lock<std::mutex> lock(mutex_);
        changed_.wait(lock, [&] { return records_[n].closed; });
    }

    // The connections that have completed their handshake so far.
    int handshakes() const {
        const std::lock_guard<std::mutex> lock(mutex_);
        return handshakes_;
    }

    // Sends a final text frame on connection n, if it is still open. The server does not mask what it sends.
    void send_text(const int n, const std::string_view text) {
        std::string frame(1, static_cast<char>(0x81));
        if (text.size() < 126) {
            frame.push_back(static_cast<char>(text.size()));
        } else {
            frame.push_back(static_cast<char>(126));
            frame.push_back(static_cast<char>((text.size() >> 8U) & 0xffU));
            frame.push_back(static_cast<char>(text.size() & 0xffU));
        }
        frame.append(text);
        const std::lock_guard<std::mutex> lock(mutex_);
        const auto                        record = records_.find(n);
        if (record != records_.end() && record->second.fd >= 0)
            std::ignore = send_all(record->second.fd, frame);
    }

    // Sends a close frame on connection n, if it is still open: with `code` and `reason` as its payload, or with no payload at all
    // when `code` is 0. The connection stays open until the client ends it, as it does once it has answered.
    void send_close(const int n, const std::uint16_t code, const std::string_view reason = {}) {
        std::string frame(1, static_cast<char>(0x88));
        if (code == 0) {
            frame.push_back(static_cast<char>(0));
        } else {
            const unsigned wide = code;  // unsigned before the shift: a uint16_t promotes to int
            frame.push_back(static_cast<char>(2 + reason.size()));
            frame.push_back(static_cast<char>((wide >> 8U) & 0xffU));
            frame.push_back(static_cast<char>(wide & 0xffU));
            frame.append(reason);
        }
        const std::lock_guard<std::mutex> lock(mutex_);
        const auto                        record = records_.find(n);
        if (record != records_.end() && record->second.fd >= 0)
            std::ignore = send_all(record->second.fd, frame);
    }

    // Closes connection n with no close frame, on the server's thread: the client reads the end of the stream, or a reset when data
    // that it sent is still unread. Returns at once.
    void drop(const int n) {
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            records_[n].drop = true;
        }
        wake();
    }

private:
    using Descriptor = raw_ws_detail::Descriptor;

    // One open connection, which only the server's thread touches. `pending` holds bytes that have arrived and that are not yet a
    // whole handshake or a whole frame; `header_recorded` says that the header at its front has been recorded.
    struct Connection {
        Descriptor  fd;
        int         number{0};
        bool        handshaken{false};
        bool        header_recorded{false};
        std::string pending;
    };

    // What the test can see of a connection, guarded by mutex_. `fd` is the connection's socket while it is open, and -1 after.
    struct Record {
        int                      fd{-1};
        bool                     drop{false};
        bool                     closed{false};
        std::string              head;  // the handshake request's head
        std::vector<std::string> headers;
        std::vector<std::string> frames;
    };

    static constexpr int kBacklog = 16;
#if defined(MSG_NOSIGNAL)
    static constexpr int kSendFlags = MSG_NOSIGNAL;  // Linux: a send to a peer that has gone is an error, not a SIGPIPE
#else
    static constexpr int kSendFlags = 0;             // macOS: SO_NOSIGPIPE is set on each accepted socket instead
#endif

    void wake() const {
        const char byte = 1;
        std::ignore     = ::write(wake_write_.get(), &byte, 1);
    }

    void run() {
        std::vector<Connection> connections;
        int                     next_number = 1;
        for (;;) {
            std::vector<pollfd>      watched{pollfd{wake_read_.get(), POLLIN, 0}, pollfd{listener_.get(), POLLIN, 0}};
            std::vector<Connection*> read;
            for (Connection& connection : connections) {
                if (connection.handshaken && connection.number == unread_)
                    continue;  // left unread after its handshake
                watched.push_back(pollfd{connection.fd.get(), POLLIN, 0});
                read.push_back(&connection);
            }

            if (::poll(watched.data(), static_cast<nfds_t>(watched.size()), -1) < 0) {
                if (errno == EINTR)
                    continue;
                close_all(connections);
                return;
            }
            if (watched[0].revents != 0) {
                std::array<char, 64> drained{};
                std::ignore = ::read(wake_read_.get(), drained.data(), drained.size());
                if (stopping()) {
                    close_all(connections);
                    return;
                }
                for (Connection& connection : connections) {
                    if (drop_requested(connection.number))
                        close(connection);
                }
            }
            // The connections that were read first: `read` lines up with the entries of `watched` after the first two, and
            // accepting appends to the list.
            for (std::size_t i = 0; i < read.size(); ++i) {
                if (watched[i + 2].revents != 0 && read[i]->fd.valid())
                    serve(*read[i]);
            }
            std::erase_if(connections, [](const Connection& connection) { return !connection.fd.valid(); });

            if (watched[1].revents != 0)
                accept_one(connections, next_number);
        }
    }

    bool stopping() const {
        const std::lock_guard<std::mutex> lock(mutex_);
        return stopping_;
    }

    bool drop_requested(const int number) {
        const std::lock_guard<std::mutex> lock(mutex_);
        return records_[number].drop;
    }

    void accept_one(std::vector<Connection>& connections, int& next_number) {
        Descriptor client(::accept(listener_.get(), nullptr, nullptr));
        if (!client.valid())
            return;
#if defined(SO_NOSIGPIPE)
        const int on = 1;
        ::setsockopt(client.get(), SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
        const int number = next_number++;
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            records_[number].fd = client.get();
        }
        Connection connection;
        connection.fd     = std::move(client);
        connection.number = number;
        connections.push_back(std::move(connection));
    }

    // Closes the connection's socket; send_text() no longer finds it.
    void close(Connection& connection) {
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            records_[connection.number].fd     = -1;
            records_[connection.number].closed = true;
            connection.fd.reset();
        }
        changed_.notify_all();
    }

    void close_all(std::vector<Connection>& connections) {
        for (Connection& connection : connections)
            close(connection);
    }

    // Reads what the client has sent on this connection: the handshake, then frames. A connection that the client closed, or that
    // fails, is closed here and removed by the caller.
    void serve(Connection& connection) {
        std::array<char, 16384> chunk{};
        const ssize_t           received = ::recv(connection.fd.get(), chunk.data(), chunk.size(), 0);
        if (received <= 0) {
            close(connection);
            return;
        }
        connection.pending.append(chunk.data(), static_cast<std::size_t>(received));
        if (!connection.handshaken && !answer_handshake(connection))
            return;
        if (connection.number != unread_)
            take_frames(connection);
    }

    // Answers the handshake once its head has arrived in full, and returns true then; false while it has not. The bytes after the
    // head, if any, stay in `pending`.
    bool answer_handshake(Connection& connection) {
        const std::size_t head_end = connection.pending.find("\r\n\r\n");
        if (head_end == std::string::npos)
            return false;
        const std::string head = connection.pending.substr(0, head_end);
        connection.pending.erase(0, head_end + 4);
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            records_[connection.number].head = head;
        }
        changed_.notify_all();
        if (connection.number <= refuse_) {
            std::ignore = send_all(connection.fd.get(), "HTTP/1.1 409 Conflict\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
            close(connection);
            return false;
        }
        // The header's name is found in a lower-case copy; its value, which is case-sensitive base64, is read from the head.
        std::string lowered = head;
        std::transform(lowered.begin(), lowered.end(), lowered.begin(),
                       [](const unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        constexpr std::string_view name = "\r\nsec-websocket-key:";
        const std::size_t          at   = lowered.find(name);
        std::string                key;
        if (at != std::string::npos) {
            std::size_t first = at + name.size();
            std::size_t last  = lowered.find("\r\n", first);
            if (last == std::string::npos)
                last = lowered.size();
            while (first < last && head[first] == ' ')
                ++first;
            key = head.substr(first, last - first);
        }
        std::array<char, 29> accept{};
        WebSocketHandshakeKeyGen::generate(key, accept.data());
        const std::string reply = std::string("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                                              "Sec-WebSocket-Accept: ")
                                      .append(accept.data())
                                      .append("\r\n\r\n");
        if (!send_all(connection.fd.get(), reply)) {
            close(connection);
            return false;
        }
        connection.handshaken = true;
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            ++handshakes_;
        }
        changed_.notify_all();
        return true;
    }

    // Records the header of each frame at the front of `pending` once two of its bytes have arrived, and each frame once it has
    // arrived whole, and removes the frames it records.
    void take_frames(Connection& connection) {
        for (;;) {
            std::string& bytes = connection.pending;
            if (bytes.size() < 2)
                return;
            const auto first  = static_cast<std::uint8_t>(bytes[0]);
            const auto second = static_cast<std::uint8_t>(bytes[1]);
            if (!connection.header_recorded) {
                std::array<char, 8> hex{};
                std::ignore = std::snprintf(hex.data(), hex.size(), "%02x %02x", static_cast<unsigned>(first),
                                            static_cast<unsigned>(second));
                record_header(connection.number, hex.data());
                connection.header_recorded = true;
            }
            std::size_t   header = 2;
            std::uint64_t length = second & 0x7fU;
            if (length == 126) {
                header = 4;
                if (bytes.size() < header)
                    return;
                length = (std::uint64_t{static_cast<std::uint8_t>(bytes[2])} << 8U) | static_cast<std::uint8_t>(bytes[3]);
            } else if (length == 127) {
                header = 10;
                if (bytes.size() < header)
                    return;
                length = 0;
                for (std::size_t i = 2; i < header; ++i)
                    length = (length << 8U) | static_cast<std::uint8_t>(bytes[i]);
            }
            const bool masked = (second & 0x80U) != 0;
            if (masked)
                header += 4;
            if (bytes.size() < header || length > bytes.size() - header)
                return;
            std::string payload = bytes.substr(header, static_cast<std::size_t>(length));
            if (masked) {
                for (std::size_t i = 0; i < payload.size(); ++i)
                    payload[i] = static_cast<char>(static_cast<std::uint8_t>(payload[i]) ^
                                                   static_cast<std::uint8_t>(bytes[header - 4 + (i % 4)]));
            }
            const unsigned opcode = first & 0x0fU;
            if (opcode == 8 && payload.size() <= 125) {
                // A close frame is answered with the same, so that the client's close handshake ends at once.
                std::string reply(1, static_cast<char>(0x88));
                reply.push_back(static_cast<char>(payload.size()));
                reply.append(payload);
                const std::lock_guard<std::mutex> lock(mutex_);  // send_text() writes under it too
                std::ignore = send_all(connection.fd.get(), reply);
            }
            record_frame(connection.number, opcode == 1 ? payload : "<opcode " + std::to_string(opcode) + ">");
            bytes.erase(0, header + static_cast<std::size_t>(length));
            connection.header_recorded = false;
        }
    }

    void record_header(const int number, std::string header) {
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            records_[number].headers.push_back(std::move(header));
        }
        changed_.notify_all();
    }

    void record_frame(const int number, std::string frame) {
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            records_[number].frames.push_back(std::move(frame));
        }
        changed_.notify_all();
    }

    static bool send_all(const int fd, std::string_view data) {
        while (!data.empty()) {
            const ssize_t sent = ::send(fd, data.data(), data.size(), kSendFlags);
            if (sent < 0 && errno == EINTR)
                continue;
            if (sent <= 0)
                return false;
            data.remove_prefix(static_cast<std::size_t>(sent));
        }
        return true;
    }

    const int  unread_;
    const int  refuse_;
    Descriptor listener_;
    Descriptor wake_read_;
    Descriptor wake_write_;
    int        port_{0};

    mutable std::mutex      mutex_;
    std::condition_variable changed_;
    std::map<int, Record>   records_;        // guarded by mutex_
    int                     handshakes_{0};  // guarded by mutex_
    bool                    stopping_{false};  // guarded by mutex_

    // Last, so that it is destroyed first; the destructor has joined it by then, and it uses every member above.
    std::thread thread_;
};
