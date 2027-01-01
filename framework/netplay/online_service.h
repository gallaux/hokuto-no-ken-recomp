#pragma once

#include <memory>
#include <string>

#include "boot/lobby.h"
#include "netplay/lobby_window.h"

namespace dream::netplay {

// Carries out what the game's online screens ask for (boot/online.h): hosting, with a code for the
// other player, or joining. On the window thread.
class OnlineService {
public:
    OnlineService(Adapter adapter, std::function<PlayMatch(const Boot&)> play);
    ~OnlineService();
    // As often as the window's loop turns. Start hands over the match to play.
    boot::LobbyExit poll(boot::Live& live, const std::string& config, boot::StartMatch& match);

private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};

}  // namespace dream::netplay
