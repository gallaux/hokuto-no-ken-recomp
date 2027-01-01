#pragma once

#include <array>
#include <cstdint>

#ifdef DREAM_NETPLAY
#include "netplay/adapter.h"
#endif

// A VS 2P match between two computers. Both run the whole game with both players' controls
// (framework/netplay), so nothing in it may depend on one computer alone: what a player holds comes
// from the session, and the settings are the host's.
namespace hnk {

// Switches the game reads besides the arcade's own. Offline they are the host program's.
unsigned coin_switches();  // bit per player
unsigned extra_buttons();  // taunt, record, replay; player 2 from bit 3
unsigned pad_buttons();    // the eight buttons of a gamepad, player 2 from bit 8
int pad_kind(int player);  // of dream::boot::PadKind

void online_frame();    // once a screen refresh
bool online_over();     // somebody chose to leave, and both computers know
bool online_leaving();  // somebody just did

#ifdef DREAM_NETPLAY
dream::netplay::Adapter online_adapter();
#endif

}  // namespace hnk
