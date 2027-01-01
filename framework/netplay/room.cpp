#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstring>
#include <ctime>
#include <deque>
#include <map>
#include <random>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <vector>

#include "dream/log.h"
#include "dream/wide.h"

#include "netplay/lobby.h"
#include "netplay/transport/sockets.h"
#include "netplay/transport/udp_worker.h"
#ifdef _WIN32
// clang-format off
#include <windows.h>
#include <timeapi.h>
// clang-format on
#endif

namespace dream::netplay {
namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
using Bytes = std::span<const std::uint8_t>;
// Windows sleeps in steps of 15 ms unless asked not to.
struct FineTimer {
#ifdef _WIN32
    bool on = timeBeginPeriod(1) == TIMERR_NOERROR;
    ~FineTimer() {
        if (on)
            timeEndPeriod(1);
    }
#endif
};
constexpr unsigned max_control = 1024;
constexpr unsigned max_input = 4096;
constexpr std::uint32_t magic = 0x324e5741;
enum Code : std::uint32_t {
    Data = 1,
    Ack,
    Leave,
    Review,
    Start,
    StartAck,
    Probe,
    PlayInput,
    Ping,
    Pong,
    Health,
    HealthAck
};
struct Header {
    std::uint32_t tag, seq, code, from, to;
};
// Asked of everybody on this network, and answered by a host that waits.
constexpr std::uint32_t find_magic = 0x3f4e5741, found_magic = 0x214e5741;
struct Find {
    std::uint32_t tag, port;
    Compatibility compatibility;
    PlayerName name;
};
struct Hello {
    Compatibility compatibility;
    std::uint64_t rtc;
    std::uint32_t first, steps, rule0, delay, ra, rb, seat, paced;
    std::uint32_t rule1, revision;
};
struct Offer {
    Header header;
    std::uint32_t seen;
    Compatibility compatibility;
    std::uint32_t delay, ra, rule0, rule1, ready, revision, rb, paced;
    PlayerName name;
};
struct Point {
    std::uint64_t state, inputs, ta, pcm;
    std::int32_t frame;
    std::uint32_t kind;
};
// Report all four digests together even though the CLI diagnoses the first
// mismatch only. Never dump the input stream or any machine memory.
void log_desync(const Point& local, const Point& peer) {
    DREAM_LOG_ERROR(Netplay,
                    "Desync frame=%d/%d kind=%u/%u local/peer inputs=%016llx/%016llx "
                    "TA=%016llx/%016llx PCM=%016llx/%016llx state=%016llx/%016llx",
                    local.frame, peer.frame, local.kind, peer.kind, wide(local.inputs),
                    wide(peer.inputs), wide(local.ta), wide(peer.ta), wide(local.pcm),
                    wide(peer.pcm), wide(local.state), wide(peer.state));
}
struct Comparison {
    Point local{}, peer{};
    Clock::time_point retry{};
    bool acknowledged = false, compared = false;

    void compare(unsigned& passed) {
        if (compared || !local.kind || !peer.kind)
            return;
        auto same = [&](const char* field, std::uint64_t a, std::uint64_t b) {
            if (a != b) {
                log_desync(local, peer);
                std::fprintf(stderr, "LAN desync frame=%d field=%s local=%016llx peer=%016llx\n",
                             local.frame, field, wide(a), wide(b));
                throw std::runtime_error("confirmed frame mismatch");
            }
        };
        same("inputs", local.inputs, peer.inputs);
        same("TA", local.ta, peer.ta);
        same("PCM", local.pcm, peer.pcm);
        same("state", local.state, peer.state);
        compared = true;
        ++passed;
        DREAM_LOG_DEBUG(Netplay, "Confirmed checkpoint frame=%d passed=%u", local.frame, passed);
    }
};
static_assert(sizeof(Header) == 20 && sizeof(Hello) == 88 && sizeof(Point) == 40);
static_assert(sizeof(Compatibility) == 40 && sizeof(Offer) == 112);
// The cold-boot message predates the lobby. Preserve both existing layouts.
static_assert(offsetof(Hello, rule0) == 56 && offsetof(Hello, rule1) == 80);
static_assert(offsetof(Offer, rule0) == 72 && offsetof(Offer, rule1) == 76);
void check(bool ok, const char* reason) {
    if (!ok) {
        // Only fixed protocol diagnostics are passed here, never endpoints.
        if (std::string_view(reason) == "peer left")
            DREAM_LOG_INFO(Netplay, "Peer left");
        else
            DREAM_LOG_ERROR(Netplay, "%s", reason);
        throw std::runtime_error(reason);
    }
}
unsigned room_ra(unsigned delay, unsigned ra) {
    check(delay <= 8 && ra <= 3, "invalid P2P settings");
    return std::min(delay, ra);
}
}  // namespace

