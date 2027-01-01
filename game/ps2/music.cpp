// PS2 music (48 kHz stereo) in place of the arcade's 22 kHz mono ADPCM.
//
// The arcade streams ADPCM from the cartridge through a ring buffer in sound RAM. Each 32-byte
// block of that data is recognised by its checksum, which gives the exact track and position, and
// the matching PS2 sample is returned instead. The emulated channel still owns looping, fades,
// volume and stopping, so the music follows the game with no knowledge of its sound driver.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

#include "dream/runtime/aica/mixer.h"

#include "game/ps2/mapped_file.h"
#include "game/ps2/patches.h"

namespace hnk {

bool g_ps2_mixes = false;  // changed by the settings and by the Option screen

// The PS2-only song. An arcade song runs underneath, for its volume, fades and stopping.
std::atomic<std::uint32_t> g_namida{0};  // 0 off, otherwise a new number each time it starts
namespace {

constexpr std::uint32_t kNamida = 20;
constexpr std::uint32_t kMusicStream = 0x18000,
                        kMusicStreamEnd = 0x1c020;  // its ring in sound memory

using dream::boot::Patch;
using dream::boot::PatchOptions;

constexpr std::uint32_t kBlock = 32;  // bytes of ADPCM, 64 samples
constexpr double kRatio = 48000.0 / 22050.0;

// Songs whose PS2 version is a different mix, not just a cleaner copy. They have their own switch.
// Measured against the arcade: every other track correlates at 0.95 or better.
constexpr bool different_mix(std::uint32_t track) {
    return track == 11 || track == 17;
}

std::uint32_t crc32(const std::uint8_t* p, std::size_t n) {
    static const auto table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    std::uint32_t c = ~0u;
    while (n--) c = table[(c ^ *p++) & 255] ^ (c >> 8);
    return ~c;
}

struct Track {
    std::uint32_t id, bytes;
    std::int32_t lag;
    float gain;
    std::uint64_t offset, frames;
};
static_assert(sizeof(Track) == 32);
struct Entry {
    std::uint32_t crc, where;  // track << 24 | block
};

class Pack {
public:
    Pack() : file_(pack_dir() / "music.pak") {
        const auto b = file_.bytes();
        if (b.size() < 16 || std::memcmp(b.data(), "HNKMUS1", 8) != 0)
            return;
        std::uint32_t tracks, blocks;
        std::memcpy(&tracks, &b[8], 4);
        std::memcpy(&blocks, &b[12], 4);
        if (16 + std::uint64_t{tracks} * 32 + std::uint64_t{blocks} * 8 > b.size() || tracks > 255)
            return;
        for (std::uint32_t i = 0; i < tracks; ++i) {
            Track t;
            std::memcpy(&t, &b[16 + std::size_t{i} * 32], 32);
            if (t.id > 255 || t.offset > b.size() || t.frames > (b.size() - t.offset) / 4)
                return;
            tracks_[t.id] = t;
        }
        index_ = {reinterpret_cast<const Entry*>(&b[16 + std::size_t{tracks} * 32]), blocks};
        ready = true;
    }
    // `next` is the block that would follow the previous one, preferred when data repeats.
    std::uint32_t locate(const std::uint8_t* data, std::uint32_t next) const {
        const auto crc = crc32(data, kBlock);
        auto it = std::lower_bound(index_.begin(), index_.end(), crc,
                                   [](const Entry& e, std::uint32_t v) { return e.crc < v; });
        if (it == index_.end() || it->crc != crc)
            return 0;
        const auto first = it;
        for (; it != index_.end() && it->crc == crc; ++it)
            if (it->where == next)
                return next;
        return first + 1 == it ? first->where : 0;  // repeated data without context is ambiguous
    }
    bool read(std::uint32_t where, double sample, std::int32_t& left, std::int32_t& right) const {
        const auto& t = tracks_[where >> 24];
        const double at = ((where & 0xFFFFFF) * 64.0 + sample) * kRatio + t.lag;
        if (at < 1 || at + 3 >= static_cast<double>(t.frames))
            return false;
        const auto i = static_cast<std::uint64_t>(at);
        const auto f = static_cast<float>(at - static_cast<double>(i));
        std::int16_t s[8];
        std::memcpy(s, file_.bytes().data() + t.offset + (i - 1) * 4, sizeof s);
        const auto cubic = [f, &t](float a, float b, float c, float d) {
            const float v =
                b +
                0.5f * f * (c - a + f * (2 * a - 5 * b + 4 * c - d + f * (3 * (b - c) + d - a)));
            return static_cast<std::int32_t>(
                std::lround(std::clamp(v * t.gain, -32768.f, 32767.f)));
        };
        left = cubic(s[0], s[2], s[4], s[6]);
        right = cubic(s[1], s[3], s[5], s[7]);
        return true;
    }
    // Blocks in a song, for the one that repeats by itself.
    std::uint32_t blocks(std::uint32_t track) const {
        return static_cast<std::uint32_t>(static_cast<double>(tracks_[track].frames) / kRatio / 64);
    }
    bool ready = false;

private:
    MappedFile file_;
    std::array<Track, 256> tracks_{};
    std::span<const Entry> index_;
};

const Pack& pack() {
    static const Pack instance;
    return instance;
}

class Source final : public dream::aica::SampleSource {
public:
    bool sample(unsigned channel, const std::uint8_t* aram, std::uint32_t address, bool high,
                std::uint32_t fraction, std::int32_t& left, std::int32_t& right) override {
        auto& c = channels_[channel & 63];
        const auto block = address / kBlock;
        const double at = (address % kBlock) * 2 + (high ? 1 : 0) + fraction / 1024.0;
        if (const auto start = g_namida.load(std::memory_order_relaxed);
            start && address >= kMusicStream && address < kMusicStreamEnd) {
            if (start != namida_start_) {
                namida_start_ = start;
                namida_at_ = 0;
                c.block = block;
            } else if (block != c.block) {
                c.block = block;
                namida_at_ = (namida_at_ + 1) % std::max(1u, pack().blocks(kNamida) - 1);
            }
            c.where = 0;
            if (!pack().read(kNamida << 24 | namida_at_, at, left, right))
                left = right = 0;
            return true;
        }
        // Checking the first word as well catches a new sound that reuses the same address.
        std::uint32_t word;
        std::memcpy(&word, aram + std::size_t{block} * kBlock, 4);
        if (block != c.block || word != c.word) {
            const auto next = c.where ? c.where + 1 : 0;
            c.where = pack().locate(aram + std::size_t{block} * kBlock, next);
            // Near-silent blocks can match an unrelated song. A new position only counts when the
            // data after it continues the same song.
            if (c.where && c.where != next &&
                pack().locate(aram + (std::size_t{block} + 1) * kBlock, c.where + 1) != c.where + 1)
                c.where = 0;
            c.block = block;
            c.word = word;
            ++(c.where ? matched : unmatched);
            static const bool trace = std::getenv("HNK_MUSIC_TRACE") != nullptr;
            if (c.where && trace)
                std::fprintf(stderr, "music track %u block %u channel %u\n", c.where >> 24,
                             c.where & 0xFFFFFF, channel);
            if (c.where && (c.where >> 24) != last_track) {
                last_track = c.where >> 24;
                std::printf("ps2 music: track %u%s\n", last_track,
                            different_mix(last_track) && !g_ps2_mixes ? " (arcade version)" : "");
            }
        }
        if (!c.where || (different_mix(c.where >> 24) && !g_ps2_mixes))
            return false;
        return pack().read(c.where, at, left, right);
    }
    std::uint64_t matched = 0, unmatched = 0;
    std::uint32_t last_track = 0;

private:
    std::uint32_t namida_start_ = 0, namida_at_ = 0;
    struct Channel {
        std::uint32_t block = ~0u, word = 0, where = 0;
    };
    std::array<Channel, 64> channels_{};
};

constexpr std::array<const char*, 2> kArcadePs2{"Arcade", "PS2"};

class Music final : public Patch {
public:
    Music()
        : Patch({"ps2_music",
                 "Music",
                 "The PS2's soundtrack is stereo at 48 kHz, the arcade's is mono.",
                 dream::MenuOption::either(kArcadePs2, true),
                 false,
                 {},
                 dream::PatchPage::Sound}) {}
    ~Music() override {
        if (dream::aica::Mixer::source == &source_)
            dream::aica::Mixer::source = nullptr;
        if (source_.matched)
            std::printf("ps2 music: %llu blocks played from the PS2 soundtrack\n",
                        static_cast<unsigned long long>(source_.matched));
    }
    bool configure(int value, const PatchOptions&) override {
        const bool on = value != 0 && pack().ready;
        if (value && !pack().ready)
            std::fprintf(stderr, "ps2 music: %s is missing or damaged\n",
                         (pack_dir() / "music.pak").string().c_str());
        if (on)
            dream::aica::Mixer::source = &source_;
        return on;
    }

private:
    Source source_;
};

class AlternateMixes final : public Patch {
public:
    AlternateMixes()
        : Patch({"ps2_alternate_mixes",
                 "Song mixes",
                 "Two songs were remixed for the PS2. Needs its music.",
                 dream::MenuOption::either(kArcadePs2, false),
                 false,
                 {},
                 dream::PatchPage::Sound,
                 false,
                 "edition",
                 1}) {}
    bool configure(int value, const PatchOptions&) override {
        g_ps2_mixes = value != 0;
        return g_ps2_mixes;
    }
};

}  // namespace

bool has_namida() {
    return dream::aica::Mixer::source && pack().ready && pack().blocks(kNamida) > 1;
}

std::unique_ptr<Patch> make_alternate_mixes_patch() {
    return std::make_unique<AlternateMixes>();
}

std::unique_ptr<Patch> make_music_patch() {
    return std::make_unique<Music>();
}

}  // namespace hnk
