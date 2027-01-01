#pragma once

#include <array>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>

namespace dream::netplay {

constexpr unsigned kUsualPort = 7997;
// Test runs can move away from each other.
inline unsigned default_port() {
    const char* given = std::getenv("DREAM_MATCH_PORT");
    return given ? static_cast<unsigned>(std::atoi(given)) : kUsualPort;
}

struct Endpoint {
    std::string ip;  // dotted IPv4
    unsigned port = kUsualPort;
};

// Automatic runs show no window. They also keep to this computer: a port open to the network makes
// Windows ask about its firewall.
inline bool tests_hidden() {
    return std::getenv("DREAM_LAN_HIDDEN") || std::getenv("DREAM_HIDDEN");
}

// Letters every game can draw, ten at most: a name from the network may hold anything.
using PlayerName = std::array<char, 12>;
PlayerName clean_name(std::string_view text);

// A short code in place of the host's address: "ABCD-EFGH" for the usual port, "ABCD-EFGH-IKLM" for
// another. The address is all it holds, so no server is needed to find the game, and whoever has
// the code has the address.
std::string code_of(const Endpoint& where);
// Reads a code, or a plain "1.2.3.4" or "1.2.3.4:5678". Nothing when it is neither or mistyped.
std::optional<Endpoint> read_code(std::string_view text);

}  // namespace dream::netplay
