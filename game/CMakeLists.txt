include("${DREAM_ROOT}/cmake/AwGame.cmake")
aw_add_game(
  PARTS 16
  NETPLAY_ENTRY main.cpp
  HLE_DEFS native/overrides.def
  HLE_NAMESPACE hnk::native
  SOURCES
    ps2/mapped_file.cpp ps2/art.cpp ps2/music.cpp
    menu/home.cpp menu/options.cpp menu/pause.cpp menu/pictures.cpp menu/ranking.cpp
    menu/versus.cpp menu/tab_theme.cpp menu/cheats.cpp menu/pointer.cpp menu/wide.cpp menu/training.cpp menu/survival.cpp
    menu/history.cpp menu/history_battle.cpp menu/unlocks.cpp menu/balance.cpp
    menu/testing.cpp menu/key_config.cpp menu/pad_setup.cpp menu/dev_menu.cpp
    online/match.cpp online/screen.cpp
)

# One operation, first reached about 10,500 frames into the attract loop, nests deep enough
# to need roughly 4.5 MB of host stack. The Windows default is 1 MB.
if(MSVC AND TARGET hnk_boot)
  target_link_options(hnk_boot PRIVATE /STACK:67108864)
endif()