RoomOptions::RoomOptions(RuleList entries) : definitions(entries) {
    check(entries.size() <= rules.size(), "too many room rules");
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const auto& [key, label, option] = entries[i];
        check(
            key && *key && label && *label && option.first >= 0 && option.step == 1 &&
                option.accepts(option.default_value) && option.last <= 1000000 &&
                (option.kind == MenuOption::Kind::Number ||
                 (option.kind == MenuOption::Kind::Bool && option.first == 0 && option.last == 1)),
            "invalid room rule");
        if (i)
            check(std::string_view(key) != entries[0].key, "duplicate room rule");
        rules[i] = static_cast<std::uint32_t>(option.default_value);
    }
}

bool RoomOptions::accepts(const RuleValues& values) const {
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i < definitions.size() ? !definitions[i].option.accepts(values[i]) : values[i] != 0)
            return false;
    }
    return true;
}

struct Room::Link {
    net::Library network;
    FineTimer timer;
    RoomOptions settings;
    net::Handle fd = net::kNone;
    std::unique_ptr<UdpWorker> worker;
    unsigned input_drops = 0;
    std::deque<std::vector<char>> inputs;
    std::uint32_t local = std::random_device{}() | 1u, remote = 0, seq = 1;
    // Nonzero only for a room promoted from an interactive review.
    std::uint32_t revision = 0;
    Compatibility reviewed_id{};
    Parameters reviewed{};
    bool left = false;
    // Optional control codes use the confirmed frame as their own sequence.
    // They never advance or block a load exchange. Older protocol-2 peers
    // ignore both codes and continue to verify the original full barriers.
    std::map<int, Comparison> checks;
    int last_check = -1;
    unsigned passed = 0;
    explicit Link(const RoomOptions& opt) : settings(opt) { check(network.good(), "no network"); }
    ~Link() {
        worker.reset();
        if (input_drops)
            DREAM_LOG_WARN(Netplay, "UDP input queue dropped=%u", input_drops);
        if (fd != net::kNone) {
            if (remote && !left)
                for (int i = 0; i < 3; ++i) send_packet(Leave, seq, {});
            net::close(fd);
        }
    }
    void open(bool lobby) {
        const auto& o = settings;
        check(lobby || o.ready, "both players must opt in with --ready");
        check(o.seat == 1 || o.seat == 2, "invalid P2P seat");
        check(o.port >= 1024 && o.port <= (lobby ? 65535u : 65534u) && o.network.valid() &&
                  o.accepts(o.rules) && o.wait_ms <= 10000 && o.volume <= 100,
              "invalid P2P settings");
        sockaddr_in peer{}, here{};
        here.sin_family = peer.sin_family = AF_INET;
        // Only the scripted pair needs a known guest port. A lobby host learns
        // the guest's actual source endpoint from the echoed offer.
        const auto guest_port = lobby ? 0u : o.port + 1;
        here.sin_port = htons(static_cast<unsigned short>(o.seat == 1 ? o.port : guest_port));
        peer.sin_port = htons(static_cast<unsigned short>(o.seat == 1 ? guest_port : o.port));
        const bool await_guest = lobby && o.seat == 1;
        if (!await_guest) {
            check(inet_pton(AF_INET, o.peer.c_str(), &peer.sin_addr) == 1,
                  "expected peer IPv4 address");
            const auto ip = ntohl(peer.sin_addr.s_addr);
            check(ip && ip < 0xe0000000u, "expected unicast IPv4 address");
            if (ip == INADDR_LOOPBACK)
                here.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        }
        if (tests_hidden())
            here.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        // Bind and retain ownership in one step. Never probe a port, close it,
        // and race another process for it when the match starts.
        const auto bind_here = [&] {
            fd = net::open_udp();
            check(fd != net::kNone && net::take_alone(fd), "cannot open UDP port");
            return net::bind(fd, here);
        };
        const auto taken = [&] {
            if (bind_here())
                return false;
            check(await_guest && net::last_trouble() == net::Trouble::kTaken,
                  "cannot open UDP port");
            return true;
        };
        bool none = taken();
        for (unsigned next = 1; none && next < kNearbyPorts; ++next) {  // what a code can say
            net::close(fd);
            here.sin_port = htons(static_cast<unsigned short>(o.port + next));
            none = taken();
        }
        if (none) {
            DREAM_LOG_INFO(Netplay, "Host port unavailable, requesting a free UDP port");
            net::close(fd);
            here.sin_port = 0;  // Ask the OS to allocate an available ephemeral port.
            check(bind_here(), "cannot open UDP port");
        }
        if (await_guest) {
            check(net::local_address(fd, here) && here.sin_port, "cannot open UDP port");
            settings.port = ntohs(here.sin_port);
        }
        check(await_guest || net::connect(fd, peer), "cannot open UDP port");
    }
    int send_packet(Code code, std::uint32_t index, Bytes body) const noexcept {
        std::array<char, sizeof(Header) + max_input> buf;
        const Header hdr{magic, index, code, local, remote};
        std::memcpy(buf.data(), &hdr, sizeof(hdr));
        if (!body.empty())
            std::memcpy(buf.data() + sizeof(hdr), body.data(), body.size());
        const auto size = static_cast<int>(sizeof(hdr) + body.size());
        if (worker)
            return worker->submit(buf.data(), size) ? size : -1;
        return net::send(fd, buf.data(), size);
    }
    void send_checks() {
        if (checks.empty())
            return;
        const auto now = Clock::now();
        for (auto& [frame, entry] : checks) {
            if (!entry.local.kind || entry.acknowledged || now < entry.retry)
                continue;
            send_packet(Health, static_cast<std::uint32_t>(frame),
                        {reinterpret_cast<const std::uint8_t*>(&entry.local), sizeof(Point)});
            entry.retry = now + 100ms;
        }
    }
    void accept_check(const Header& h, const char* body, std::size_t size) {
        // Each peer can be ahead by at most a prediction tail and input delay.
        // Keep one future sample and a bounded retry window for reordered packets.
        if (h.seq > static_cast<unsigned>(last_check + check_interval))
            return;
        const int frame = static_cast<int>(h.seq);
        if (!check_due(frame) || frame < last_check - 2 * check_interval)
            return;
        if (h.code == HealthAck) {
            if (!size && checks.contains(frame))
                checks.at(frame).acknowledged = true;
            return;
        }
        if (size != sizeof(Point))
            return;
        Point peer{};
        std::memcpy(&peer, body, sizeof(peer));
        if (peer.frame != frame || peer.kind != 1)
            return;
        send_packet(HealthAck, h.seq, {});
        auto& entry = checks[frame];
        entry.peer = peer;
        entry.compare(passed);
    }
    // ACK a duplicate even after advancing to the next exchange. Do not
    // acknowledge future barriers until this side is at the same safe point.
    void receive(bool active, std::span<std::uint8_t> dest, bool& acked, bool& got) {
        send_checks();
        for (int i = 0; i < 64; ++i) {
            std::array<char, sizeof(Header) + max_input> buf;
            const int n = worker ? worker->receive(buf.data(), static_cast<int>(buf.size()))
                                 : net::receive(fd, buf.data(), static_cast<int>(buf.size()));
            if (!n && worker)
                break;
            if (n < 0) {
                const auto e = net::last_error();
                const auto what = net::trouble(e);
                if (what == net::Trouble::kLater || what == net::Trouble::kGone)
                    break;
                if (what == net::Trouble::kTooLong)
                    continue;
                DREAM_LOG_ERROR(Netplay, "UDP control receive failed code=%d", e);
                throw std::runtime_error("control receive failed");
            }
            if (n < static_cast<int>(sizeof(Header)))
                continue;
            Header h{};
            std::memcpy(&h, buf.data(), sizeof(h));
            if (h.tag != magic || !h.from || (remote && h.from != remote))
                continue;
            // A direct CLI connection skips lobby review. Exchange nonces
            // before accepting a Hello so a delayed first datagram from a
            // previous match on these ports cannot bind the new connection.
            if (!remote && h.seq == 1 && !h.to && h.code == Probe &&
                n == static_cast<int>(sizeof(Header))) {
                const Header reply{magic, 1, Probe, local, h.from};
                net::send(fd, &reply, sizeof(reply));
                continue;
            }
            if (h.to != local)
                continue;
            if (!remote && h.seq == 1 && (h.code == Probe || h.code == Data))
                remote = h.from;
            if (!remote)
                continue;
            if (h.code == Health || h.code == HealthAck) {
                accept_check(h, buf.data() + sizeof(Header),
                             static_cast<std::size_t>(n) - sizeof(Header));
                continue;
            }
            // Gekko handles delivery and ordering itself. Preserve packets
            // that arrive while the main loop is inside a load barrier.
            if (h.code == PlayInput) {
                if (n > static_cast<int>(sizeof(Header))) {
                    if (inputs.size() < 256)
                        inputs.emplace_back(buf.data() + sizeof(Header), buf.data() + n);
                    else {
                        ++input_drops;
                        if (worker)
                            worker->drop_input();
                    }
                }
                continue;
            }
            if (h.code == Leave) {
                left = true;
                break;
            }
            // Keep acknowledging the handoff even after the guest has started
            // negotiating. The host may have missed its first acknowledgement.
            if (revision && settings.seat == 2 && h.code == Start)
                send_packet(StartAck, h.seq, {});
            if (h.code == Ack && h.seq == seq)
                acked = true;
            if (h.code != Data)
                continue;
            if (h.seq == seq - 1 && h.seq)
                send_packet(Ack, h.seq, {});
            if (!active || h.seq != seq)
                continue;
            check(static_cast<size_t>(n) == sizeof(Header) + dest.size(),
                  "unexpected P2P message size");
            if (!dest.empty())
                std::memcpy(dest.data(), buf.data() + sizeof(Header), dest.size());
            got = true;
            send_packet(Ack, seq, {});
        }
    }
    void exchange(Bytes send_data, std::span<std::uint8_t> dest,
                  const std::function<void()>& pump) {
        check(send_data.size() <= max_control && dest.size() <= max_control,
              "invalid control size");
        bool acked = false, got = false;
        auto next = Clock::now();
        const auto deadline = next + 30s;
        while (!acked || !got) {
            const auto now = Clock::now();
            check(now < deadline, "P2P handshake or barrier timeout");
            check(!left, "peer left");
            if (now >= next) {
                if (remote)
                    send_packet(Data, seq, send_data);
                else
                    send_packet(Probe, seq, {});
                next = now + 15ms;
            }
            receive(true, dest, acked, got);
            if (!acked || !got) {
                if (pump)
                    pump();
                std::this_thread::sleep_for(1ms);
            }
        }
        ++seq;
    }
    template <class T>
    T swap(const T& value, const std::function<void()>& pump) {
        static_assert(std::is_trivially_copyable_v<T>);
        T other{};
        exchange({reinterpret_cast<const std::uint8_t*>(&value), sizeof(T)},
                 {reinterpret_cast<std::uint8_t*>(&other), sizeof(T)}, pump);
        return other;
    }
};

