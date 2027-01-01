#include "netplay/transport/sockets.h"

#include <stdexcept>

#ifndef _WIN32
#include <cerrno>

#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#endif

namespace dream::netplay::net {
namespace {

#ifdef _WIN32
using Length = int;
constexpr int kSendFlags = 0;
#else
using Length = socklen_t;
// Writing to a closed connection is an error here, not the end of the program.
#ifdef MSG_NOSIGNAL
constexpr int kSendFlags = MSG_NOSIGNAL;
#else
constexpr int kSendFlags = 0;
#endif
#endif

bool never_wait(Handle fd) noexcept {
#ifdef _WIN32
    u_long on = 1;
    return ioctlsocket(fd, FIONBIO, &on) == 0;
#else
    const int flags = fcntl(fd, F_GETFL, 0);
    return flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0 &&
           fcntl(fd, F_SETFD, FD_CLOEXEC) == 0;
#endif
}

Handle open(int type, int protocol) noexcept {
    const Handle fd = ::socket(AF_INET, type, protocol);
    if (fd == kNone)
        return kNone;
#ifdef SO_NOSIGPIPE
    set_option(fd, SO_NOSIGPIPE, 1);
#endif
    if (never_wait(fd))
        return fd;
    close(fd);
    return kNone;
}

const sockaddr* plain(const sockaddr_in& address) {
    return reinterpret_cast<const sockaddr*>(&address);
}
sockaddr* plain(sockaddr_in& address) {
    return reinterpret_cast<sockaddr*>(&address);
}

}  // namespace

#ifdef _WIN32
Library::Library() noexcept {
    WSADATA data{};
    good_ = WSAStartup(MAKEWORD(2, 2), &data) == 0;
}
Library::~Library() {
    if (good_)
        WSACleanup();
}
#else
Library::Library() noexcept : good_(true) {}
Library::~Library() = default;
#endif

Handle open_udp() noexcept {
    return open(SOCK_DGRAM, IPPROTO_UDP);
}
Handle open_tcp() noexcept {
    return open(SOCK_STREAM, IPPROTO_TCP);
}

void close(Handle fd) noexcept {
#ifdef _WIN32
    closesocket(fd);
#else
    ::close(fd);
#endif
}

bool set_option(Handle fd, int name, int value) noexcept {
    return setsockopt(fd, SOL_SOCKET, name, reinterpret_cast<const char*>(&value), sizeof value) ==
           0;
}

bool take_alone([[maybe_unused]] Handle fd) noexcept {
#ifdef _WIN32
    return set_option(fd, SO_EXCLUSIVEADDRUSE, 1);
#else
    return true;
#endif
}

int last_error() noexcept {
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}

Trouble trouble(int error) noexcept {
#ifdef _WIN32
    switch (error) {
        case WSAEWOULDBLOCK:
            return Trouble::kLater;
        case WSAECONNRESET:
            return Trouble::kGone;
        case WSAEMSGSIZE:
            return Trouble::kTooLong;
        case WSAEADDRINUSE:
        case WSAEACCES:
            return Trouble::kTaken;
        default:
            return Trouble::kOther;
    }
#else
    if (error == EAGAIN || error == EWOULDBLOCK || error == EINTR || error == ENOBUFS)
        return Trouble::kLater;
    if (error == ECONNREFUSED || error == ECONNRESET)
        return Trouble::kGone;
    if (error == EMSGSIZE)
        return Trouble::kTooLong;
    return error == EADDRINUSE || error == EACCES ? Trouble::kTaken : Trouble::kOther;
#endif
}

#ifdef _WIN32
int send(Handle fd, const void* data, int size) noexcept {
    return ::send(fd, static_cast<const char*>(data), size, kSendFlags);
}
int send_to(Handle fd, const void* data, int size, const sockaddr_in& to) noexcept {
    return ::sendto(fd, static_cast<const char*>(data), size, kSendFlags, plain(to), sizeof to);
}
int receive(Handle fd, void* data, int capacity) noexcept {
    return ::recv(fd, static_cast<char*>(data), capacity, 0);
}
int receive_from(Handle fd, void* data, int capacity, sockaddr_in& from) noexcept {
    Length size = sizeof from;
    return ::recvfrom(fd, static_cast<char*>(data), capacity, 0, plain(from), &size);
}
#else
int send(Handle fd, const void* data, int size) noexcept {
    return static_cast<int>(::send(fd, data, static_cast<std::size_t>(size), kSendFlags));
}
int send_to(Handle fd, const void* data, int size, const sockaddr_in& to) noexcept {
    return static_cast<int>(
        ::sendto(fd, data, static_cast<std::size_t>(size), kSendFlags, plain(to), sizeof to));
}
namespace {
// Unix cuts a datagram to the buffer and says so only here. Windows calls it an error.
int receive_message(Handle fd, void* data, int capacity, sockaddr_in* from) noexcept {
    iovec part{data, static_cast<std::size_t>(capacity)};
    msghdr message{};
    message.msg_iov = &part;
    message.msg_iovlen = 1;
    if (from) {
        message.msg_name = from;
        message.msg_namelen = sizeof *from;
    }
    const auto n = ::recvmsg(fd, &message, 0);
    if (n >= 0 && message.msg_flags & MSG_TRUNC) {
        errno = EMSGSIZE;
        return -1;
    }
    return static_cast<int>(n);
}
}  // namespace
int receive(Handle fd, void* data, int capacity) noexcept {
    return receive_message(fd, data, capacity, nullptr);
}
int receive_from(Handle fd, void* data, int capacity, sockaddr_in& from) noexcept {
    return receive_message(fd, data, capacity, &from);
}
#endif

bool bind(Handle fd, const sockaddr_in& here) noexcept {
    return ::bind(fd, plain(here), sizeof here) == 0;
}
bool connect(Handle fd, const sockaddr_in& peer) noexcept {
    return ::connect(fd, plain(peer), sizeof peer) == 0;
}
bool local_address(Handle fd, sockaddr_in& here) noexcept {
    Length size = sizeof here;
    return ::getsockname(fd, plain(here), &size) == 0;
}

int wait_ready(Handle fd, bool write, std::int64_t microseconds) noexcept {
    if (microseconds < 0)
        microseconds = 0;
#ifdef _WIN32
    fd_set set{};
    FD_SET(fd, &set);
    timeval time{static_cast<long>(microseconds / 1000000),
                 static_cast<long>(microseconds % 1000000)};
    return select(0, write ? nullptr : &set, write ? &set : nullptr, nullptr, &time);
#else
    pollfd one{fd, static_cast<short>(write ? POLLOUT : POLLIN), 0};
    const int n = poll(&one, 1, static_cast<int>((microseconds + 999) / 1000));
    return n < 0 && errno == EINTR ? 0 : n;
#endif
}

#ifdef _WIN32
Waiter::Waiter(Handle fd) : fd_(fd), io_(WSACreateEvent()), wake_(WSACreateEvent()) {
    if (io_ && wake_ && WSAEventSelect(fd_, io_, FD_READ | FD_WRITE) != SOCKET_ERROR)
        return;
    if (io_)
        WSACloseEvent(io_);
    if (wake_)
        WSACloseEvent(wake_);
    throw std::runtime_error("UDP event setup failed");
}
Waiter::~Waiter() {
    WSAEventSelect(fd_, nullptr, 0);
    WSACloseEvent(io_);
    WSACloseEvent(wake_);
}
void Waiter::wake() noexcept {
    WSASetEvent(wake_);
}
bool Waiter::wait(bool) noexcept {  // FD_WRITE comes by itself when there is room again
    const WSAEVENT events[]{io_, wake_};
    if (WSAWaitForMultipleEvents(2, events, FALSE, WSA_INFINITE, FALSE) == WSA_WAIT_FAILED)
        return false;
    // Reset before consuming. A producer arriving afterwards leaves wake_
    // signalled for the next pass, including during a simultaneous FD_READ.
    WSAResetEvent(wake_);
    WSANETWORKEVENTS network{};
    return WSAEnumNetworkEvents(fd_, io_, &network) != SOCKET_ERROR;
}
#else
Waiter::Waiter(Handle fd) : fd_(fd) {
    if (pipe(wake_) != 0)
        throw std::runtime_error("UDP event setup failed");
    if (never_wait(wake_[0]) && never_wait(wake_[1]))
        return;
    ::close(wake_[0]);
    ::close(wake_[1]);
    throw std::runtime_error("UDP event setup failed");
}
Waiter::~Waiter() {
    ::close(wake_[0]);
    ::close(wake_[1]);
}
void Waiter::wake() noexcept {
    const char one = 1;
    // A full pipe has woken the other side already.
    [[maybe_unused]] const auto n = ::write(wake_[1], &one, 1);
}
bool Waiter::wait(bool full) noexcept {
    pollfd both[]{{fd_, static_cast<short>(full ? POLLIN | POLLOUT : POLLIN), 0},
                  {wake_[0], POLLIN, 0}};
    if (poll(both, 2, -1) < 0)
        return errno == EINTR;
    // Empty the pipe before consuming, so that a later call to wake() is not lost.
    char gone[64];
    while (::read(wake_[0], gone, sizeof gone) > 0) {
    }
    return true;
}
#endif

}  // namespace dream::netplay::net
