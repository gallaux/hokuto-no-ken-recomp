// What differs between Windows, Linux and macOS: the second stack, the big threads, the sockets.
#include <array>
#include <chrono>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "dream/runtime/fenv.h"

#include "boot/big_thread.h"
#include "doctest.h"
#include "netplay/fiber.h"
#include "netplay/transport/sockets.h"

using namespace dream::netplay;

namespace {

struct Talk {
    std::optional<Fiber> fiber;
    std::vector<int> heard;
    int caught = 0;
    double sum = 0;
};

// Uses about `kilobytes` of stack.
int deep(int kilobytes) {
    volatile char room[1024];
    room[0] = static_cast<char>(kilobytes);
    return kilobytes > 1 ? deep(kilobytes - 1) + (room[0] != 0) : 1;
}

}  // namespace

TEST_CASE("a fiber goes on where it left, with its own stack") {
    Talk talk;
    talk.fiber.emplace(
        [](void* given) {
            auto& t = *static_cast<Talk*>(given);
            double own = 0.5;
            for (int i = 0;; ++i) {
                try {
                    if (i % 3 == 2)
                        throw std::runtime_error("inside");
                    own += i;
                } catch (const std::runtime_error&) {
                    ++t.caught;
                }
                t.heard.push_back(i);
                t.sum = own;
                t.fiber->leave();
            }
        },
        &talk);
    CHECK(talk.heard.empty());
    for (int i = 0; i < 300; ++i) {
        talk.fiber->enter();
        REQUIRE(talk.heard.size() == static_cast<std::size_t>(i + 1));
        // The host may throw and catch between two visits.
        CHECK_THROWS_AS(throw std::logic_error("outside"), std::logic_error);
    }
    CHECK(talk.caught == 100);
    double expected = 0.5;
    for (int i = 0; i < 300; ++i) expected += i % 3 == 2 ? 0 : i;
    CHECK(talk.sum == expected);
}

TEST_CASE("a fiber keeps its own rounding mode") {
    namespace fenv = dream::fenv;
    Talk talk;
    const auto before = fenv::current();
    talk.fiber.emplace(
        [](void* given) {
            auto& t = *static_cast<Talk*>(given);
            fenv::apply(fenv::from_fpscr(1));  // round to zero, as the SH-4 often does
            const auto own = fenv::current();
            for (;;) {
                t.caught += fenv::current() == own;
                t.fiber->leave();
            }
        },
        &talk);
    for (int i = 1; i <= 3; ++i) {
        talk.fiber->enter();
        CHECK(fenv::current() == before);
        CHECK(talk.caught == i);
    }
}

TEST_CASE("fibers and big threads have room for deep calls") {
    Talk talk;
    talk.fiber.emplace(
        [](void* given) {
            auto& t = *static_cast<Talk*>(given);
            t.caught = deep(8 * 1024);
            t.fiber->leave();
        },
        &talk);
    talk.fiber->enter();
    CHECK(talk.caught > 0);
#ifndef _WIN32  // there, it is the program's own setting
    int reached = 0;
    dream::boot::BigThread thread([&] { reached = deep(20 * 1024); });
    thread.join();
    CHECK(reached > 0);
#endif
}

TEST_CASE("a big thread can be moved and joined") {
    int ran = 0;
    dream::boot::BigThread later;
    CHECK_FALSE(later.joinable());
    later = dream::boot::BigThread([&] { ++ran; });
    later.join();
    CHECK_FALSE(later.joinable());
    {
        const dream::boot::BigThread waits([&] { ++ran; });
    }
    CHECK(ran == 2);
}

TEST_CASE("sockets say what went wrong in the same words everywhere") {
    const net::Library network;
    REQUIRE(network.good());
    const auto here = net::open_udp(), there = net::open_udp();
    REQUIRE(here != net::kNone);
    REQUIRE(there != net::kNone);
    sockaddr_in first{}, second{};
    first.sin_family = second.sin_family = AF_INET;
    first.sin_addr.s_addr = second.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    REQUIRE(net::take_alone(here));
    REQUIRE(net::bind(here, first));
    REQUIRE(net::local_address(here, first));
    REQUIRE(net::bind(there, second));
    REQUIRE(net::local_address(there, second));

    std::array<char, 64> box{};
    CHECK(net::receive(here, box.data(), 64) < 0);
    CHECK(net::last_trouble() == net::Trouble::kLater);

    const auto third = net::open_udp();
    REQUIRE(net::take_alone(third));
    CHECK_FALSE(net::bind(third, first));
    CHECK(net::last_trouble() == net::Trouble::kTaken);
    net::close(third);

    REQUIRE(net::connect(there, first));
    const std::string large(200, 'x');
    CHECK(net::send(there, large.data(), 200) == 200);
    CHECK(net::send(there, "hello", 5) == 5);
    REQUIRE(net::wait_ready(here, false, 2'000'000) == 1);
    sockaddr_in from{};
    CHECK(net::receive_from(here, box.data(), 64, from) < 0);
    CHECK(net::last_trouble() == net::Trouble::kTooLong);
    REQUIRE(net::wait_ready(here, false, 2'000'000) == 1);
    CHECK(net::receive_from(here, box.data(), 64, from) == 5);
    CHECK(from.sin_port == second.sin_port);
    CHECK(net::wait_ready(here, false, 1000) == 0);

    // Nobody listens any more: news of that comes back by itself.
    net::close(here);
    bool gone = false;
    for (int i = 0; i < 50 && !gone; ++i) {
        gone = net::send(there, "?", 1) < 0 && net::last_trouble() == net::Trouble::kGone;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        gone |=
            net::receive(there, box.data(), 64) < 0 && net::last_trouble() == net::Trouble::kGone;
    }
    CHECK(gone);
    net::close(there);
}

TEST_CASE("a waiter wakes for a datagram and for a call") {
    const net::Library network;
    const auto fd = net::open_udp();
    REQUIRE(fd != net::kNone);
    sockaddr_in self{};
    self.sin_family = AF_INET;
    self.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    REQUIRE(net::bind(fd, self));
    REQUIRE(net::local_address(fd, self));
    {
        net::Waiter waiter(fd);
        waiter.wake();  // before anybody waits
        CHECK(waiter.wait(false));
        std::thread other([&] {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            waiter.wake();
        });
        CHECK(waiter.wait(false));
        other.join();
        CHECK(net::send_to(fd, "1", 1, self) == 1);
        char one = 0;
        int n = -1;
        for (int i = 0; i < 5 && n < 0; ++i) {
            CHECK(waiter.wait(false));
            n = net::receive(fd, &one, 1);
        }
        CHECK(n == 1);
        CHECK(one == '1');
    }
    net::close(fd);
}
