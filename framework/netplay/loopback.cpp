#include "netplay/loopback.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <deque>
#include <optional>
#include <stdexcept>
#include <vector>

#include "netplay/room.h"
#include "netplay/transport/sockets.h"

namespace dream::netplay {
namespace {
using Clock = std::chrono::steady_clock;
struct Datagram {
    Clock::time_point due;
    std::vector<char> bytes;
};
}  // namespace

struct UdpPair::Link {
    std::optional<net::Library> api;
    Room* room = nullptr;
    GekkoNetAddress remote{};
    std::uint64_t session{};
    net::Handle fd = net::kNone;
    sockaddr_in peer{};
    PacketSimulator simulator;
    std::deque<Datagram> queue;
    std::array<GekkoNetResult*, 64> results{};
    std::array<GekkoNetResult, 64> batch{};
    std::array<std::array<char, 4096>, 64> buffers{};

    Link(NetworkConditions config, int seat) : simulator(config, static_cast<unsigned>(seat)) {}

    ~Link() {
        if (fd != net::kNone)
            net::close(fd);
    }

    void flush() {
        while (!queue.empty() && queue.front().due <= Clock::now()) {
            const auto& packet = queue.front().bytes;
            if (room) {
                if (!room->send_input(packet))
                    return;
            } else {
                const int n = net::send(fd, packet.data(), static_cast<int>(packet.size()));
                if (n < 0 && net::last_trouble() == net::Trouble::kLater)
                    return;
                if (n < 0 && net::last_trouble() != net::Trouble::kGone)
                    throw std::runtime_error("UDP send failed");
            }
            queue.pop_front();
        }
    }

    void enqueue(const char* data, int n) {
        if (n <= 0 || n > 4096 || queue.size() >= 4096)
            throw std::runtime_error("UDP packet limit exceeded");
        if (const auto delay = simulator.next_delay_ms()) {
            const auto due = Clock::now() + std::chrono::milliseconds(*delay);
            // A short delay can overtake earlier packets. Preserve FIFO for equal deadlines.
            auto pos = queue.end();
            if (!queue.empty() && queue.back().due > due)
                pos = std::upper_bound(queue.begin(), queue.end(), due,
                                       [](auto t, const Datagram& d) { return t < d.due; });
            queue.insert(pos, Datagram{due, std::vector<char>(data, data + n)});
        }
        flush();
    }

    GekkoNetResult** receive(int* count) {
        flush();
        *count = 0;
        for (unsigned i = 0; i < batch.size(); ++i) {
            const int n =
                room ? static_cast<int>(room->take_input(buffers[i]))
                     : net::receive(fd, buffers[i].data(), static_cast<int>(buffers[i].size()));
            if (!n)
                break;
            if (n < 0) {
                const auto error = net::last_trouble();
                if (error == net::Trouble::kLater || error == net::Trouble::kGone)
                    break;
                throw std::runtime_error("UDP receive failed");
            }
            auto& result = batch[*count];
            result = {remote, static_cast<unsigned>(n), buffers[i].data()};
            results[*count] = &result;
            ++*count;
        }
        return results.data();
    }
};
thread_local UdpPair::Link* UdpPair::active_ = nullptr;

UdpPair::UdpPair(unsigned base, int seat, NetworkConditions config, Room* room)
    : link_(std::make_unique<Link>(config, seat)) {
    if (active_ || (!room && (base < 1024 || base > 65534)))
        throw std::invalid_argument("invalid UDP settings");
    auto& link = *link_;
    if (room) {
        // Gekko only needs a stable opaque peer ID. Room validates both nonces.
        link.room = room;
        link.session = room->session();
        link.remote = {&link.session, sizeof(link.session)};
    } else {
        link.api.emplace();
        link.fd = net::open_udp();
        sockaddr_in local{};
        local.sin_family = AF_INET;
        local.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        local.sin_port = htons(static_cast<unsigned short>(base + seat));
        link.peer = local;
        link.peer.sin_port = htons(static_cast<unsigned short>(base + 1 - seat));
        if (!net::bind(link.fd, local) || !net::connect(link.fd, link.peer))
            throw std::runtime_error("cannot open UDP pair");
        link.remote = {&link.peer, sizeof(link.peer)};
    }
    active_ = &link;
    address = link.remote;
    adapter.send_data = [](GekkoNetAddress*, const char* data, int n) {
        active_->enqueue(data, n);
    };
    adapter.receive_data = [](int* count) { return active_->receive(count); };
    adapter.free_data = [](void*) {};  // batch storage is owned until the next poll
}
UdpPair::~UdpPair() {
    active_ = nullptr;
}

PacketCounts UdpPair::counts() const {
    return link_->simulator.counts();
}

}  // namespace dream::netplay
