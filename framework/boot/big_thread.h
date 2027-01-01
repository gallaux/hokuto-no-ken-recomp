#pragma once

#include <exception>
#include <functional>
#include <memory>
#include <system_error>
#include <thread>
#include <utility>

#ifndef _WIN32
#include <pthread.h>
#endif

namespace dream::boot {

// A thread for the game itself, whose routines nest several megabytes deep. On Windows threads get
// the program's stack size (see game/CMakeLists.txt); a Mac gives them half a megabyte.
class BigThread {
public:
    BigThread() = default;
    explicit BigThread(std::function<void()> body) {
#ifdef _WIN32
        thread_ = std::thread(std::move(body));
#else
        auto run = std::make_unique<std::function<void()> >(std::move(body));
        pthread_attr_t how;
        pthread_attr_init(&how);
        int failed = pthread_attr_setstacksize(&how, std::size_t{64} << 20);
        if (!failed)
            failed = pthread_create(
                &thread_, &how,
                [](void* given) -> void* {
                    const std::unique_ptr<std::function<void()> > call(
                        static_cast<std::function<void()>*>(given));
                    (*call)();
                    return nullptr;
                },
                run.get());
        pthread_attr_destroy(&how);
        if (failed)
            throw std::system_error(failed, std::generic_category(), "cannot start a thread");
        [[maybe_unused]] auto* given = run.release();
        joinable_ = true;
#endif
    }
    BigThread(BigThread&& other) noexcept { *this = std::move(other); }
    BigThread& operator=(BigThread&& other) noexcept {
        if (joinable())
            std::terminate();
        std::swap(thread_, other.thread_);
#ifndef _WIN32
        std::swap(joinable_, other.joinable_);
#endif
        return *this;
    }
    ~BigThread() {
        if (joinable())
            join();
    }

#ifdef _WIN32
    bool joinable() const noexcept { return thread_.joinable(); }
    void join() { thread_.join(); }

private:
    std::thread thread_;
#else
    bool joinable() const noexcept { return joinable_; }
    void join() {
        pthread_join(thread_, nullptr);
        joinable_ = false;
    }

private:
    pthread_t thread_{};
    bool joinable_ = false;
#endif
};

}  // namespace dream::boot
