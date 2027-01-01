#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <vector>

#include "dream/runtime/maple/maple.h"

namespace dream::netplay {

// For tests: DREAM_MATCH_KEYS plays this side of an online match without a player. A comma apart,
// "start@600" holds a button for 8 frames, "mash@900-6000" random ones, and "gone@700" ends the
// program there as if the power went, "quit@700" leaves the match as the engine's menu does. Frames
// count what this side was asked for.
class MatchScript {
public:
    MatchScript() {
        const char* text = std::getenv("DREAM_MATCH_KEYS");
        while (text && *text) {
            char name[16]{};
            unsigned from = 0, to = 0;
            int used = 0;
            if (std::sscanf(text, "%15[a-z]@%u%n", name, &from, &used) < 2)
                break;
            text += used;
            to = from + 8;
            if (*text == '-' && std::sscanf(text, "-%u%n", &to, &used) == 1)
                text += used;
            text += *text == ',';
            steps_.push_back({name, from, to});
        }
        if (const char* seed = std::getenv("DREAM_MATCH_SEED"))
            random_ += static_cast<std::uint32_t>(std::atoi(seed)) * 7919u;
    }
    explicit operator bool() const { return !steps_.empty(); }

    std::uint32_t next() {
        std::uint32_t held = 0;
        for (const auto& s : steps_) {
            if (frame_ < s.from || frame_ >= s.to)
                continue;
            if (s.name == "gone") {
                std::fflush(nullptr);
                std::_Exit(9);
            }
            if (s.name == "quit")
                throw std::runtime_error("local player left");
            held |= s.name == "mash" ? mash() : bit(s.name);
        }
        ++frame_;
        return held;
    }

private:
    struct Step {
        std::string name;
        unsigned from, to;
    };

    std::uint32_t mash() {
        if (frame_ % 5 == 0) {
            random_ = random_ * 1664525u + 1013904223u;
            constexpr std::uint32_t ways[]{maple::kLeft,
                                           maple::kRight,
                                           maple::kDown,
                                           maple::kDown | maple::kRight,
                                           maple::kDown | maple::kLeft,
                                           maple::kUp,
                                           0,
                                           maple::kRight};
            constexpr std::uint32_t hits[]{maple::kA, maple::kB, maple::kX, maple::kY,
                                           maple::kC, 0,         0,         maple::kA | maple::kX};
            mashed_ = ways[random_ >> 20 & 7] | hits[random_ >> 26 & 7];
        }
        return mashed_;
    }
    static std::uint32_t bit(const std::string& name) {
        return name == "start"   ? std::uint32_t{maple::kStart}
               : name == "up"    ? std::uint32_t{maple::kUp}
               : name == "down"  ? std::uint32_t{maple::kDown}
               : name == "left"  ? std::uint32_t{maple::kLeft}
               : name == "right" ? std::uint32_t{maple::kRight}
               : name == "a"     ? std::uint32_t{maple::kA}
               : name == "b"     ? std::uint32_t{maple::kB}
               : name == "x"     ? std::uint32_t{maple::kX}
               : name == "y"     ? std::uint32_t{maple::kY}
                                 : 0u;
    }

    std::vector<Step> steps_;
    unsigned frame_ = 0;
    std::uint32_t random_ = 2463534242u, mashed_ = 0;
};

}  // namespace dream::netplay