// Each update carries the complete review. The host's revision invalidates
// old Ready messages even when the host changes a setting back. Each seat's
// serial also orders cancellations within a single revision.
struct Lobby::Impl {
    std::unique_ptr<Room> room;
    Room::Link& link;
    LobbyState state;
    const bool host;
    std::uint32_t serial = 1, seen = 0;
    bool starting = false;
    Clock::time_point last = Clock::now(), next{};

    // Ping numbers never enter the review/Ready sequence. Keep enough send
    // times for a reply to span several polls or the loss of a later probe.
    static constexpr auto interval = 500ms;
    static constexpr auto expiry = 1500ms;
    std::array<Clock::time_point, expiry / interval> probes{};
    std::uint32_t sent_ping = 0, last_pong = 0;
    Clock::time_point next_ping{}, sampled{};

    Impl(const RoomOptions& o, const Parameters& params, Compatibility id)
        : room(new Room(o, true)), link(*room->link_), host(o.seat == 1) {
        link.reviewed_id = id;
        link.revision = host ? 1 : 0;
        state.port = link.settings.port;
        state.rules = o.rules;
        if (host) {
            state.delay = params.delay[0];
            state.ra = room_ra(state.delay, params.runahead);
        }
    }

    void probe(Clock::time_point now) {
        if (state.rtt_ms && now - sampled >= expiry)
            state.rtt_ms.reset();
        if (!link.remote || starting || now < next_ping)
            return;
        next_ping = now + interval;
        ++sent_ping;
        probes[sent_ping % probes.size()] = now;
        link.send_packet(Ping, sent_ping, {});
    }

