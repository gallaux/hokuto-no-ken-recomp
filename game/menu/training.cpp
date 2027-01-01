// Training mode. The pause menu that sets it up is in pause.cpp.
//
// Rules from the PS2 training module (SLPM_666.60, 0x2c0200 every frame, 0x2c0d50 on a change). The
// arcade keeps its player records at the same offsets, so the same writes have the same effect.
#include "game/menu/training.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <utility>

#include "game/menu/engine.h"
#include "game/menu/key_config.h"
#include "game/menu/session.h"
#include "game/menu/testing.h"
#include "game/native/native.h"
#include "patches/patches.h"

namespace hnk {

using namespace engine;

namespace {

constexpr std::uint32_t kController =
    0x8c19bd78;  // per side: +8 source, +12 scripted buttons, +24 held
constexpr std::uint32_t kStartComputer = 0x8c11905a, kComputer = 0x8c119044;
constexpr std::uint32_t kFillBoost = 0x8c100fb8;
constexpr std::uint32_t kBusy = 0x38;  // being hit, down or in the air
// The arcade kept its developers' input recorder: 1200 frames, three seconds of warning first.
constexpr std::uint32_t kRecord = 0x8c011a94, kReplay = 0x8c011ab8;  // (1 start, 0 stop)
constexpr std::uint32_t kRecordOn = 0x8c19d4b0, kReplayOn = 0x8c19d4b2, kWarning = 0x8c19d4ac;
constexpr std::uint32_t kRecorded = 0x8c19d4b4, kReplayed = 0x8c19d4b6;
enum Source : std::uint32_t { kFromPad = 0, kFromComputer = 1, kScripted = 2, kRecorder = 4 };
enum Pose : int { kLying1 = 93, kLying2 = 94 };
constexpr int kFullLife = 192, kFullBoost = 222;
constexpr float kFullAura = 256.0f;

enum Opponent { kPlayer, kCpu, kDummy };

std::uint32_t controller(int p) {
    return kController + kPadStride * static_cast<std::uint32_t>(p);
}

void fill_gauges(const Ctx& c, Memory& m, bool infinite_only) {
    const auto& t = session.training;
    for (int p = 0; p < 2; ++p) {
        if (t.aura > (infinite_only ? 1 : 0))
            write_float(m, record(m, p) + 176, kFullAura);
        if (t.boost > (infinite_only ? 1 : 0) && m.read16(record(m, p) + 226) != kFullBoost)
            call(c, m, kFillBoost, static_cast<std::uint32_t>(p));
    }
}

int pose(Memory& m, int p) {
    return half(m, fighter(m, p) + 18);
}
std::uint32_t towards(Memory& m, int p) {
    return m.read8(fighter(m, p) + 82) == 0xff ? kLeft : kRight;
}

// PS2 0x207700: may act on being knocked away.
bool can_recover(Memory& m, int p) {
    const auto r = record(m, p);
    return !(m.read32(r) & 0x10000) && !half(m, r + 220) &&
           static_cast<std::int32_t>(m.read32(r + 252)) <= 0;
}

void stop_recorder(const Ctx& c, Memory& m) {
    session.training.recording = session.training.playing = 0;
    call(c, m, kRecord, 0);
    call(c, m, kReplay, 0);
}

// What the dummy holds this frame. PS2: 0x2c0484-0x2c0644.
std::uint32_t dummy_keys(Memory& m, int p) {
    auto& t = session.training;
    const auto r = record(m, p);
    const bool tap = t.frames & 1;
    std::uint32_t keys = 0;
    if (t.air && can_recover(m, p) && (m.read32(r) & 0x20)) {
        keys |= tap ? std::uint32_t{kFifth} : 0u;
        if (t.air == 2)
            keys |= towards(m, p);
        if (t.air == 3)
            keys |= towards(m, p) ^ (kLeft | kRight);
    }
    if (pose(m, p) == kLying1 || pose(m, p) == kLying2) {
        if (t.standing == 1 && can_recover(m, p))
            m.write8(r + 170, 2);
        if (t.standing == 2)
            keys |= kDown;
    }
    // Aura guard: the button during a block, with a direction held.
    if (t.reaction == 2 && t.guard && half(m, r + 198) > 0)
        keys |= (towards(m, p) ^ (kLeft | kRight)) | (tap ? std::uint32_t{kFifth} : 0u);
    if (t.action == 1)
        keys |= kDown;
    if (t.action == 2 && !(m.read32(r) & kBusy))
        keys |= kUp;
    if (t.action == 3 && ++t.clock >= 300) {
        t.clock = 0;
        keys |= kSecond;
    }
    return keys;
}

// FIRST blocks one hit and lets the next through unless six quiet frames pass. LIMITED blocks only
// in the six frames after being hit, so it catches strings that are not real combos.
// PS2: 0x1f46b8 every frame, 0x134d44 on a block, 0x1f3a50 on a hit.
void run_guard_type(Memory& m) {
    auto& t = session.training;
    const int p = session.other();
    if (t.guard_wait <= 0)
        return;
    if (t.guard == 1 && half(m, record(m, p) + 198) <= 0)
        t.guard_open = --t.guard_wait > 0;
    if (t.guard == 2 && pose(m, p) == 0)
        t.guard_open = --t.guard_wait <= 0;
}

bool dummy_guards() {
    const auto& t = session.training;
    return console_edition && session.mode == Mode::kTraining && t.opponent == kDummy && t.guard &&
           !t.recording && !t.playing && (t.guard == 3 || !t.guard_open);
}

// REC MEMORY and PLAY MEMORY of KEY CONFIG start and stop it. So does Select: it plays the
// recording or stops, with Down it records. The player's pad drives the dummy while recording (see
// recorder_pad).
void run_recorder(const Ctx& c, Memory& m) {
    auto& t = session.training;
    const bool coin = dream::boot::coin_switches.load() >> session.human & 1;
    const auto held = dream::boot::extra_buttons.load() >> (3 * session.human + 1) & 3;
    const auto fresh = held & ~std::exchange(t.extra, held);
    const bool press = fresh || (coin && !t.coin);
    t.coin = coin;
    if (!recorder_listens()) {
        if (t.recording || t.playing)
            stop_recorder(c, m);
        return;
    }
    t.recording = t.recording && m.read16(kRecordOn);
    t.playing = t.playing && m.read16(kReplayOn);
    if (press) {
        const bool busy = t.recording || t.playing;
        const bool have = m.read16(kRecorded) != 0;
        if (busy)
            stop_recorder(c, m);
        else if (fresh ? (fresh & 1) != 0
                       : m.read32(controller(session.human) + 24) & kDown || !have)
            t.recording = 1, call(c, m, kRecord, 1);
        else if (have)
            t.playing = 1, call(c, m, kReplay, 1);
        m.write32(controller(1) + 8, session.human == 1 ? kFromPad : kScripted);
        play(c, m, kConfirm);
        if (test_trace)
            std::fprintf(stderr, "recorder rec=%d play=%d frames=%d\n", t.recording, t.playing,
                         m.read16(kRecorded));
    }
    if (!t.recording && !t.playing) {
        const auto record = button_name(session.human, 10), replay = button_name(session.human, 11);
        std::string line = record.empty() ? "" : "RECORD: " + record;
        if (m.read16(kRecorded) && !replay.empty())
            line += (line.empty() ? "PLAY: " : "   PLAY: ") + replay;
        text(c, m, line.c_str(), 24, 400, 31, kGrey);
        return;
    }
    char line[40];
    const auto wait = static_cast<std::int32_t>(m.read32(kWarning));
    if (wait > 0)
        std::snprintf(line, sizeof line, "%s IN %d", t.recording ? "RECORDING" : "PLAYING",
                      (wait + 59) / 60);
    else
        std::snprintf(line, sizeof line, "%s %4.1f", t.recording ? "REC" : "PLAY",
                      (t.recording ? m.read16(kRecorded) : m.read16(kReplayed)) / 60.0);
    text(c, m, line, 24, 400, 31);
}

void set_opponent(const Ctx& c, Memory& m) {
    const auto& t = session.training;
    const int p = session.other();
    const auto cpu = side(m, p) + 1;
    if (t.opponent == kCpu) {
        if (!m.read8(cpu)) {
            m.write8(cpu, 1);
            call(c, m, kStartComputer, static_cast<std::uint32_t>(p));
        }
        const auto ai = call(c, m, kComputer, static_cast<std::uint32_t>(p));
        if (is_ram(ai))
            m.write16(ai + 16,
                      static_cast<std::uint16_t>(t.level >= 7 ? 200 : 35 + 65 * t.level / 6));
        m.write32(controller(p) + 8, kFromComputer);
        return;
    }
    m.write8(cpu, 0);
    m.write32(controller(p) + 8, t.opponent == kDummy ? kScripted : kFromPad);
    if (t.opponent != kDummy)
        return;
    if (t.recording || t.playing) {
        m.write32(controller(p) + 8, kRecorder);
        return;
    }
    m.write32(controller(p) + 12, dummy_keys(m, p));
}

void remember_spots(Memory& m) {
    auto& t = session.training;
    if (t.have_spots)
        return;
    for (std::uint32_t p = 0; p < 2; ++p)
        for (std::uint32_t axis = 0; axis < 2; ++axis)
            t.spots[p * 2 + axis] = m.read32(fighter(m, static_cast<int>(p)) + 44 + 4 * axis);
    t.have_spots = t.spots[0] != t.spots[2];
}

void hold_spots(Memory& m) {
    auto& t = session.training;
    if (t.have_spots)
        for (std::uint32_t p = 0; p < 2; ++p)
            for (std::uint32_t axis = 0; axis < 2; ++axis)
                m.write32(fighter(m, static_cast<int>(p)) + 44 + 4 * axis, t.spots[p * 2 + axis]);
}

void show_damage(const Ctx& c, Memory& m) {
    auto& t = session.training;
    const int p = session.other();
    const int life = half(m, record(m, p) + 152);
    const bool hit = life < t.last_life;
    if (hit) {
        if (test_trace)
            std::fprintf(stderr, "training hit %d guard=%d\n", t.last_life - life, t.guard);
        if (!t.in_combo)
            t.damage = 0;
        t.in_combo = 1;
        t.damage += t.last_life - life;
        t.best = std::max(t.best, t.damage);
        if (t.guard == 2)
            t.guard_wait = 6;
    } else if (!(m.read32(record(m, p)) & kBusy)) {
        t.in_combo = 0;
    }
    t.last_life = life;
    if (t.display != kShowDamage && t.display != kShowBoth && t.display != kShowAll)
        return;
    char line[32];
    std::snprintf(line, sizeof line, "DAMAGE %3d", t.damage);
    text(c, m, line, 24, 128, 31);
    std::snprintf(line, sizeof line, "BEST   %3d", t.best);
    text(c, m, line, 24, 152, 31);
}

void show_input(const Ctx& c, Memory& m) {
    auto& t = session.training;
    const auto keys = m.read32(controller(session.human) + 24) & (0xfu | kAttacks);
    if (keys != t.inputs[0]) {
        std::copy_backward(t.inputs.begin(), t.inputs.end() - 1, t.inputs.end());
        t.inputs[0] = keys;
    }
    if (t.display != kShowInput && t.display != kShowBoth && t.display != kShowAll)
        return;
    float y = 184;
    for (const auto k : t.inputs) {
        std::string line;
        if (k & kUp)
            line += 'U';
        if (k & kDown)
            line += 'D';
        if (k & kLeft)
            line += 'L';
        if (k & kRight)
            line += 'R';
        for (std::uint32_t i = 0; i < 5; ++i)
            if (k & (kAttack << i))
                line += static_cast<char>('1' + i);
        if (!line.empty())
            text(c, m, line.c_str(), 24, y, 31);
        y += 20;
    }
}

// Reports every change of the dummy's state, for scripted tests.
void trace_dummy(Memory& m) {
    static int last = -1;
    const int p = session.other();
    const auto r = record(m, p);
    if (pose(m, p) != last)
        std::fprintf(stderr, "dummy %d pose %d flags %x life %d stun %d aura %.0f x %.0f\n",
                     session.training.frames, pose(m, p), m.read32(r), half(m, r + 152),
                     half(m, r + 198), read_float(m, r + 176), read_float(m, fighter(m, p) + 44));
    last = pose(m, p);
}

}  // namespace

// As the arcade developers' own debug page does it (0x8c111348), without its blue lines and
// distance: red hits, yellow can be hit, white keeps the fighters apart.
void show_hitboxes(const Ctx& c, Memory& m) {
    constexpr std::uint32_t kFirst = 0x8c0e8bd4, kObject = 0x8c0e8b24, kHidden = 0x8c0e8a5c,
                            kDrawBoxes = 0x8c1104b6, kNext = 12, kBoxes = 204,
                            kBodyBox = 0x8c0ff370, kDrawBox = 0x8c1102b6;
    const auto shown = session.training.display;
    if (shown != kShowBoxes && shown != kShowAll)
        return;
    int drawn = 0, left = 128;  // objects at most
    for (auto at = call(c, m, kFirst); is_ram(at) && left--; at = m.read32(at + kNext)) {
        const auto object = call(c, m, kObject, m.read32(at));
        if (!is_ram(object) || call(c, m, kHidden, object))
            continue;
        if (const auto boxes = m.read32(object + kBoxes); is_ram(boxes))
            call(c, m, kDrawBoxes, boxes), ++drawn;
    }
    if (test_trace && session.training.frames % 60 == 0)
        std::fprintf(stderr, "hitboxes of %d\n", drawn);
    for (std::uint32_t p = 0; p < 2; ++p) {
        Call k(c, m);
        k.c.r[4] = call(c, m, kBodyBox, p);
        k.c.fr[4] = -1.0f;
        if (is_ram(k.c.r[4]))
            k.run(kDrawBox);
    }
}

void begin_training() {
    auto& t = session.training;
    t.started = t.have_spots = t.recording = t.playing = t.best = t.damage = 0;
}

void reset_training(const Ctx& c, Memory& m) {
    auto& t = session.training;
    t.holding = 45;  // long enough for the camera to come back
    hold_spots(m);
    if (test_trace)
        std::fprintf(stderr, "training reset to x %08x %08x\n", t.spots[0], t.spots[2]);
    for (int p = 0; p < 2; ++p) {
        m.write16(record(m, p) + 152, kFullLife);
        m.write16(record(m, p) + 158, kFullLife);
    }
    fill_gauges(c, m, false);
}

void training_frame(const Ctx& c, Memory& m) {
    auto& t = session.training;
    remember_spots(m);
    ++t.frames;
    if (test_trace)
        trace_dummy(m);
    if (!t.started) {
        t.started = 1;
        t.last_life = kFullLife;
        fill_gauges(c, m, false);
    }
    if (t.holding > 0) {
        --t.holding;
        hold_spots(m);
    }
    fill_gauges(c, m, true);
    for (int p = 0; p < 2; ++p) {
        const auto r = record(m, p);
        if (t.star && m.read8(r + 240))
            m.write8(r + 240, 0);
        if (t.recovery && !t.in_combo && !(m.read32(r) & kBusy) && m.read16(r + 152) != kFullLife) {
            m.write16(r + 152, kFullLife);
            m.write16(r + 158, kFullLife);
            if (p == session.other())
                t.last_life = kFullLife;
        }
    }
    show_damage(c, m);
    show_input(c, m);
    run_guard_type(m);
    run_recorder(c, m);
    set_opponent(c, m);
}

// PS2 0x2c0d50: settings take effect when the menu closes.
void apply_training(const Ctx& c, Memory& m) {
    auto& t = session.training;
    fill_gauges(c, m, false);
    t.guard_wait = 0;
    t.guard_open = t.guard == 2;
}

void release_pads(const Ctx& c, Memory& m) {
    if (session.training.recording || session.training.playing)
        stop_recorder(c, m);
    for (int p = 0; p < 2; ++p) m.write32(controller(p) + 8, kFromPad);
}

bool recorder_listens() {
    return session.mode == Mode::kTraining && session.training.memory &&
           session.training.opponent == kDummy;
}

bool native::endless_time(Ctx& c, Memory&) {
    if (!console_edition || (session.mode != Mode::kTraining && session.mode != Mode::kHistory))
        return false;
    c.r[0] = 1;
    return true;
}

// Asked when an attack touches a fighter: r4 the attacker's object, r5 a record naming the target.
bool native::can_guard(Ctx& c, Memory& m) {
    auto& t = session.training;
    if (!dummy_guards())
        return false;
    const int p = session.other();
    const auto target = call(c, m, 0x8c0e8b24, m.read16(c.r[5] + 10));
    if (target != fighter(m, p) || !(m.read32(record(m, p)) & 0xc0))
        return false;
    if (call(c, m, 0x8c051a16, target) & 0xff || call(c, m, 0x8c05d9d4, target))
        return false;
    c.r[0] = (m.read32(c.r[4] + 1044) & 7) != 0;
    if (c.r[0] && t.guard == 1)
        t.guard_wait = 6;
    return true;
}

// While recording, each controller reads the other port.
bool native::recorder_pad(Ctx& c, Memory&) {
    if (console_edition && session.training.recording && c.pr == 0x8c0121ee)
        c.r[4] ^= 1;
    return false;
}

// AGILITY: the block routine 0x8c024984 asks these three questions before it lets a fighter
// sidestep out of a block. PS2: 0x1343d0.
namespace {
bool agile(Memory& m, std::uint32_t id) {
    return dummy_guards() && session.training.reaction == 1 &&
           is_ram(fighter(m, session.other())) &&
           half(m, fighter(m, session.other()) + 14) == static_cast<std::int16_t>(id);
}
}  // namespace
bool native::agility_window(Ctx& c, Memory& m) {
    if (c.pr != 0x8c0249fc || !agile(m, c.r[4]))
        return false;
    c.r[0] = 1;
    return true;
}
bool native::agility_used(Ctx& c, Memory& m) {
    if (c.pr != 0x8c024a0c || !agile(m, c.r[4]))
        return false;
    c.r[0] = 0;
    return true;
}
bool native::agility_input(Ctx& c, Memory& m) {
    if (c.pr != 0x8c024a20 || !agile(m, m.read16(c.r[4] + 14)))
        return false;
    c.r[0] = 1;
    return true;
}

}  // namespace hnk
