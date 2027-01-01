# VS ONLINE

Two players, two computers, no server and no account. It needs the Console edition, so the PS2 disc.

## Play

| One of you | The other |
|---|---|
| VS ONLINE > **HOST A GAME** | VS ONLINE > **TYPE A CODE** |
| Gives the code on the screen to the other, like `KRMT-BXAV` | Types it |
| Picks START once the other is there | Waits for the host |

A game on the same network is listed by itself, without a code.

- **The host is player 1**, the other one player 2. Each plays with their own player 1 buttons.
- **The host's settings count for both**: GAME OPTION, EXTRA, language and widescreen.
- **NAME**, up to ten letters, is what the other player sees. Until you pick one it is the first word of your login name on the computer, or `PLAYER` and a number.
- Change buttons before the match. There is no KEY CONFIG in its pause menu.

> The code *is* the host's internet address. Give it only to people you want to play with.

## It does not connect

| | |
|---|---|
| The other one cannot reach the host | The game asks the host's router to let them in (UPnP). If the router refuses, open UDP port 7997 in it, **or let the other player host** |
| Windows asks about the firewall | Allow it, for the host at least |
| It says that the games differ | Both need the same version of this program and the same PS2 files |
| It jumps | The line is slow or loses packets. A cable is better than wireless |

## What is tried and what is not

Two copies on one computer, over lines with delays and losses made on purpose: names, whole matches, one side switched off in the middle. A match between two
homes has not been tried yet, and neither has one between Windows and a Mac. [How it works inside](framework/netplay.md)
