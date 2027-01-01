#include "netplay/room_code.h"

#include <cstdint>
#include <cstdio>

namespace dream::netplay {
namespace {

// Without I, O, Q and U, which look like 1, 0, 0 and V in the letters of many games.
constexpr std::string_view kDigits = "0123456789ABCDEFGHJKLMNPRSTVWXYZ";
constexpr int kShort = 7, kLong = 10, kBits = 5, kAddressBits = 32, kPortBits = 16;
constexpr std::uint64_t kMix = 0x3b94d1e7a26cu;  // so that neighbours do not look alike

constexpr std::uint64_t mask(int bits) {
    return (std::uint64_t{1} << bits) - 1;
}
// The digits left over find most typing mistakes.
std::uint64_t check_of(std::uint64_t value, int bits) {
    return (value * 0x9e3779b97f4a7c15u >> 40) & mask(bits);
}

bool parse_address(std::string_view text, Endpoint& out) {
    unsigned a = 0, b = 0, c = 0, d = 0, port = kUsualPort;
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
    if (ch == 'O' || ch == 'Q')
        ch = '0';
    if (ch == 'I')
        ch = '1';
    if (ch == 'U')
        ch = 'V';
    const auto at = kDigits.find(ch);
    return at == kDigits.npos ? -1 : static_cast<int>(at);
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
    std::uint64_t value = std::uint64_t{a} << 24 | b << 16 | c << 8 | d;
    const bool usual = where.port == kUsualPort;
    const int length = usual ? kShort : kLong, bits = kAddressBits + (usual ? 0 : kPortBits);
    if (!usual)
        value = value << kPortBits | where.port;
    value ^= kMix & mask(bits);
    value |= check_of(value, length * kBits - bits) << bits;
    std::string code;
    for (int i = 0; i < length; ++i) {
        if (i == (length + 1) / 2)
            code += '-';
        code += kDigits[value >> ((length - 1 - i) * kBits) & 31];
    }
    return code;
}

std::optional<Endpoint> read_code(std::string_view text) {
    Endpoint out;
    if (text.find('.') != text.npos)
        return parse_address(text, out) ? std::optional(out) : std::nullopt;
    std::uint64_t value = 0;
    int length = 0;
    for (const char ch : text) {
        if (ch == '-' || ch == ' ')
            continue;
        const int digit = digit_of(ch);
        if (digit < 0 || ++length > kLong)
            return {};
        value = value << kBits | static_cast<std::uint64_t>(digit);
    }
    if (length != kShort && length != kLong)
        return {};
    const int bits = kAddressBits + (length == kLong ? kPortBits : 0);
    if (value >> bits != check_of(value & mask(bits), length * kBits - bits))
        return {};
    value = (value & mask(bits)) ^ (kMix & mask(bits));
    if (length == kLong) {
        out.port = static_cast<unsigned>(value & 0xffff);
        value >>= kPortBits;
    }
    const auto part = [&](int shift) { return std::to_string(value >> shift & 255); };
    const auto plain =
        part(24) + '.' + part(16) + '.' + part(8) + '.' + part(0) + ':' + std::to_string(out.port);
    return parse_address(plain, out) ? std::optional(out) : std::nullopt;
}

}  // namespace dream::netplay
