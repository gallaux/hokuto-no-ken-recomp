#include "netplay/online_service.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <optional>
#include <utility>

#include "dream/log.h"

#include "boot/boot_video.h"
#include "boot/online.h"
#include "netplay/lobby.h"
#include "netplay/router.h"
#include "netplay/session_profile.h"
#include <SDL3/SDL.h>

namespace dream::netplay {
namespace {

using boot::online;
using boot::OnlineRequest;
using boot::OnlineState;
using boot::OnlineView;

// In the letters the game's screens have.
std::string explain(std::string_view what, const Adapter& adapter, const std::string& peer) {
    if (what == "local player left" || what == "match over")
        return {};
    if (what == "peer left")
        return adapter.leaving && adapter.leaving()
                   ? ""
                   : (peer.empty() ? "The other player" : peer) + " left";
    if (what == "P2P lobby timeout")
        return "Nobody answered";
    if (what == "netplay protocol mismatch" || what == "simulation core or mode mismatch" ||
        what == "game revision or cartridge mismatch" ||
        what == "netplay rules or patches mismatch" ||
        what == "netplay translation plan or patches mismatch" ||
        what == "build or session mismatch")
        return "Not the same version or PS2 files";
    if (what == "cannot open UDP port")
        return "The network port could not be opened";
    if (what == "confirmed frame mismatch" || what == "Gekko desync detected" ||
        what.starts_with("confirmed ") || what == "board memory or devices differ")
        return "The two games came apart";
    if (what == "Gekko peer disconnected" || what.find("timeout") != what.npos)
        return "The connection was lost";
    return "The match stopped";
}

bool asks_router() {
    return std::getenv("DREAM_NO_ROUTER") == nullptr;
}

}  // namespace

struct OnlineService::Impl {
    Adapter adapter;
    std::function<PlayMatch(const Boot&)> play;
    std::unique_ptr<RoomFinder> finder;
    std::unique_ptr<Lobby> lobby;
    RoomOptions options;
    bool host = false, start = false;
    std::future<Opening> asking;
    Opening opening;
    std::future<void> closing;

    // Lets go of the port on a thread of its own: a router can take its time.
    void close_port() {
        if (asking.valid() || opening.ok)
            closing = std::async(std::launch::async,
                                 [asked = std::move(asking), was = std::exchange(opening, {}),
                                  before = std::move(closing)]() mutable {
                                     close_router(asked.valid() ? asked.get() : was);
                                 });
    }
    void leave(OnlineState state, std::string notice) {
        lobby.reset();
        start = false;
        close_port();
        online.update([&](OnlineView& v) {
            v = {};
            v.state = state;
            v.notice = std::move(notice);
        });
    }

    void open(bool as_host, const std::string& name, const std::string& address,
              std::uint32_t rules) {
        leave(as_host ? OnlineState::kHosting : OnlineState::kCalling, {});
        online.update([&](OnlineView& v) { v.host = as_host; });
        options = RoomOptions(adapter.rules);
        options.window = options.realtime = true;
        if (const char* line =
                std::getenv("DREAM_MATCH_LINE"))  // for tests: a worse one, "60 20 3"
            std::sscanf(line, "%u %u %u", &options.network.lag_ms, &options.network.jitter_ms,
                        &options.network.loss_pct);
        options.seat = as_host ? 1u : 2u;
        host = as_host;
        options.name = clean_name(name);
        if (as_host) {
            options.rules[0] = rules;
        } else if (const auto where = read_code(address)) {
            options.peer = where->ip;
            options.port = where->port;
        } else {
            leave(OnlineState::kFailed, "That code has a mistake");
            std::fprintf(stderr, "online over: %s\n", online.view().notice.c_str());
            return;
        }
        lobby = std::make_unique<Lobby>(options, Parameters{{2, 2}, 1}, adapter.compatibility);
        options.port = lobby->state().port;
        if (host && asks_router())
            asking = std::async(std::launch::async, open_router, options.port);
        online.update([&](OnlineView& v) {
            v.state = host ? OnlineState::kHosting : OnlineState::kCalling;
            v.host = host;
            v.router = host && asks_router() ? "Asking your router" : "";
        });
    }

