#pragma once
#include <functional>

#include "netplay/machine.h"

#ifdef DREAM_WITH_RENDERER
#include "boot/lobby.h"
#endif

namespace dream::netplay {
// Fill in the build identity for adapters that use the default game and rule revisions.
Adapter bind_adapter(const boot::GameProfile& game, Adapter adapter = {});

#ifdef DREAM_WITH_RENDERER
boot::LobbyExit open_lobby(boot::Live& live, const std::string& config, boot::StartMatch& match,
                           const std::function<UploadProbe(System&)>& probe, Adapter adapter);
// For run_game: carries out what the game's own online screens ask for.
boot::OpenLobby online_play(Adapter adapter);
#endif
int headless(int argc, char** argv, const boot::GameProfile&,
             const std::function<UploadProbe(System&)>& probe = {}, Adapter adapter = {});
}  // namespace dream::netplay
