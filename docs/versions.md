# Arcade and PS2 compared

The two programs are siblings: one engine, the same scene numbers, and character frames and hitboxes that are the same byte for byte. The PS2
version (2007) adds modes and menus, stores its pictures better, and changes a few moves. Figures below were measured on the cartridge and
on the disc, SLPM-66660.

## What is used

| | Used | Why |
|---|---|---|
| Rules, controls, computer players | **Arcade** | It is the program that runs. The ladders and strength tables are the same on both |
| Balance | **Arcade**; the PS2's in GAME OPTION | [Below](#gameplay) |
| Fighters' pictures | **Arcade** | The same on both |
| Stage backgrounds, effects, portraits, colours | **PS2** | Same size, without the arcade's compression smear, and truer colours. 3,649 of 3,669 tiles have a PS2 version. Three of Rei's after-images are another pose there and stay the arcade's |
| Music | **PS2** | 48 kHz stereo, the arcade has it in mono. 19 shared tracks |
| Souther's theme (tracks 11 and 17) | **Arcade**; the PS2's in OPTION > SOUND SETTINGS | Other recordings on the PS2 |
| "Namida" | **PS2** | Only there: OPTION > SOUND SETTINGS |
| Main menu, OPTION, pause, command lists, Training, Survival, History | **PS2**, rebuilt | The arcade has none of them |
| Speed on Toki's stage | full | The arcade machine slowed down there, the PS2 does not |

## Gameplay

Compared: all 74 files of moves, every hitbox, every table of fight data, the 280 script commands, and 2,528 of the 2,598 fight routines.
With *Balance* on PS2:

| | |
|---|---|
| Rei | No infinite with his rising attack |
| Shin | He no longer stays untouchable after landing early from one move ("muteking") |
| Mr. Heart | Untouchable at the start of another move instead |
| Mamiya | One move can be followed up when it connects |
| Ken-Oh | 1.3 times the hits, whichever balance: part of making him playable |

Not found: Juda's "Stamp the UD", and Souther's rekkas and gauge, both from players' lists. The freeze after a banishing strike from behind is
on both and stays.

## Kept from both

- **Ken-Oh.** On the arcade only the computer plays him. On the PS2 you can after earning all of History, here from the start.
- **Jagi's "say my name".** The arcade refuses this super in English, the PS2 has it. Here it works in both languages. Its speech box is a joke
  between look-alike spellings of ジャギ, and stays in Japanese.

## Where this port differs from the PS2

| | PS2 | Here |
|---|---|---|
| QUIT | back to the SEGA logo | asks, then closes the program |
| DEV MENU in the Tab menu's EXTRA | | the arcade developers' own menu, which neither game can reach |
| PLAY VOICE in SOUND SETTINGS | the ten fighters | also the announcer and the sound effects |
| Fight area in widescreen | as wide as the 4:3 picture: fighters can be 640 apart, 744 when the view is zoomed out | as wide as the 16:9 picture: 853, or 992. In 4:3 as on the PS2. Five of the computer Jagi's rules for far away end at 640 and are extended |
| English words under the logo | left of its middle | under its middle. The Japanese ones are where the PS2 has them |
| START at the character select | nothing, or Ken-Oh on Raoh | also goes back to the menu, while nobody is on Raoh |
| Character select in widescreen | | the black bar, the red stripes and the rail go on to both edges. The two players' boxes, open at the side of the old picture, are closed there with their own slanted end. Raoh, and Shin and Juda when a player is alone, stand further out, to reach the edge |
| Rain at the heliport in widescreen | | falls over the whole width |
| Brick walls of the introductions in widescreen | | go on to both edges |
| OPTION and VS ONLINE in widescreen | | beside them the ruined city of the PS2's backdrops, in the brown of OPTION's own sky |
| History album, rankings and the result of SURVIVAL in widescreen | | black at both sides |
| Texts of the History album | start at the left of their block | in its middle. The long English ones are wrapped to fit |
| Sand behind the introductions in widescreen | | goes on at both sides, bent so that it does not look like a mirror |
| Continue screen in widescreen | | only its stars go on at the sides, not its planet, and its rubble reaches the corners |
| Skies of the title and of the game over, in widescreen | | go on with another part of themselves |
| Picture behind a winner in widescreen | | goes on at both sides, also beside the winner's panel |
| HERE COMES NEW RIVAL and the wipe before it, in widescreen | | reach both edges |
| The winner's name and the black bar above it, in widescreen | | the name comes from the edge of the wide picture, the bar reaches it from the start |
| PLAYER 1, PLAYER 2 and the sentences of the introductions in widescreen | | wait outside the wide picture before they slide in |
| "Decide the destiny" in widescreen | | its curtains close from the edges of the wide picture |
| Supers in widescreen | | the lightning behind them goes on to both edges, and the large portraits of Toki, Rei and Souther, cut off where the 4:3 picture ends, stand at the edge |
| DISPLAY in Training | OFF, INPUT, DAMAGE, BOTH | also HITBOXES and ALL |
| VS ONLINE | | a ninth line in the main menu, which ends lower |
| Copyright line behind the main menu | there | away while the menu is open, on the title as ever |
| Switching between Console and Arcade | | at the next start. A save state only loads in its own edition |
| Over the life bars in VS ONLINE | | the players' names in place of CHALLENGER, and before the wins: `JOE 1WIN` |
| Pause in VS ONLINE | | without KEY CONFIG: change buttons before the match |
| SAVE/LOAD, memory card check | yes | saves by itself |
| DISPLAY SETTINGS | anti-alias, position: for televisions of the time | language, filter, screen mode, widescreen, stretch, artwork, clear text |
| KEY CONFIG | PS2 buttons, and ANALOG for the stick | the buttons or keys of what you play with, TYPE, START, SELECT and SET UP. Either player can change both halves. The stick always works. The lines stand closer, 1P and 2P two pixels higher |
| GAME OPTION | | two lines more: balance, game speed |
| SOUND SETTINGS | song and fighter names small, in the language of the game | two lines more: music, and the mix of two songs. The names in the lettering of the other values, in English |
| Mouse | | points, clicks and goes back in every menu. Its wheel scrolls the album and the command lists |
| Confirm and cancel in menus | ○ and × | bottom and right button |
| Cancel in OPTION | goes to EXIT | the same, and leaves when pressed again |
| VS 2P with one controller | grey | always open |
| Pause in VS | | a line back to the character select |
| Volumes | | the PS2's starting values stand for the arcade's own mix |

The pages of OPTION were rebuilt from what the PS2's own code draws, and compared with it: no pixel differs, apart from our own lines and the flame.

## Not settled

- How the PS2's training recorder answers to its two buttons. Here each starts and stops.
- Nobody has listened to all of it, or played both endings in widescreen.