    void hear_router() {
        if (!asking.valid() ||
            asking.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;
        opening = asking.get();
        const auto port = std::to_string(options.port);
        online.update([&](OnlineView& v) {
            if (opening.ok) {
                v.code = code_of({opening.ip, opening.port});
                v.router.clear();
            } else if (is_public(opening.ip)) {
                v.code = code_of({opening.ip, options.port});
                v.router = "Your router said no - open UDP port " + port + " in it";
            } else if (!opening.ip.empty()) {
                v.router = "Your provider shares your address - host from the other side";
            } else {
                v.router = "Your router did not answer - this network only";
            }
        });
    }

    // The room both agreed on, once they have.
    std::unique_ptr<Room> turn() {
        auto room = lobby->poll();
        const auto& now = lobby->state();
        if (!room && now.connected) {
            if (!host) {
                lobby->ready(true);
            } else if (start && !now.local_ready) {
                // More delay on a long line, or there is too much to take back.
                const unsigned ping = now.rtt_ms.value_or(60);
                const unsigned delay = 2 + std::min(3u, ping > 90 ? (ping - 40) / 50 : 0u);
                lobby->set_rules(now.rules, delay, 1);
                if (now.peer_ready)
                    lobby->ready(true);
            }
        }
        online.update([&](OnlineView& v) {
            if (now.connected && v.state != OnlineState::kStarting)
                v.state = start ? OnlineState::kStarting : OnlineState::kTogether;
            v.names[host ? 0 : 1] = options.name.data();
            v.names[host ? 1 : 0] = now.peer_name;
            v.ping = now.rtt_ms ? static_cast<int>(*now.rtt_ms) : -1;
        });
        return room;
    }
};

OnlineService::OnlineService(Adapter adapter, std::function<PlayMatch(const Boot&)> play)
    : impl_(std::make_shared<Impl>()) {
    impl_->adapter = adapter;
    impl_->play = std::move(play);
    online.available = true;
}
OnlineService::~OnlineService() {
    impl_->lobby.reset();
    impl_->close_port();
}

boot::LobbyExit OnlineService::poll(boot::Live& live, const std::string& config,
                                    boot::StartMatch& match) {
    auto& s = *impl_;
    std::unique_ptr<Room> room;
    try {
        std::string name, address;
        std::uint32_t rules = 0;
        switch (online.take_request(name, address, rules)) {
            case OnlineRequest::kNone:
                break;
            case OnlineRequest::kHost:
                s.open(true, name, {}, rules);
                break;
            case OnlineRequest::kJoin:
                s.open(false, name, address, 0);
                break;
            case OnlineRequest::kStart:
                s.start = s.host && s.lobby && s.lobby->state().connected;
                break;
            case OnlineRequest::kCopyCode:
                if (const auto code = online.view().code; !code.empty())
                    SDL_SetClipboardText(code.c_str());
                break;
            case OnlineRequest::kLeave:
                s.leave(OnlineState::kOff, {});
                break;
        }
        if (online.search && !s.lobby) {
            if (!s.finder)
                s.finder = std::make_unique<RoomFinder>(s.adapter.compatibility);
            auto list = s.finder->poll();
            online.update([&](OnlineView& v) {
                v.games.clear();
                for (auto& found : list)
                    v.games.push_back({std::move(found.address), std::move(found.name)});
            });
        } else {
            s.finder.reset();
        }
        if (!s.lobby)
            return boot::LobbyExit::Resume;
        s.hear_router();
        room = s.turn();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "online: %s\n", e.what());
        const auto peer = s.lobby ? s.lobby->state().peer_name : std::string{};
        s.leave(OnlineState::kFailed, explain(e.what(), s.adapter, peer));
        std::fprintf(stderr, "online over: %s\n", online.view().notice.c_str());
        return boot::LobbyExit::Resume;
    }
    if (!room)
        return boot::LobbyExit::Resume;

    // The socket goes on into the match; everything else of the offline game is torn down.
    s.options.rules = s.lobby->state().rules;
    s.options.ready = true;
    const auto& agreed = s.lobby->state();
    const Parameters timing{{agreed.delay, agreed.delay}, agreed.ra};
    s.lobby.reset();
    s.start = false;
    Boot start;
    start.config = config;
    start.first = s.adapter.first_step;
    start.adapter = s.adapter;
    live.window.set_typing(false);
    match = [service = impl_, start, timing, options = s.options,
             shared = std::make_shared<std::unique_ptr<Room>>(std::move(room))](
                render::Window& window, const char* executable, const boot::GameProfile& game) {
        std::string notice;
        bool closed = false;
        window.set_event_callback(nullptr, nullptr);
        window.cancel_capture();
        window.set_escape_quits(false);
        if (!window.poll(true))
            return false;
        try {
            // A machine of its own, started afresh on both sides.
            SessionProfile session(executable, game, start.config, start.adapter);
            auto picture = start_window(window, session);
            const auto play = service->play(start);
            play_window(
                *picture, session, options.volume,
                [&](OutputSink& sink) { return play(session, **shared, options, timing, &sink); },
                closed);
        } catch (const std::exception& e) {
            std::fprintf(stderr, "online match: %s\n", e.what());
            notice =
                explain(e.what(), start.adapter, online.view().names[options.seat == 1 ? 1 : 0]);
        }
        std::fprintf(stderr, "online over: %s\n", notice.c_str());
        shared->reset();
        service->close_port();
        online.returned = true;
        online.update([&](OnlineView& v) {
            v = {};
            v.state = notice.empty() ? OnlineState::kOff : OnlineState::kFailed;
            v.notice = notice;
        });
        return !closed;
    };
    return boot::LobbyExit::Start;
}

}  // namespace dream::netplay
