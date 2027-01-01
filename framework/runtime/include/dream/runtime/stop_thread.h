#pragma once

#include <atomic>
#include <memory>
#include <thread>
#include <utility>

namespace dream {

// A thread that is asked to stop, and waited for, when its owner goes. std::jthread does the same,
// but Apple's library has it only since 2025.
class StopThread {
public:
    class Token {
    public:
        explicit Token(std::shared_ptr<const std::atomic<bool>> asked) : asked_(std::move(asked)) {}
        bool stop_requested() const noexcept { return asked_->load(); }

    private:
        std::shared_ptr<const std::atomic<bool>> asked_;
    };

    StopThread() = default;
    // `body` takes a Token.
    template <class Body>
    explicit StopThread(Body body) : asked_(std::make_shared<std::atomic<bool>>(false)) {
        thread_ =
            std::thread([token = Token(asked_), run = std::move(body)]() mutable { run(token); });
    }
    StopThread(StopThread&&) noexcept = default;
    StopThread& operator=(StopThread&& other) noexcept {
        finish();
        asked_ = std::move(other.asked_);
        thread_ = std::move(other.thread_);
        return *this;
    }
    ~StopThread() { finish(); }

    void request_stop() noexcept {
        if (asked_)
            asked_->store(true);
    }
    bool joinable() const noexcept { return thread_.joinable(); }
    void join() { thread_.join(); }

private:
    void finish() {
        request_stop();
        if (thread_.joinable())
            thread_.join();
    }
    std::shared_ptr<std::atomic<bool>> asked_;
    std::thread thread_;
};

}  // namespace dream
