#include "netplay/room_code.h"

#include <cstdint>
#include <cstdio>

namespace dream::netplay {
namespace {

// Letters only: nobody has to tell a 0 from an O. These are the ones a game can spell in the large
// lettering of its menus.
constexpr std::string_view kLetters = "ABCDEFGHIKLMNOPRSTUVWXY";
constexpr int kGroup = 4;
constexpr std::uint32_t kMix = 0xd1e7a26cu;  // so that neighbours do not look alike

// Eight letters can say a little more than the address: 18 things. Three of them are right, one for
// each port, as far from each other as can be. The others are typing mistakes.
constexpr std::uint64_t kChecks = [] {
    std::uint64_t all = 1;
    for (int i = 0; i < kCodeLetters; ++i) all *= kLetters.size();
    return all >> 32;
}();
constexpr std::uint64_t kApart = kChecks / kNearbyPorts;
static_assert(kChecks == 18);
std::uint64_t check_of(std::uint64_t value) {
    return (value * 0x9e3779b97f4a7c15u >> 32) % kChecks;
}

bool parse_address(std::string_view text, Endpoint& out) {
    unsigned a = 0, b = 0, c = 0, d = 0, port = default_port();
    char rest = 0;
    const std::string s(text);
    const int n = std::sscanf(s.c_str(), "%3u.%3u.%3u.%3u:%5u%c", &a, &b, &c, &d, &port, &rest);
    if ((n != 5 && (n != 4 || s.find(':') != s.npos)) || (a | b | c | d) > 255 || port < 1024 ||
        port > 65535 || a == 0 || a >= 224)
        return false;
    if (n == 4 && s.find_first_not_of("0123456789.") != s.npos)
        return false;
    out.ip = std::to_string(a) + '.' + std::to_string(b) + '.' + std::to_string(c) + '.' +
             std::to_string(d);
    out.port = port;
    return true;
}

int digit_of(char ch) {
    if (ch >= 'a' && ch <= 'z')
        ch = static_cast<char>(ch - 32);
    const auto at = kLetters.find(ch);
    return at == kLetters.npos ? -1 : static_cast<int>(at);
}

}  // namespace

PlayerName clean_name(std::string_view text) {
    PlayerName out{};
    std::size_t n = 0;
    for (char ch : text) {
        if (!ch || n == 10)
            break;
        if (ch >= 'a' && ch <= 'z')
            ch = static_cast<char>(ch - 32);
        const bool space = ch == ' ';
        if (space ? n && out[n - 1] != ' '
                  : (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-')
            out[n++] = ch;
    }
    if (n && out[n - 1] == ' ')
        out[n - 1] = 0;
    return out;
}

std::string code_of(const Endpoint& where) {
    unsigned a = 0, b = 0, c = 0, d = 0;
    if (std::sscanf(where.ip.c_str(), "%3u.%3u.%3u.%3u", &a, &b, &c, &d) != 4)
        return {};
    const unsigned nearby = where.port - default_port();
    if (nearby >= kNearbyPorts)
        return {};
    std::uint64_t value = (a << 24 | b << 16 | c << 8 | d) ^ kMix;
    value = value * kChecks + (check_of(value) + nearby * kApart) % kChecks;
    std::string code;
    for (int i = 0; i < kCodeLetters; ++i) {
        if (i && i % kGroup == 0)
            code += '-';
        code += kLetters[value % kLetters.size()];
        value /= kLetters.size();
    }
    return code;
}

std::optional<Endpoint> read_code(std::string_view text) {
    Endpoint out;
    if (text.find('.') != text.npos)
        return parse_address(text, out) ? std::optional(out) : std::nullopt;
    std::uint64_t value = 0, place = 1;
    int length = 0;
    for (const char ch : text) {
        if (ch == '-' || ch == ' ')
            continue;
        const int digit = digit_of(ch);
        if (digit < 0 || ++length > kCodeLetters)
            return {};
        value += place * static_cast<std::uint64_t>(digit);
        place *= kLetters.size();
    }
    if (length != kCodeLetters)
        return {};
    const auto check = value % kChecks;
    value /= kChecks;
    if (value >> 32)
        return {};
    const auto nearby = (check + kChecks - check_of(value)) % kChecks;
    if (nearby % kApart)
        return {};
    out.port = default_port() + static_cast<unsigned>(nearby / kApart);
    value ^= kMix;
    const auto part = [&](int shift) { return std::to_string(value >> shift & 255); };
    const auto plain =
        part(24) + '.' + part(16) + '.' + part(8) + '.' + part(0) + ':' + std::to_string(out.port);
    return parse_address(plain, out) ? std::optional(out) : std::nullopt;
}

}  // namespace dream::netplay
