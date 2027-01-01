#pragma once

// A second stack on the same thread. The game runs on it and stops anywhere, in the middle of a
// frame, while the match decides what comes next. A thread of its own would not do: the engine
// keeps some of its state per thread.

namespace dream::netplay {

class Fiber {
public:
    using Body = void (*)(void*);
    // Runs nothing yet. `body` ends with a last leave(), and never returns.
    Fiber(Body body, void* argument);
    ~Fiber();
    Fiber(const Fiber&) = delete;
    Fiber& operator=(const Fiber&) = delete;

    void enter();  // go on with the body, until it leaves
    void leave();  // from the body

private:
    struct State;
    State* state_;
};

}  // namespace dream::netplay
