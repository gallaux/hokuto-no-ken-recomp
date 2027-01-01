#include "game/menu/dev_menu.h"

#include <array>
#include <cstdio>

#include "game/menu/session.h"
#include "game/menu/testing.h"
#include "game/native/native.h"
#include "game/online/match.h"

namespace hnk {

using namespace engine;

namespace {

constexpr int kStartScene = 0, kNetInit = 2, kCardSave = 5;  // 2 to 5 have a name and nothing else
constexpr std::uint32_t kPrint = 0x8c160d20;  // r4 column << 16 | row, then as printf, on the stack

// The debug menu of a fight: a routine and its pages' names. Left out: those that crash, and
// one that only goes back to the menu.
struct Part {
    std::uint32_t routine, names;
    int first, last;
};
constexpr std::array kParts{Part{0x8c1131be, 0x8c1546f4, 0, 8}, Part{0x8c1138e4, 0x8c154774, 1, 21},
                            Part{0x8c114088, 0x8c1547f4, 1, 12}};
struct Page {
    int part, item;
};
constexpr auto kPages = [] {
    constexpr std::array kBroken{Page{0, 6}, Page{0, 8}, Page{1, 1}, Page{1, 6}};
    std::array<Page, 9 + 21 + 12 - kBroken.size()> pages{};
    std::size_t n = 0;
    for (int part = 0; part < static_cast<int>(kParts.size()); ++part)
        for (int item = kParts[static_cast<std::size_t>(part)].first;
             item <= kParts[static_cast<std::size_t>(part)].last; ++item) {
            bool broken = false;
            for (const auto& b : kBroken) broken = broken || (b.part == part && b.item == item);
            if (!broken)
                pages[n++] = {part, item};
        }
    return pages;
}();

void print(const Ctx& c, Memory& m, std::uint32_t column, std::uint32_t row, std::uint32_t text) {
    Call k(c, m);
    k.c.r[4] = column << 16 | row;
    m.write32(k.c.r[15], text);
    k.run(kPrint);
}
void print(const Ctx& c, Memory& m, std::uint32_t column, std::uint32_t row, const char* text) {
    Call k(c, m);
    const auto at = k.scratch();
    write_text(m, at, text);
    k.c.r[4] = column << 16 | row;
    m.write32(k.c.r[15], at);
    k.run(kPrint);
}

}  // namespace

void open_dev_menu() {
    session.dev_menu = 1;
    session.dev_page = session.dev_held = session.dev_clock = 0;
}

int dev_next_scene(int now, int next) {
    if (next >= kNetInit && next <= kCardSave)
        return kStartScene;
    return now == kStartScene || now == kTitle ? next : kStartScene;
}

// 0x8c01ebc4, a frame of the menu. It has no way out of its own.
bool native::dev_menu_frame(Ctx& c, Memory& m) {
    if (!session.dev_menu)
        return false;
    print(c, m, 1, 21, "Start is Back to the Title");
    if (!((pressed(m, 0) | pressed(m, 1)) & kStart))
        return false;
    set_scene(c, m, kTitle);
    c.r[0] = 1;  // this scene is over
    return true;
}

void dev_fight(const Ctx& c, Memory& m) {
    if ((pressed(m, 0) | pressed(m, 1)) & kStart) {
        constexpr std::uint32_t kEndFight = 0x8c015fde, kFade = 0x8c01339e;
        call(c, m, kFade, 2, 5);
        call(c, m, kEndFight, kStartScene);
        return;
    }
    const auto both = extra_buttons() | extra_buttons() >> 3;
    const int next = (both >> 2 & 1) || coin_switches() ? 2 : 0;
    const int held = static_cast<int>(both >> 1 & 1) | next, fresh = held & ~session.dev_held;
    session.dev_held = held;
    const int count = static_cast<int>(kPages.size()) + 1;
    if (fresh)
        session.dev_page = (session.dev_page + (fresh & 1 ? count - 1 : 1)) % count;
    if (!session.dev_page) {
        if (session.dev_clock < 600) {
            ++session.dev_clock;
            print(c, m, 1, 23, "Start is Back to the Menu");
            print(c, m, 1, 24, "Select is Next Debug Page");
        }
        return;
    }
    const auto& page = kPages[static_cast<std::size_t>(session.dev_page - 1)];
    const auto& part = kParts[static_cast<std::size_t>(page.part)];
    if (test_trace && fresh)
        std::fprintf(stderr, "debug page %d:%d\n", page.part, page.item);
    const auto item = static_cast<std::uint32_t>(page.item);
    print(c, m, 1, 26, m.read32(part.names + 4 * item));
    call(c, m, part.routine, 1, item);
}

}  // namespace hnk
