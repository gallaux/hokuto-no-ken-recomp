#include "netplay/transport/udp_worker.h"

#include <cstring>
#include <stdexcept>

#include "dream/log.h"

namespace dream::netplay {

UdpWorker::UdpWorker(net::Handle fd) : fd_(fd), waiter_(fd) {
    thread_ = std::thread(&UdpWorker::run, this);
}

UdpWorker::~UdpWorker() {
    stopping_.store(true);
    waiter_.wake();
    thread_.join();
    constexpr const char* names[]{"boot", "sync", "play", "load", "finish"};
    static_assert(std::size(names) == ReceiveStats::Count);
    unsigned dropped = 0;
    for (unsigned i = 0; i < ReceiveStats::Count; ++i) {
        const auto& c = stats_.by_phase[i];
        dropped += c.dropped;
        DREAM_LOG_INFO(Netplay, "UDP phase=%s packets=%u peak=%u dropped=%u input_dropped=%u",
                       names[i], c.packets, c.peak, c.dropped, c.input_dropped);
    }
    DREAM_LOG_INFO(Netplay,
                   "UDP tx=%u rx=%u tx_peak=%u rx_peak=%u tx_busy=%u rx_dropped=%u "
                   "tx_gap_ms=%lld rx_gap_ms=%lld send_errors=%u recv_errors=%u error=%d",
                   sent_.packets, received_.packets, tx_.peak(), rx_.peak(), full_, dropped,
                   sent_.gap, received_.gap, sent_.errors, received_.errors, error_.load());
}

void UdpWorker::Traffic::record() {
    const auto now = Clock::now();
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - last).count();
    if (packets && elapsed > gap)
        gap = elapsed;
    ++packets;
    last = now;
}

bool UdpWorker::submit(const char* data, int size) noexcept {
    auto* slot = tx_.next();
    if (!slot || size <= 0 || size > static_cast<int>(slot->data.size())) {
        ++full_;
        return false;
    }
    std::memcpy(slot->data.data(), data, size);
    slot->size = size;
    tx_.publish();
    waiter_.wake();
    return true;
}

int UdpWorker::receive(char* data, int capacity) {
    if (error_.load())
        throw std::runtime_error("UDP worker failed");
    const auto* slot = rx_.front();
    if (!slot)
        return 0;
    const auto n = slot->size;
    if (n > capacity)
        throw std::runtime_error("UDP receive buffer too small");
    std::memcpy(data, slot->data.data(), n);
    rx_.pop();
    return n;
}

bool UdpWorker::fail(int code) noexcept {
    error_.store(code);
    return false;
}

bool UdpWorker::flush() noexcept {
    // Limit each pass so a burst cannot starve receive processing or shutdown.
    full_line_ = false;
    for (unsigned i = 0; i < 64; ++i) {
        const auto* packet = tx_.front();
        if (!packet)
            return true;
        if (net::send(fd_, packet->data.data(), packet->size) < 0) {
            const auto code = net::last_error();
            if (net::trouble(code) == net::Trouble::kLater) {
                full_line_ = true;
                return true;
            }
            ++sent_.errors;
            if (net::trouble(code) != net::Trouble::kGone)
                return fail(code);
        } else {
            sent_.record();
        }
        tx_.pop();
    }
    if (tx_.front())
        waiter_.wake();
    return true;
}

bool UdpWorker::drain() noexcept {
    DatagramRing<256>::Packet scratch;
    for (unsigned i = 0; i < 64; ++i) {
        auto* slot = rx_.next();
        auto& packet = slot ? *slot : scratch;
        const auto n = net::receive(fd_, packet.data.data(), static_cast<int>(packet.data.size()));
        if (n < 0) {
            const auto code = net::last_error();
            const auto what = net::trouble(code);
            if (what == net::Trouble::kLater)
                return true;
            ++received_.errors;
            if (what == net::Trouble::kGone || what == net::Trouble::kTooLong)
                continue;
            return fail(code);
        }
        if (!n)
            continue;
        received_.record();
        // Snapshot the phase before publishing a packet that can advance it.
        // A ring still full from the previous phase counts as full here too.
        auto& phase = stats_.current();
        if (slot)
            packet.size = n;
        phase.record(slot ? rx_.publish() : rx_.capacity, !slot);
    }
    return true;
}

void UdpWorker::run() noexcept {
    while (!stopping_.load()) {
        if (!waiter_.wait(full_line_)) {
            fail(net::last_error());
            return;
        }
        if (!flush() || !drain())
            return;
    }
    flush();  // best effort for the final ACK, never wait for a stalled peer
}
}  // namespace dream::netplay
