# Debug, hidden and cut content

A record of unused and hidden content in *Hokuto no Ken* (Arc System Works / SEGA, 2005), for anyone interested in how the game was made. As far
as we could find, nobody had written it down before. Looked for on 2026-12-31 in:

- the Atomiswave cartridge. Its own menu says: `Ver:0.00a / Build:00386 / Date:Mon Nov 28 21:04:37 2005`;
- the PS2 disc, SLPM-66660 (2007). Where only its text was read and nothing tried, this page says so.

Addresses are those of the arcade program in memory, which starts at `0x8c010000`.

![The developers' menu, collision boxes, the text test, the sprite viewer, the violence warning and the character list](images/hidden-content.jpg)

## Screens

The game is a list of 21 screens, each with a start, a frame and an end routine (`0x8c13c2e4`, 12 bytes each), and a list of their names
(`0x8c12cb84`).

| | Name | |
|---|---|---|
| 0 | Start | **the developers' menu**, works. The finished game passes through it unseen as it starts |
| 1 | GameMain | the fight |
| 2, 3 | NetInit, NetUpdate | only names: no routines. Play over a network, by the sound of them |
| 4, 5 | CardLoad, CardSave | only names. A player's card, by the sound of them |
| 6 | SampleTask | **an effect viewer**, works |
| 7 to 18 | CharaSelect, (versus), ContinueGameOver, LogoDisp, WinnerDisp, Rannyu, Opening, Title, Ranking, Ending, StaffRoll, Warning | the game |
| 19 | Rating | **a violence warning**, works |
| 20 | EndingCompanyLogo | the makers' names after the staff roll |

The PS2's list goes on with LoadScene, SaveScene, AlbumMode and OptionMode "for PS2", Survival Result and OPTION RANKING.

**The developers' menu** shows free memory and has six lines: Select Menu, GameStart!, Chara Select (`kn ro tk jg sn ri yd sz ht my`), BG Select, Sub
Chara Load and Task Select, which jumps to any screen.

**The effect viewer** has modes 0 to 12, among them flying bricks and lightning. Mode 12 tests text:

> お前は、もう死んでいる！
> 薔薇／蜜柑／醤油／曹操孟徳／劉備玄徳／北斗百裂拳／
> おまえとおれには決定的な違いがある　それは欲望…執念だ！！

"You are already dead!" Then roses, mandarins, soy sauce, Cao Cao, Liu Bei, the Hundred Crack Fist, all with difficult characters. Then "There is one
decisive difference between you and me. It is desire... tenacity!!"

**The violence warning** reads "Parental Advisory Warning. This game is classified ANIMATED VIOLENCE STRONG", with SEGA's logo. It did not come up in a
full round of the demo, in English or in Japanese. Whether a machine set up for another country shows it is not known.

## Stages

Eleven names (`0x8c12cb10`): RIN Village, KING Room, Bath Room, Heli-Port, YUDA Castle, Rock&Walterfall, Renkitouza, Pyramid, then **dbg0 SL&KY**, **dbg1** and
**dbg2**. The last three are only names. The developers' menu stops at Pyramid, and a fight forced onto one of them stays black and reads outside
memory. SL and KY may stand for Sol and Ky of the same studio's *Guilty Gear*. That is a guess.

## The debug menu of a fight

42 pages, in three routines nothing in the finished game calls: `0x8c1131be`, `0x8c1138e4` and `0x8c114088` (r4 = 1, r5 = the page). Called once a frame
they work, all but three, which crash or misread memory this way.

| | Pages |
|---|---|
| System, 0:0 to 0:8 | Memory Info, Execute Speed, Render, EXE_L_NODE, Reset Stage, Nindows, *Data Load* (crashes), VRAM Bank Mem Info, Task Force Change |
| Other, 1:0 to 1:21 | Debug Menu Off, *Alpha Blend Setting Test* (misreads), Temp Test, struct OBJ Infomation, OBJ ChangeState(), Animation, *Pad Command* (misreads), Chara Pos Info, **Collision**, Near Atk Dist, alpha BLENDING, Screen Viblation TEST, **Sound Test**, BG Layer On Off, Effect Test, Slide Show, Cockpit, **OBJ Tex View**, Event Exec, SCREEN SCROLL TEST, BG effect, Round Timer Set |
| Player, 2:0 to 2:12 | Debug Menu Off, Pos Adjust, Gauge MAX, Training Mode, Pad Recording, HitKnockBack Ctrl, HitStop Ctrl, Frame Setting, PC ChangeState Record, PC Control Change, Param Setting, CPU Level Setting, PC DmgCallBack TEST |

The spelling is theirs. OBJ Tex View pages through all of a fighter's pictures, those below included. Not every page was tried with its buttons. The
PS2 program has the same names.

There is also a recorder of controls that the arcade never uses (`0x8c011a94`, `0x8c011ab8`). Training in this port runs on it.

## Fighters' pictures

36 of 5,154. The same pictures are missing from the PS2's animations.

| | |
|---|---|
| Raoh | 441, 442, 443: a flying kick. 60, 62, 65, 66, 422: jumps and landings |
| Ken | 46, 222, 388: a raised fist, two stances |
| Rei | 39, 40, 41: a small dark object in the air. 243: a lunge |
| Mamiya | 17, 183, 289, 294, 313: poses. 22 and 34 to 39: the end of a scene in which her clothes are torn, with nudity. The game stops before it |
| Others | Shin 47, 390. Souther 315, 461. Jagi 350, 537. Juda 276. Toki 33. Mr. Heart 444 |

**How this was found.** A picture is in use when a move script shows an animation frame that has it (command `0x32`), or when a table in the program
has it as the pose of somebody being hit. The second kind matters: every fighter also has a sitting pose, a pair of legs without a body and a body
bent backwards, which no animation has. They belong to the deadly moves. `python tools/hnk/hidden_content.py` repeats the search on your own cartridge.
Three are less sure, as their numbers also stand in data that could not be given to a fighter: Toki 33, Mamiya 17 and 37.

Some 30 animations are never shown either, but nearly all of their pictures are in other ones: earlier versions of moves that were kept.

## Language

Jagi's "say my name" super, his special one against Shin, and part of another move are refused when the arcade is set to English. This port puts them
back. See [the comparison](versions.md#kept-from-both).

## Not found, and not looked for

No cut fighter was found. Not searched: which voices and effects are never heard in play, pictures of menus and stages, and moves that have a script but that no command starts.

## Seeing it

**Tab > EXTRA > DEV MENU** opens the developers' menu, from the title or from a fight, which ends. Start goes back to the title. In a fight started from it, Select turns the pages of the debug
menu, and Start goes back. This port leaves out the three pages that crash, one that only goes back to the menu, and the four empty screens. DISPLAY in Training
shows the boxes of the Collision page. The sound test lives on in **SOUND SETTINGS**: after the fighters, PLAY VOICE has the announcer's 8 lines and the 105 shared sound effects. The arcade
counts 126, but 21 of them are silent.

The rest needs a setting for the program, from `port/`. `HNK_PLAIN_START=1` skips the logos.

| | |
|---|---|
| `HNK_SCENE=0` | the developers' menu without this port's additions. Light punch is button 1, heavy punch button 2 |
| `HNK_SCENE=6`, `HNK_SCENE=19` | the effect viewer, the violence warning |
| `HNK_SCENE=0 HNK_DEBUG=1:8` | then GameStart!: a page of the debug menu over the fight, here the collision boxes |
| `HNK_SCENE=0 HNK_STAGE=8` | then GameStart!: a debug stage, black |
