#pragma once

#include <string>

namespace dream::netplay {

// Asks the router of this network, by UPnP, to let a UDP port in.
struct Opening {
    bool ok = false;
    std::string ip;     // of the network, as others see it; may be known even when not ok
    unsigned port = 0;  // on that side
    // For closing it again.
    std::string control, service;
};
Opening open_router(unsigned port);  // takes up to a few seconds
void close_router(const Opening& opening);
bool is_public(const std::string& ip);
std::string local_ip();  // of this computer in its network, or empty

}  // namespace dream::netplay
