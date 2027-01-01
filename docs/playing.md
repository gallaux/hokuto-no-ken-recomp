# Playing

## Buttons

| | Controller | Keyboard 1 | Keyboard 2 |
|---|---|---|---|
| Move | stick or D-pad | W A S D | arrows |
| Punch (P), heavy punch (HP) | left, top button | J, K | keypad 1, 2 |
| Kick (K), heavy kick (HK) | bottom, right button | U, I | keypad 4, 5 |
| Boost (S) | right shoulder | L | keypad 3 |
| Taunt (PROVOKE) | right trigger | O | keypad 6 |
| Record, play back in Training | left shoulder, left trigger | N, M | keypad 7, 8 |
| Pause | Start | 1 | 2 |

These are the PS2's buttons. Change them in **OPTION > KEY CONFIG**, also from the pause menu: go to a line and press the button or key it should have. Left and right go over to the other player's half. The Tab menu has them under CONTROLS too.

The mouse works in every menu: point at a line, click, and go back with the right button. In the History album and the command lists the wheel scrolls; in the album a click brings a line to the middle, and a click there opens it. During an online match only the Tab menu takes the mouse.

In menus a controller's bottom button confirms and the right one goes back. The game tells you which buttons it means, with the signs of the
controller you hold.

**Tab** opens a menu over the game, which waits meanwhile. It has the options of the Option screen, in the same places and with the same values, and more: save states, the keys of the program, the menu's own language, and EXTRA. **Esc** asks whether to quit. **F11** is full screen.

### Controllers

- The first controller goes to player 1, the next one to player 2. Who has none plays on the keyboard. TYPE on KEY CONFIG says what you play with, AUTO finds out.
- **A controller the game does not know**: press a button on it at the title, and the game asks for its buttons one after the other. Do it again with
  KEY CONFIG > SET UP. What it learns is kept in `controllers.txt`, next to the engine's settings.

## Ken-Oh

Raoh as the ruler he becomes, with moves and strength of his own. In the arcade only the computer plays him, as the last opponent.

1. Choose ARCADE, VS CPU, VS 2P, Training or Survival.
2. At the character select, go to **Raoh**. `START: KENOH` shows up at your side.
3. Press **Start**. It now says `KENOH`, in red. Start again turns him back into Raoh.
4. Confirm as usual.

His moves are on the pause menu's COMMAND LIST. On the PS2 it works the same way, once every picture of History has been
earned. Here he is there from the start, also in the Arcade edition. The original arcade machine never let anyone pick him.

## Modes

| | |
|---|---|
| ARCADE | the arcade game, against the computer |
| VS CPU | one fight; you pick both fighters, yours first |
| VS 2P | two players on one computer |
| VS ONLINE | two players on two computers: [its own guide](online.md) |
| TRAINING | no time, no end |
| SURVIVAL | one life bar, as many opponents as you can |
| HISTORY | the story, in 80 pictures. Playing earns them |

At the character select of a VS mode, Select turns the choice of the stage on and off; while it is on, left and right change it. Start goes back to the
menu. On Raoh, Start picks Ken-Oh instead.

### Training

On the pause menu:

- **Hitboxes:** TRAINING MENU, DISPLAY on HITBOXES, or ALL for inputs and damage as well. Red hits, yellow can be hit, white keeps the two apart. They stay
  in view while the game is paused and the menu hidden.
- **A dummy you teach:** ENEMY SETTING, MODE on DUMMY and MEMORY on ON. *Record* takes down what you play for the dummy, *play back* makes it do that.

## Settings

| OPTION | |
|---|---|
| GAME OPTION | difficulty, rounds, time, violence, the arcade's or the PS2's balance, game speed |
| DISPLAY SETTINGS | language, filter, window or full screen, widescreen, stretch, arcade or PS2 artwork, clearer menu text |
| SOUND SETTINGS | volumes, arcade or PS2 music, and the mix of two songs. Also plays every song, voice, announcer line and sound effect |
| KEY CONFIG | buttons and keys |
| GAME, in the Tab menu | also Console or Arcade |
| EXTRA, in the Tab menu | the [developers' menu](hidden-content.md), and CHEATS: all History pictures, endless life, aura or boost, Fatal KO at any time, one hit wins. Each for 1P, 2P or both. They are off again at the next start, never count online, and fights with them leave no score |

The filters are RetroArch's: eight kinds of picture tube, four of scanlines, and xBRZ and ScaleFX for smooth edges.

## Two editions

*Console* has the PS2's menus and modes. *Arcade* is the original machine, coins included. Switch in the Tab menu, under GAME: it changes at the next start, or with Restart Game. A save
state only loads in the edition it was made in. Without the PS2 disc there is only Arcade.

## Your files

Settings and records save by themselves:

| | |
|---|---|
| RecompLauncher | keeps them, and backs them up |
| A download by itself | `recompdata/local/`, next to the program. AppImage: `~/.local/share/HokutoRecomp`. Mac: `~/Library/Application Support/HokutoRecomp` |
| Built yourself | `local/` |

To move to another computer, copy `config.toml`, `console_options.txt`, `history.txt`, `survival_ranking.txt`, `nvram` and `states` from there.
