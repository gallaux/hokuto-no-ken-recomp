#if defined(__APPLE__) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700  // or there is no ucontext
#define _DARWIN_C_SOURCE
#endif

#include "netplay/fiber.h"

#include <cstddef>
#include <memory>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#if defined(_M_IX86)
#include <immintrin.h>
#endif
#else
#include "dream/runtime/fenv.h"

#include <sys/mman.h>
#include <ucontext.h>
#include <unistd.h>
#endif

namespace dream::netplay {
namespace {
constexpr std::size_t kStack = std::size_t{16} << 20;
}

#ifdef _WIN32

namespace {
#ifdef _M_IX86
// XP does not support FIBER_FLAG_FLOAT_SWITCH. Each fiber keeps its own
// x87 and SSE context on its stack, including the SH-4 rounding mode.
constexpr DWORD kFlags = 0;
__declspec(noinline) void switch_to(void* target) {
    alignas(16) unsigned char state[512];
    _fxsave(state);
    SwitchToFiber(target);
    _fxrstor(state);
}
#else
constexpr DWORD kFlags = FIBER_FLAG_FLOAT_SWITCH;
void switch_to(void* target) {
    SwitchToFiber(target);
}
#endif
}  // namespace

struct Fiber::State {
    Body body;
    void* argument;
    void* host = nullptr;
    void* own = nullptr;
    static void CALLBACK start(void* self) {
        const auto& s = *static_cast<State*>(self);
        s.body(s.argument);
    }
};

Fiber::Fiber(Body body, void* argument) : state_(new State{body, argument}) {
#ifdef _M_IX86
    state_->host = ConvertThreadToFiber(nullptr);
#else
    state_->host = ConvertThreadToFiberEx(nullptr, kFlags);
#endif
    if (state_->host)
        state_->own = CreateFiberEx(65536, kStack, kFlags, State::start, state_);
    if (state_->own)
        return;
    if (state_->host)
        ConvertFiberToThread();
    delete state_;
    throw std::runtime_error("cannot create guest fiber");
}
Fiber::~Fiber() {
    DeleteFiber(state_->own);
    ConvertFiberToThread();
    delete state_;
}
void Fiber::enter() {
    switch_to(state_->own);
}
void Fiber::leave() {
    switch_to(state_->host);
}

#else

#if defined(__APPLE__)
#pragma clang diagnostic ignored "-Wdeprecated-declarations"  // it works, on both kinds of Mac
#endif

struct Fiber::State {
    Body body;
    void* argument;
    ucontext_t host{}, own{};
    void* stack = MAP_FAILED;
    std::size_t size = 0;
    // makecontext only passes ints.
    static inline thread_local State* starting = nullptr;
    static void start() {
        const auto& s = *starting;
        s.body(s.argument);
    }
    // Not every system keeps the rounding mode with the rest.
    static void swap(ucontext_t& from, ucontext_t& to) {
        const auto mode = fenv::current();
        swapcontext(&from, &to);
        fenv::apply(mode);
    }
};

Fiber::Fiber(Body body, void* argument) : state_(new State{body, argument}) {
    auto& s = *state_;
    const auto page = static_cast<std::size_t>(sysconf(_SC_PAGESIZE));
    s.size = kStack + page;
    s.stack = mmap(nullptr, s.size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    // The lowest page stops a stack that grows too far.
    if (s.stack == MAP_FAILED || mprotect(s.stack, page, PROT_NONE) != 0 ||
        getcontext(&s.own) != 0) {
        if (s.stack != MAP_FAILED)
            munmap(s.stack, s.size);
        delete state_;
        throw std::runtime_error("cannot create guest fiber");
    }
    s.own.uc_stack.ss_sp = static_cast<char*>(s.stack) + page;
    s.own.uc_stack.ss_size = kStack;
    s.own.uc_link = nullptr;
    makecontext(&s.own, &State::start, 0);
}
Fiber::~Fiber() {
    munmap(state_->stack, state_->size);
    delete state_;
}
void Fiber::enter() {
    State::starting = state_;
    State::swap(state_->host, state_->own);
}
void Fiber::leave() {
    State::swap(state_->own, state_->host);
}

#endif

}  // namespace dream::netplay
