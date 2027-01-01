#pragma once

// UDP and TCP sockets, the same on Windows, Linux and macOS.

#include <cstdint>

#ifdef _WIN32
// clang-format off
#include <winsock2.h>
#include <ws2tcpip.h>
// clang-format on
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#endif

namespace dream::netplay::net {

#ifdef _WIN32
using Handle = SOCKET;
constexpr Handle kNone = INVALID_SOCKET;
#else
using Handle = int;
constexpr Handle kNone = -1;
#endif

// Keeps the system's network library open.
class Library {
public:
    Library() noexcept;
    ~Library();
    Library(const Library&) = delete;
    Library& operator=(const Library&) = delete;
    bool good() const noexcept { return good_; }

private:
    bool good_;
};

// A socket that never waits. kNone when there is none to have.
Handle open_udp() noexcept;
Handle open_tcp() noexcept;
void close(Handle fd) noexcept;
bool set_option(Handle fd, int name, int value) noexcept;  // of SOL_SOCKET
// No other program may listen on the same port. Unix never lets one.
bool take_alone(Handle fd) noexcept;

int last_error() noexcept;
enum class Trouble {
    kLater,    // nothing there yet, or no room yet
    kGone,     // the other side has closed its port; it may come back
    kTooLong,  // a datagram larger than the buffer
    kTaken,    // the port is in use
    kOther
};
Trouble trouble(int error) noexcept;
inline Trouble last_trouble() noexcept {
    return trouble(last_error());
}

// Bytes, or below 0 for an error.
int send(Handle fd, const void* data, int size) noexcept;
int send_to(Handle fd, const void* data, int size, const sockaddr_in& to) noexcept;
int receive(Handle fd, void* data, int capacity) noexcept;
int receive_from(Handle fd, void* data, int capacity, sockaddr_in& from) noexcept;
bool bind(Handle fd, const sockaddr_in& here) noexcept;
bool connect(Handle fd, const sockaddr_in& peer) noexcept;
bool local_address(Handle fd, sockaddr_in& here) noexcept;

// 1 when ready, 0 when the time is up, below 0 for an error.
int wait_ready(Handle fd, bool write, std::int64_t microseconds) noexcept;

// Sleeps until a socket has something, or another thread says so.
class Waiter {
public:
    explicit Waiter(Handle fd);
    ~Waiter();
    Waiter(const Waiter&) = delete;
    Waiter& operator=(const Waiter&) = delete;
    void wake() noexcept;
    // `full`: the socket had no room, so room counts too. False for an error, see last_error().
    bool wait(bool full) noexcept;

private:
    Handle fd_;
#ifdef _WIN32
    WSAEVENT io_ = WSA_INVALID_EVENT, wake_ = WSA_INVALID_EVENT;
#else
    int wake_[2]{-1, -1};
#endif
};

}  // namespace dream::netplay::net