    void pong(std::uint32_t seq) {
        if (seq <= last_pong || seq > sent_ping || sent_ping - seq >= probes.size())
            return;
        const auto now = Clock::now();
        const auto elapsed = now - probes[seq % probes.size()];
        if (elapsed >= expiry)
            return;
        last_pong = seq;
        sampled = now;
        state.rtt_ms =
            static_cast<unsigned>(std::chrono::round<std::chrono::milliseconds>(elapsed).count());
    }

    void changed() {
        ++serial;
        next = {};
    }

    Offer offer(Code code, std::uint32_t to) const {
        return {{magic, serial, code, link.local, to},
                seen,
                link.reviewed_id,
                state.delay,
                state.ra,
                state.rules[0],
                state.rules[1],
                state.local_ready,
                link.revision,
                History::depth,
                link.settings.realtime,
                link.settings.name};
    }

    bool accept(const Offer& p, sockaddr_in& source) {
        const auto& h = p.header;
        if (!h.seq || h.seq < seen || (h.code != Review && (host || h.code != Start)))
            return false;
        if (host && !link.remote) {
            // A stale probe cannot claim the second seat. Require an echo of
            // this host's nonce from the guest's bound control port.
            if (!h.to) {
                const auto reply = offer(Review, h.from);
                net::send_to(link.fd, &reply, sizeof(reply), source);
                return false;
            }
        }
        if (h.to != link.local)
            return false;
        require_compatible(link.reviewed_id, p.compatibility);
        check(
            p.rb == History::depth && p.paced == static_cast<std::uint32_t>(link.settings.realtime),
            "build or session mismatch");
        check(p.delay <= 8 && p.ra <= 3 && p.ra <= p.delay &&
                  link.settings.accepts({p.rule0, p.rule1}) && p.ready <= 1 && p.revision,
              "invalid peer settings");
        if (!link.remote) {
            if (host) {
                check(net::connect(link.fd, source), "cannot open UDP port");
            }
            link.remote = h.from;
            state.connected = true;
            state.peer_name = clean_name({p.name.data(), p.name.size()}).data();
            DREAM_LOG_INFO(Netplay, "Lobby peer connected");
        }
        if (h.seq != seen)
            next = {};
        seen = h.seq;
        last = Clock::now();
        if (!host && link.revision != p.revision) {
            link.revision = p.revision;
            state.delay = p.delay;
            state.ra = p.ra;
            state.rules = {p.rule0, p.rule1};
            state.local_ready = false;
            changed();
        }
        state.peer_ready = p.ready && link.revision == p.revision && state.delay == p.delay &&
                           state.ra == p.ra && state.rules == RuleValues{p.rule0, p.rule1};
        if (!state.peer_ready)
            starting = false;

        // A guest can cancel while Start is in flight. Only commit if the
        // host observed this exact Ready and both reviewed the same rules.
        if (!host && h.code == Start && p.seen == serial && state.local_ready && state.peer_ready) {
            link.send_packet(StartAck, h.seq, {});
            return true;
        }
        return false;
    }

