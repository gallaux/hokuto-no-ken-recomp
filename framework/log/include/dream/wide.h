#pragma once

#include <cstdint>

namespace dream {

// For %llu and %llx: std::uint64_t is "unsigned long" on Linux.
constexpr unsigned long long wide(std::uint64_t value) noexcept {
    return value;
}

}  // namespace dream
