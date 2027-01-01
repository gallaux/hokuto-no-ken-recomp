#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Between a game's own online screens and the host program that owns the network.
namespace dream::boot {

enum class OnlineState {
    kOff,
    kHosting,   // waiting for somebody, the code is known or on its way
    kCalling,   // a host was named, no answer yet
    kTogether,  // both are here; the host starts
    kStarting,
    kFailed  // see `notice`
};
enum class OnlineRequest { kNone, kHost, kJoin, kStart, kCopyCode, kLeave };

struct OnlineGame {
    std::string address, name;
};

struct OnlineView {
    OnlineState state = OnlineState::kOff;
    bool host = false;
    std::string code;    // to give to the other player; empty while the router is being asked
    std::string router;  // what became of that
    std::string notice;  // why the last attempt or match ended
    int ping = -1;
    std::string names[2];  // the host's and the guest's, once they are together. May be empty
    std::vector<OnlineGame> games;  // hosted on this network
};

class Online {
public:
    std::atomic<bool> available{false};  // this build can
    std::atomic<bool> search{false};     // set by the game: list the games on this network
    std::atomic<bool> typing{false};     // set by the game: the keyboard writes
    std::atomic<bool> returned{false};   // set by the host: this start follows a match

    OnlineView view() {
        std::lock_guard lock(mutex_);
        return view_;
    }
    template <class Change>
    void update(Change change) {
        std::lock_guard lock(mutex_);
        change(view_);
    }

    void ask(OnlineRequest what, std::string name = {}, std::string address = {},
             std::uint32_t rules = 0) {
        std::lock_guard lock(mutex_);
        request_ = what;
        name_ = std::move(name);
        address_ = std::move(address);
        rules_ = rules;
        // At once, or the game would still see how the last attempt ended.
        if (what == OnlineRequest::kHost || what == OnlineRequest::kJoin) {
            view_ = {};
            view_.host = what == OnlineRequest::kHost;
            view_.state = view_.host ? OnlineState::kHosting : OnlineState::kCalling;
        }
    }
    OnlineRequest take_request(std::string& name, std::string& address, std::uint32_t& rules) {
        std::lock_guard lock(mutex_);
        name = name_;
        address = address_;
        rules = rules_;
        return std::exchange(request_, OnlineRequest::kNone);
    }

    // Typed characters; "\b", "\r" and "\x1b" for Backspace, Return and Escape.
    void type(std::string_view text) {
        std::lock_guard lock(mutex_);
        if (typed_.size() < 256)
            typed_ += text;
    }
    std::string take_typed() {
        std::lock_guard lock(mutex_);
        return std::exchange(typed_, {});
    }

private:
    std::mutex mutex_;
    OnlineView view_;
    OnlineRequest request_ = OnlineRequest::kNone;
    std::string name_, address_, typed_;
    std::uint32_t rules_ = 0;
};
inline Online online;

}  // namespace dream::boot