    bool advance() {
        for (int i = 0; i < 32; ++i) {
            Offer p{};
            sockaddr_in source{};
            auto* buf = reinterpret_cast<char*>(&p);
            const int n = host && !link.remote ? net::receive_from(link.fd, buf, sizeof(p), source)
                                               : net::receive(link.fd, buf, sizeof(p));
            if (n < 0) {
                const int error = net::last_error();
                const auto what = net::trouble(error);
                if (what == net::Trouble::kLater || what == net::Trouble::kGone)
                    break;
                if (what == net::Trouble::kTooLong)
                    continue;
                DREAM_LOG_ERROR(Netplay, "Lobby receive failed code=%d", error);
                throw std::runtime_error("control receive failed");
            }
            const auto& h = p.header;
            if (host && !link.remote && n == static_cast<int>(sizeof(Find)) &&
                h.tag == find_magic) {
                Find ask{};
                std::memcpy(&ask, buf, sizeof ask);
                if (ask.compatibility == link.reviewed_id) {
                    ask.tag = found_magic;
                    ask.port = link.settings.port;
                    ask.name = link.settings.name;
                    net::send_to(link.fd, &ask, sizeof ask, source);
                }
                continue;
            }
            if (n < static_cast<int>(sizeof(Header)) || h.tag != magic || !h.from ||
                (link.remote && link.remote != h.from))
                continue;
            if (link.remote && h.to == link.local && n == static_cast<int>(sizeof(Header))) {
                // Both nonces and the connected UDP endpoint must match.
                // Probes never extend the review timeout or confirm a start.
                if (h.code == Ping && h.seq)
                    link.send_packet(Pong, h.seq, {});
                if (h.code == Pong)
                    pong(h.seq);
                if (h.code == Leave) {
                    link.left = true;
                    DREAM_LOG_INFO(Netplay, "Peer left the lobby");
                    throw std::runtime_error("peer left");
                }
                if (host && starting && h.code == StartAck && h.seq == serial)
                    return true;
            }
            if (n == static_cast<int>(sizeof(p)) && accept(p, source))
                return true;
        }
        if (host && !link.remote)
            return false;
        const auto now = Clock::now();
        check(now - last < 10s, "P2P lobby timeout");
        if (now >= next) {
            starting = host && state.local_ready && state.peer_ready;
            const auto msg = offer(starting ? Start : Review, link.remote);
            net::send(link.fd, &msg, sizeof(msg));
            next = now + 100ms;
        }
        probe(now);
        return false;
    }
};

struct RoomFinder::Impl {
    net::Library network;
    Find ask;
    net::Handle fd = net::kNone;
    Clock::time_point next{};
    struct Heard {
        Clock::time_point when;
        std::string name;
    };
    std::map<std::string, Heard> heard;

    explicit Impl(Compatibility id) : ask{find_magic, 0, id, {}} {
        check(network.good(), "no network");
        fd = net::open_udp();
        if (fd != net::kNone)
            net::set_option(fd, SO_BROADCAST, 1);
    }
    ~Impl() {
        if (fd != net::kNone)
            net::close(fd);
    }
};
RoomFinder::RoomFinder(Compatibility id) : impl_(std::make_unique<Impl>(id)) {}
RoomFinder::~RoomFinder() = default;

std::vector<FoundRoom> RoomFinder::poll() {
    auto& f = *impl_;
    std::vector<FoundRoom> list;
    if (f.fd == net::kNone)
        return list;
    const auto now = Clock::now();
    if (now >= f.next) {
        f.next = now + 700ms;
        for (const std::uint32_t to :
             {std::uint32_t{INADDR_BROADCAST}, std::uint32_t{INADDR_LOOPBACK}}) {
            if (to != INADDR_LOOPBACK && tests_hidden())
                continue;
            sockaddr_in all{};
            all.sin_family = AF_INET;
            all.sin_port = htons(static_cast<unsigned short>(RoomOptions{}.port));
            all.sin_addr.s_addr = htonl(to);
            net::send_to(f.fd, &f.ask, sizeof f.ask, all);
        }
    }
    for (int i = 0; i < 32; ++i) {
        Find found{};
        sockaddr_in from{};
        const int n = net::receive_from(f.fd, &found, sizeof found, from);
        if (n < 0) {
            if (const auto e = net::last_trouble();
                e == net::Trouble::kGone || e == net::Trouble::kTooLong)
                continue;
            break;
        }
        if (n != sizeof found || found.tag != found_magic ||
            !(found.compatibility == f.ask.compatibility) || found.port < 1024 ||
            found.port > 65535)
            continue;
        char ip[INET_ADDRSTRLEN]{};
        inet_ntop(AF_INET, &from.sin_addr, ip, sizeof ip);
        f.heard[std::string(ip) + ':' + std::to_string(found.port)] = {
            now, clean_name({found.name.data(), found.name.size()}).data()};
    }
    std::erase_if(f.heard, [&](const auto& entry) { return now - entry.second.when > 3s; });
    for (const auto& [address, host] : f.heard)  // itself once, not also by its loopback address
        if (address.rfind("127.", 0) != 0 || f.heard.size() == 1)
            list.push_back({address, host.name});
    return list;
}

Lobby::Lobby(const RoomOptions& o, const Parameters& p, Compatibility id)
    : impl_(std::make_unique<Impl>(o, p, id)) {}
Lobby::~Lobby() = default;
const LobbyState& Lobby::state() const {
    return impl_->state;
}
void Lobby::set_rules(RuleValues values, unsigned delay, unsigned ra) {
    auto& l = *impl_;
    auto& s = l.state;
    if (!l.room || !l.host || s.local_ready)
        return;
    check(l.link.settings.accepts(values), "invalid P2P settings");
    ra = room_ra(delay, ra);
    if (values == s.rules && delay == s.delay && ra == s.ra)
        return;
    s.rules = values;
    s.delay = delay;
    s.ra = ra;
    s.peer_ready = false;
    ++l.link.revision;
    l.changed();
}
void Lobby::ready(bool value) {
    auto& l = *impl_;
    if (!l.room || !l.state.connected || l.starting || l.state.local_ready == value)
        return;
    l.state.local_ready = value;
    l.changed();
}
std::unique_ptr<Room> Lobby::poll(unsigned timeout_ms) {
    auto& l = *impl_;
    if (!l.room)
        return {};
    // Wake the UI as soon as the peer replies. A fixed sleep between polls
    // otherwise adds at least one whole menu tick to the displayed RTT.
    if (timeout_ms) {
        check(net::wait_ready(l.link.fd, false, timeout_ms * std::int64_t{1000}) >= 0,
              "UDP wait failed");
    }
    if (!l.advance())
        return {};
    l.link.settings.rules = l.state.rules;
    l.link.settings.ready = true;
    l.link.reviewed = {{l.state.delay, l.state.delay}, l.state.ra};
    DREAM_LOG_INFO(Netplay, "Both players ready D=%u RA=%u", l.state.delay, l.state.ra);
    return std::move(l.room);
}

Room::Room(const RoomOptions& o) : Room(o, false) {}
Room::Room(const RoomOptions& o, bool lobby) : link_(std::make_unique<Link>(o)) {
    link_->open(lobby);
    DREAM_LOG_INFO(Netplay, "UDP opened seat=%u lobby=%d", o.seat, lobby);
}
Room::~Room() = default;
void Room::finish_poll() {
    bool ignored = false;
    link_->receive(false, {}, ignored, ignored);
}
void Room::poll() {
    finish_poll();
    check(!link_->left, "peer left");
}
bool Room::send_input(std::span<const char> data) {
    check(link_->remote && !data.empty() && data.size() <= max_input, "invalid Gekko packet");
    if (link_->send_packet(PlayInput, 0,
                           {reinterpret_cast<const std::uint8_t*>(data.data()), data.size()}) >= 0)
        return true;
    if (link_->worker)
        return false;  // leave the datagram queued for the next poll
    const auto error = net::last_trouble();
    if (error == net::Trouble::kLater)
        return false;
    check(error == net::Trouble::kGone, "UDP send failed");
    return true;
}
unsigned Room::take_input(std::span<char> dest) {
    auto& queue = link_->inputs;
    if (queue.empty())
        return 0;
    const auto& packet = queue.front();
    const auto size = static_cast<unsigned>(packet.size());
    check(size <= dest.size(), "Gekko receive buffer too small");
    std::memcpy(dest.data(), packet.data(), size);
    queue.pop_front();
    return size;
}
std::uint64_t Room::session() const {
    auto& l = *link_;
    const bool host = l.settings.seat == 1;
    return (std::uint64_t(host ? l.local : l.remote) << 32) | (host ? l.remote : l.local);
}
void Room::check_confirmed(int frame, std::uint64_t state, std::uint64_t inputs,
                           const Output& output) {
    auto& l = *link_;
    check(check_due(frame) && frame == l.last_check + check_interval,
          "invalid confirmed checkpoint");
    l.last_check = frame;
    l.checks.erase(l.checks.begin(), l.checks.lower_bound(frame - 2 * check_interval));
    auto& entry = l.checks[frame];
    entry.local = {state, inputs, output.ta, output.pcm, frame, 1};
    l.send_checks();
    entry.compare(l.passed);
    if (frame == 2 * check_interval - 1 && !l.passed) {
        DREAM_LOG_WARN(Netplay, "Still awaiting periodic checks frame=%d", frame);
        std::fprintf(stderr, "LAN awaiting periodic checks (older peer or packet loss)\n");
    }
}
unsigned Room::checks_passed() const {
    return link_->passed;
}
void Room::negotiate(Boot& boot, Parameters& p, unsigned steps) {
    auto& l = *link_;
    const auto& o = l.settings;
    const bool host = o.seat == 1;
    // The caller's initial defaults can predate several rule changes. Only
    // the scripted driver lets each player request their own timing.
    if (l.revision)
        p = l.reviewed;
    // Each peer creates a fresh AW board locally. The cold-boot barrier
    // checks the resulting machine state before the first network step.
    auto pump = [&] {
        if (boot.sink)
            boot.sink->pump();
    };
    const Hello mine{boot.adapter.compatibility,
                     o.fixed_clock ? boot.rtc : static_cast<std::uint64_t>(std::time(nullptr)),
                     boot.first,
                     steps,
                     o.rules[0],
                     p.delay[o.seat - 1],
                     p.runahead,
                     History::depth,
                     o.seat,
                     o.realtime,
                     o.rules[1],
                     l.revision};
    const auto peer = l.swap(mine, pump);
    require_compatible(mine.compatibility, peer.compatibility);
    check(mine.first == peer.first && mine.steps == peer.steps && mine.rb == peer.rb &&
              peer.seat == 3 - o.seat && mine.paced == peer.paced && mine.revision == peer.revision,
          "build or session mismatch");
    const auto& owner = host ? mine : peer;
    check(o.accepts({peer.rule0, peer.rule1}) && peer.ra <= 3 && peer.delay <= 8,
          "invalid peer settings");
    if (l.revision) {
        check(mine.compatibility == l.reviewed_id && mine.rule0 == peer.rule0 &&
                  mine.rule1 == peer.rule1 && mine.delay == peer.delay && mine.ra == peer.ra,
              "settings changed after ready");
    } else {
        p.delay[2 - o.seat] = peer.delay;
        p.runahead = std::min(p.runahead, peer.ra);
    }
    boot.rules = {owner.rule0, owner.rule1};
    boot.rtc = owner.rtc;
    l.worker = std::make_unique<UdpWorker>(l.fd);
    DREAM_LOG_INFO(Netplay,
                   "Negotiated seat=%u D=%u/%u RA=%u RB=%u protocol=%u core=%u nvram=fresh", o.seat,
                   p.delay[0], p.delay[1], p.effective_ra(), mine.rb, mine.compatibility.protocol,
                   mine.compatibility.core);
    std::printf("LAN ready seat=%u D=%u/%u RA=%u nvram=fresh", o.seat, p.delay[0], p.delay[1],
                p.effective_ra());
    for (std::size_t i = 0; i < o.definitions.size(); ++i)
        std::printf(" %s=%u", o.definitions[i].key, boot.rules[i]);
    std::puts("");
}
// A late correction may reveal a real load one or more steps behind
// the speculative frontier. Agree on the trigger before choosing a common
// comparison point. Neither side can request arbitrary future steps.
int Room::align_load(int marker, Load kind, int simulated, const std::function<void()>& pump) {
    // Called only for a confirmed trigger, never for a speculative load marker.
    link_->worker->set_phase(ReceiveStats::Load);
    const std::array<int, 3> local{marker, static_cast<int>(kind), simulated};
    const auto other = link_->swap(local, pump);
    check(other[0] == marker && other[1] == local[1], "different confirmed loading triggers");
    check(other[2] >= marker && other[2] <= marker + History::depth,
          "invalid peer prediction tail");
    const auto target = std::max(simulated, other[2]);
    DREAM_LOG_INFO(Netplay, "Load %s trigger=%d local=%d peer=%d target=%d",
                   kind == Load::End ? "end" : "begin", marker, simulated, other[2], target);
    std::fprintf(stderr, "load trigger=%d local=%d peer=%d target=%d\n", marker, simulated,
                 other[2], target);
    return target;
}

void Room::barrier(unsigned kind, int frame, std::uint64_t state, std::uint64_t inputs,
                   const Output& output, const std::function<void()>& pump) {
    if (kind == 0)
        link_->worker->set_phase(ReceiveStats::Sync);
    else if (kind == 3)
        link_->worker->set_phase(ReceiveStats::Finish);
    const Point local{state, inputs, output.ta, output.pcm, frame, kind};
    const auto started = Clock::now();
    const auto peer = link_->swap(local, pump);
    std::fprintf(stderr, "barrier=%u frame=%d state=%016llx peer=%016llx\n", kind, frame,
                 wide(state), wide(peer.state));
    if (peer.frame != frame || peer.kind != kind || peer.inputs != inputs || peer.ta != output.ta ||
        peer.pcm != output.pcm || peer.state != state)
        log_desync(local, peer);
    check(peer.frame == frame && peer.kind == kind, "LAN boundary mismatch");
    check(peer.inputs == inputs, "confirmed inputs differ");
    check(peer.ta == output.ta, "confirmed draw commands differ");
    check(peer.pcm == output.pcm, "confirmed guest PCM differs");
    check(peer.state == state, "board memory or devices differ");
    // Load entry (1) stays in lockstep until the matching exit (2) passes.
    if (kind == 0 || kind == 2)
        link_->worker->set_phase(ReceiveStats::Play);
    DREAM_LOG_INFO(Netplay, "Barrier passed kind=%u frame=%d wait_ms=%.2f", kind, frame,
                   std::chrono::duration<double, std::milli>(Clock::now() - started).count());
}
}  // namespace dream::netplay
