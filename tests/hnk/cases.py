"""What is tested. Scenes: 1 fight, 7 character select, 8 versus, 9 continue, 11 winner, 14 title, 15 ranking, 17 staff roll."""
import functools
import os
import random
import re
import shutil
import threading

from harness import ROOT, Job, hold, keys, mash, motion, play, seq

plain_once = threading.Lock()

FIGHT, SELECT, VERSUS, CONTINUE, WINNER, TITLE, RANKING, STAFF = 1, 7, 8, 9, 11, 14, 15, 17

# From the title to a menu line, then in.
OPTION = seq(970, 'down ' * 7, 30) + ['a@1200']
TRAINING = keys('down@960 down@1000 down@1040 down@1080 a@1120')
SURVIVAL = keys('down@960 down@1000 down@1040 down@1080 down@1120 a@1160 a@1500')
HISTORY = seq(960, 'down ' * 6) + ['a@1240']
QUICK = {'HNK_ROUND_FRAMES': '240'}


def visits(*wanted):
    """The scenes after the title come in this order."""
    def check(r):
        got = r.scenes[r.scenes.index(TITLE) + 1:]
        return [] if got[:len(wanted)] == list(wanted) else [f'scenes {got}, wanted {list(wanted)}']
    return check


def ends_with(*wanted):
    return lambda r: [] if r.scenes[-len(wanted):] == list(wanted) else [f'scenes end {r.scenes[-6:]}']


def says(*texts):
    return lambda r: [f'never said "{t}"' for t in texts if t not in r.log]


def silent(*texts):
    return lambda r: [f'said "{t}"' for t in texts if t in r.log]


def both(*checks):
    return lambda r: [w for c in checks for w in c(r)]


def keeps(name, text):
    return lambda r: [] if r.read(name).strip() == text.strip() else [f'{name} holds {r.read(name)[:90]!r}']


def fine(_):
    return []


# --- starting up -------------------------------------------------------------------------------------

def starts_with(*wanted):
    return lambda r: [] if r.scenes[1:1 + len(wanted)] == list(wanted) else [f'scenes start {r.scenes[:5]}']


def logo_stays(r):
    """The word FIST in the logo is blue in every picture of the menu."""
    wrong = [] if r.scenes[-1] == TITLE else [f'left the menu: {r.scenes}']
    for name in r.pictures()[len(r.pictures()) // 4:]:
        with open(name, 'rb') as f:
            data = f.read()
        across, down = map(int, data.split(b'\n')[1].split())
        pixels = data[-3 * across * down:]
        red = blue = 0
        for y in range(down * 16 // 100, down * 27 // 100, 4):
            row = pixels[3 * across * y:3 * across * (y + 1)]
            part = row[3 * (across * 16 // 100):3 * (across * 37 // 100)]
            red, blue = red + sum(part[0::3]), blue + sum(part[2::3])
        if blue < 1.3 * red:
            return wrong + [f'the logo is broken in {os.path.basename(name)}: red {red}, blue {blue}']
    return wrong


def startup():
    """The makers' names, the opening film (13), the title. The warning (18) comes first in the Arcade edition in
    Japanese, if not skipped. Start ends the film."""
    show, japanese, real = '[patches]\nskip_warning = false\n', 'language=0\n', {'HNK_PLAIN_START': '0'}
    # "PRESS START BUTTON": only Start gets to the menu, and only that screen gives way to the demo.
    yield Job('st_idle', 4400, ['start@200'], starts_with(10, TITLE, VERSUS), env=real)
    yield Job('st_menu', 4400, keys('start@200 start@700'), lambda r: [] if r.scenes[-1] == TITLE else [f'left the menu: {r.scenes}'], env=real)
    yield Job('st_back', 4800, keys('start@200 start@700 b@800'), ends_with(TITLE, VERSUS), env=real)
    # After a minute the title lets its pictures go for the demo. Not behind the menu: the logo stays whole.
    yield Job('st_wait', 7000, keys('start@200 start@700'), logo_stays, env=real, every=100, pictures=True)
    yield Job('st_play', 1500, keys('start@200 start@700 a@800'), starts_with(10, TITLE, SELECT), env=real)
    yield Job('st_c', 9000, [], starts_with(10, 13, TITLE), settings=show, env=real)
    yield Job('st_cs', 1100, ['start@900'], starts_with(10, 13, TITLE), env=real)
    yield Job('st_cj', 700, [], starts_with(10, 13), options=japanese, settings=show, env=real)
    yield Job('st_a', 700, [], starts_with(10, 13), arcade=True, settings=show, env=real)
    yield Job('st_aj', 700, [], starts_with(10, 13), options=japanese, arcade=True, env=real)
    yield Job('st_ajw', 1300, [], starts_with(18, 10, 13), options=japanese, arcade=True, settings=show, env=real)


# --- editions, versus modes, joining and continuing -------------------------------------------------

def modes():
    fight = mash(2600, 7400)
    yield Job('v1', 7500, keys('down@1000 a@1040 a@1400 coin@1450 right@1480 right@1520 a@1600') + fight,
              visits(SELECT, VERSUS, FIGHT, SELECT), env=QUICK, every=50)  # VS CPU, stage 2
    yield Job('v2', 7500, keys('down@1000 down@1040 a@1080 coin@1380 right@1400 a@1480 p2a@1560') + fight,
              visits(SELECT, VERSUS, FIGHT, SELECT), env=QUICK, every=50)  # VS 2P
    yield Job('v3', 5500, keys('a@1000 down@1420 start@1480 a@1540') + [k for i, f in enumerate(range(3200, 5400, 22)) for k in (f'right@{f}', f'{"aybx"[i % 4]}@{f + 3}')],
              both(visits(SELECT, VERSUS, FIGHT), says('kenoh strength')), env={'HNK_ROUND_FRAMES': '600'}, every=50)
    yield Job('v4', 5000, keys('coin@900 start@1100 down@1350 start@1420 a@1500') + mash(2800, 4900),
              both(visits(SELECT, VERSUS, FIGHT), says('kenoh strength')), env=QUICK, arcade=True, every=50)
    yield Job('v5', 6500, keys('a@1000 a@1500'), ends_with(WINNER, CONTINUE), env=QUICK, every=50)
    yield Job('e1', 4600, keys('a@1000 a@1500 p2start@3300'), ends_with(12, SELECT), every=115)  # player 2 joins
    yield Job('e2', 4400, keys('down@1000 down@1040 a@1080 a@1500 p2a@1560'), visits(SELECT, VERSUS, FIGHT), every=110)
    yield Job('e3', 3600, keys('coin@900 start@1100 a@1700'), visits(SELECT, VERSUS, FIGHT), arcade=True, every=90)
    yield Job('e4', 7200, [], visits(VERSUS, FIGHT, RANKING), every=180)  # the demo, left alone
    slow = {'HNK_ROUND_FRAMES': '300'}
    coins = keys('coin@900 coin@930 coin@960 coin@990 start@1000 a@1400')
    for name, joins in (('j2', range(6500, 7000, 50)), ('j3', range(6250, 6500, 50))):  # late on the continue screen
        yield Job(name, 7400, coins + [f'p2start@{f}' for f in joins], ends_with(FIGHT, WINNER, CONTINUE),
                  options='win_point=0\n', env=slow, arcade=True)
    yield Job('quit', 4000, keys('up@1000 a@1060 left@1120 a@1180'), closes, every=200)
    yield Job('quit_no', 1700, keys('up@1000 a@1060 a@1180 down@1260 a@1320'), visits(SELECT), every=200)  # NO, then ARCADE
    # Damaged PS2 files: the album says so and lets go, and the arcade game still plays.
    yield Job('bad_disc', 3000, HISTORY + keys('a@1500') + seq(1560, 'up up up up up up a') + ['a@2100'],
              both(visits(SELECT, VERSUS), says('art.pak is missing or damaged')), env={'HNK_PS2_DIR': 'packs'},
              files={f'packs/{n}.pak': 'damaged' for n in ('art', 'menu', 'music')})


def closes(r):
    saved = ['aw_flash.bin', 'aw_flash.bin.sram.bin']
    late = [int(x) for x in re.findall(r'at frame (\d+)', r.log) if int(x) > 1200]
    return [f'{n} was not written' for n in saved if not r.has(n)] + ([f'still running at {late}'] if late else [])


# --- options -----------------------------------------------------------------------------------------

def options():
    everything = (OPTION + seq(1300, 'down down down down a right right down left down left down right a', 30)
                  + seq(1800, 'down right a down right a', 90) + seq(2500, 'down down a down a', 40) + seq(2700, 'down a a down a b b'))
    yield Job('o1', 3300, everything, both(says('voice bank 2 line 0', 'voice bank 2 line 1', 'ps2 music: track 1'),
                                           saved('win_point=1', 'language=1', 'ps2_balance=0')), every=20)
    game = OPTION + seq(1300, 'a right down right down right down right down b down down a') + keys('a@2300 start@2400')
    yield Job('o2', 2900, game, saved('level=3', 'round_time=4', 'win_point=2', 'violence=1'), options='language=1\n', every=20)
    yield Job('su3', 2600, SCORES + seq(1450, 'down down down down down x left right b b', 100), fine, every=20)
    table = '900 9 ZZZ\n741 0 AAA\n300 0 HKT\n108 1 HKT\n77 2 HKT\n55 3 HKT\n54 4 HKT\n53 5 HKT\n52 6 A_B\n51 7 HKT\n'
    yield Job('l2', 3000, SCORES + seq(1450, 'down down down down', 100), keeps('survival_ranking.txt', table),
              files={'survival_ranking.txt': table}, every=20)
    yield Job('clear', 2600, SCORES + keys('x@1800 left@1860 a@1920'), cleared, files={'survival_ranking.txt': table}, every=20)
    from sound import loudness, namida
    noise = keys('a@1000 a@1400') + mash(3300, 4900, 20, 'ayb')
    for name, text in (('all', ''), ('loud', 'bgm_level=128\nvoice_level=128\nse_level=128\n'), ('no_music', 'bgm_level=0\n'), ('none', 'bgm_level=0\nvoice_level=0\nse_level=0\n')):
        yield Job('sound_' + name, 4900, noise, loudness(name), options=text, sound=True)
    yield Job('n1', 4000, OPTION + seq(1300, 'down down down down a down down down left a'), namida, sound=True)

    # The menu of the Tab key turns the same options, in a fight as well.
    for key, value, line in (('level', 4, 'level=4'), ('bgm_level', 0, 'bgm_level=0'), ('history_open', 1, 'history_open=1'),
                             ('balance', 1, 'ps2_balance=1'), ('game_language', 0, 'language=0')):
        yield Job('tab_' + key, 1500, [], saved(line), env={'DREAM_MENU_AT': '1100', 'DREAM_MENU_SET': f'{key}={value}'})
    # Cheats: what each holds, and that the scores are as before.
    for key, sign in (('life', r'life 192 (?!192)'), ('aura', r'aura 256 (?!256)'), ('boost', r'boost 222 (?!222)'), ('fatal', r'stars \d 0$'), ('one_hit', r'life \d+ [01] ')):
        yield Job('cheat_' + key, 6000, keys('a@1100 a@1500') + mash(3400, 5900, 24, 'axby'),
                  lambda r, sign=sign: [] if len(re.findall(sign, r.log.replace('\r', ''), re.M)) > 5 else ['it does not hold'],
                  env={'DREAM_MENU_AT': '1000', 'DREAM_MENU_SET': f'cheat_{key}=1'})
    # Three fights won and one lost, with a cheat: the score that made the ranking is taken out on the title.
    yield Job('cheat_scores', 20000, keys('a@1100 a@1500') + mash(3400, 7000, 24, 'axby') + [f'start@{f}' for f in range(11000, 19500, 300)],
              says('the rankings are put back'), env={'DREAM_MENU_AT': '1000', 'DREAM_MENU_SET': 'cheat_one_hit=3'})
    # The mouse: OPTION, GAME OPTION, the right arrow of TIME LIMIT twice, EXIT. Then SOUND SETTINGS, the bar of the music, and the right button.
    yield Job('mouse', 1900, [], saved('round_time=5', 'level=2', 'bgm_level=96'), env={
        'HNK_MOUSE': '320,436@1040 c320,436@1080 c320,180@1260 300,172@1340 c560,172@1380 c560,172@1420 c100,412@1500'})
    # The main menu line by line; each page of Option by click, and back.
    yield Job('mouse_menu', 1900, [], says(*(f'mouse: line {i}' for i in range(9))), env={
        'HNK_MOUSE': ' '.join(f'320,{268 + 24 * i}@{1060 + 12 * i}' for i in range(9))})
    yield Job('mouse_root', 2000, [], says(*(f'mouse: line {i}' for i in range(6))), env={
        'HNK_MOUSE': 'c320,436@1060 ' + ' '.join(f'320,{180 + 40 * i}@{1260 + 20 * i}' for i in range(6))})
    # KEY CONFIG: TYPE of player 2 turned twice. The ranking: cleared only by YES, which is not chosen by itself.
    yield Job('mouse_keys', 2000, [], saved('p2_type=2'), env={
        'HNK_MOUSE': 'c320,436@1060 c320,220@1260 c400,118@1340 c400,118@1380 r0,0@1440'})
    ranks = 'c320,436@1060 c320,260@1260 c120,446@1380 121,447@1382 122,447@1384 '
    yield Job('mouse_rank', 2000, [], lambda r: [] if cleared(r) else ['the ranking was cleared'], files={'survival_ranking.txt': table}, env={'HNK_MOUSE': ranks + 'c370,446@1420'})
    yield Job('mouse_clear', 2000, [], cleared, files={'survival_ranking.txt': table}, env={'HNK_MOUSE': ranks + 'c305,446@1420'})
    # QUIT with the mouse still moving as the question appears: NO stays chosen, and YES can be reached with the buttons.
    yield Job('mouse_quit', 2200, keys('left@1300 a@1340'), says('stop: '), env={
        'HNK_MOUSE': 'c320,460@1060 321,460@1062 322,460@1064 323,460@1066'})
    # A click at the character select, where the mouse does nothing, is not for the menu after it: that would open the next one.
    yield Job('mouse_late', 2100, keys('down@1000 down@1040 a@1080 p2down@1460 start@1540'), ends_with(SELECT, TITLE), env={'HNK_MOUSE': 'c320,268@1500'})
    # The album: three down by a click, two more with the wheel, then what is in the middle, and out of both.
    yield Job('mouse_album', 2200, [], both(ends_with(TITLE), says('mouse: line 3 clicked', 'mouse: line 0 clicked')), options='history_open=1\n',
              files={'history.txt': '20 0 0 ' + '0' * 77 + '\n'}, env={
                  'HNK_MOUSE': 'c320,412@1060 c320,420@1400 w0,-2@1440 c320,240@1480 c320,240@1600 r0,0@1750'})
    # A code has eight letters, whatever is typed. Only an address is longer.
    code = keys('down@970 down@1000 down@1040 a@1060 down@1200 a@1240')
    for name, typed, kept in (('long', 'krmt-bxavabcd', 'KRMTBXAV'), ('odd', 'jqzKRMTB XAV1234', 'KRMTBXAV'), ('digits', '123456789012', '12345678'),
                              ('address', '192.168.100.200:7998', '192.168.100.200:7998')):
        yield Job('code_' + name, 1500, code, lambda r, kept=kept: [] if f'typed: {kept}' in [line.strip() for line in r.lines] else [f'not {kept}: {r.starting("typed")}'], env={'HNK_TYPE': typed})
    # The pages of VS ONLINE: each line, TYPE A CODE, back, and out.
    yield Job('mouse_online', 1900, [], both(ends_with(TITLE), says(*(f'mouse: line {i}' for i in range(3)), 'mouse: line 1 clicked', 'mouse: line -1 back')), env={
        'HNK_MOUSE': 'c320,340@1060 100,130@1200 100,170@1220 100,210@1240 c100,170@1260 r0,0@1340 c100,250@1420'})
    yield Job('mouse_bar', 1900, [], saved('bgm_level=32'), env={
        'HNK_MOUSE': 'c320,436@1080 c320,340@1260 c424,132@1340 r0,0@1420 r0,0@1460'})
    yield from own_buttons()


def set_to(**wanted):
    return lambda r: [f'"{k}={v}" was not saved' for k, v in wanted.items() if f'{k}={v}\n' not in r.read('opt.txt')]


def own_buttons():
    """KEY CONFIG. HNK_PADS presses gamepad buttons and keys on it, by frames since it opened."""
    page, fresh = OPTION + seq(1300, 'down a'), '0 1 2 3 4 5 10 11'
    pad = {'HNK_PAD_KIND': '1'}
    # The top button takes P from the left one. On S, the left shoulder changes places with the right one.
    yield Job('keys_swap', 1900, page + seq(1360, 'down down down down down') + keys('start@1700'),
              set_to(p1_buttons='1 0 2 3 10 5 4 11'), env={**pad, 'HNK_PADS': '0tri@35,0l1@230'})
    yield Job('keys_2p', 1900, page + seq(1360, 'p2down p2down p2down') + keys('start@1700'),
              set_to(p1_buttons=fresh, p2_buttons='2 1 0 3 4 5 10 11'), env={**pad, 'HNK_PADS': '1sq@170'})
    # Player 1 goes over to player 2's half: a button there is player 2's, and the own half stays as it was.
    yield Job('keys_other', 1900, page + seq(1360, 'down down down right') + keys('start@1700'),
              set_to(p1_buttons=fresh, p2_buttons='2 1 0 3 4 5 10 11'), env={**pad, 'HNK_PADS': '0sq@190'})
    # Select of the keyboard moves to Q, which was P: it is no longer that.
    yield Job('keys_select', 2000, page + seq(1360, 'down ' * 14, 16) + keys('start@1800'),
              both(set_to(p1_keys='0 14 24 12 15 18 0 0 0 0 17 16'),
                   lambda r: [] if re.search('p1_coin = .*key:Q"', r.read('config.toml')) else ['Select is not on Q']),
              env={'HNK_PADS': '0k20@300'}, options='p1_keys=20 14 24 12 15 18 0 0 0 0 17 16\n')
    yield Job('keys_type', 1900, page + seq(1400, 'right right') + keys('start@1700'), set_to(p1_type='2', p2_type='0'), env=pad)
    # Keys: Q (20) takes HP, then J (13) moves from P to HP, and Q goes to P.
    yield Job('keys_board', 1900, page + keys('down@1360 down@1480 start@1700'),
              set_to(p1_keys='20 13 24 12 15 18 0 0 0 0 17 16'), env={'HNK_PADS': '0k20@120,0k13@180'})
    # A gamepad can turn past KEYBOARD: it is not cut off, and its buttons change nothing there.
    yield Job('keys_past', 1900, page + seq(1400, 'left right') + keys('start@1700'), set_to(p1_type='0', p1_buttons=fresh), env=pad)
    # DEFAULT puts everything back, EXIT leaves.
    yield Job('keys_reset', 1900, page + seq(1400, 'up up', 20) + keys('down@1560 a@1620'), both(
        set_to(p1_buttons=fresh, p1_type='0'), says('key config')), env={**pad, 'HNK_PADS': '0cir@120,0cro@330'},
              options='p1_buttons=11 10 5 4 3 2 1 0\np1_type=3\n')
    # Widescreen on, then the game speed, which is on the GAME OPTION page.
    yield Job('display', 2400, OPTION + seq(1300, 'down down down a') + seq(1450, 'down down down right b b', 40)
              + seq(1720, 'up up up a down down down down down right right b b', 40),
              lambda r: [f'{x} was not saved' for x in ('widescreen = true', 'game_speed = 120', 'screen = 0')
                         if x not in r.read('config.toml')])
    # The setup of an unknown controller: its last page puts that player's buttons back, then leaves by itself.
    yield Job('pad_setup', 1500, [], set_to(p1_buttons=fresh, p1_type='0'), env={'HNK_SETUP': '3 14'},
              options='p1_buttons=11 10 5 4 3 2 1 0\np1_type=3\n')


def filters():
    """Every filter for the whole picture can be made, and draws one that is neither black nor untouched."""
    options = open(os.path.join(ROOT, 'framework/render/include/dream/render/video_options.h'), encoding='utf8').read()
    names = re.findall(r'"(\w+)", "[^"]*",\s*"[^"]*\.slangp"', options)
    assert len(names) == 14
    for name in names:
        yield title_picture(name)


def title_picture(name):
    return Job('filter_' + name, 1150, ['down@1000'], filtered, every=100, pictures=True, window='960x720',
               settings=f'[video]\nfilter = "{name}"\n')


@functools.lru_cache
def unfiltered():
    return play(title_picture('original')).pixels()


def filtered(r):
    with plain_once:
        plain = unfiltered()
    mine = r.pixels()
    changed = sum(abs(a - b) > 8 for a, b in zip(mine, plain)) / len(plain)
    wrong = r.starting('screen filter')
    if sum(mine) < sum(plain) / 4:
        wrong.append('the picture is dark')
    if changed < 0.03:
        wrong.append(f'only {changed:.1%} of the picture changed')
    return wrong


SCORES = OPTION + seq(1300, 'down down a', 30)


def saved(*lines):
    return lambda r: [f'"{x}" was not saved' for x in lines if x not in r.read('opt.txt').split()]


def cleared(r):
    first = r.read('survival_ranking.txt').split('\n')[0]
    return [] if first == '300 0 HKT' else [f'first place is still {first}']


# --- Ken-Oh ------------------------------------------------------------------------------------------

def kenoh():
    raoh = TRAINING + keys('down@1480 a@1580 a@1700')
    his = TRAINING + keys('down@1480 start@1530 a@1580 a@1700')
    full = seq(3700, 'start down down down a right down right down right b b', 30)

    def half(at, d, b):
        steps = [f'{k}@{at + 20 * r + o}' for r in (0, 1) for k, o in (('down', 0), ('down', 4), (d, 4), (d, 8))]
        return steps + [f'{b}@{at + 34}'] if b else steps

    def jump(at, late, b):
        steps = [f'{k}@{at + late + 16 * r + o}' for r in (0, 1) for k, o in (('down', 0), ('right', 4), ('right', 8))]
        return [f'up@{at}'] + steps + [f'{b}@{at + late + 30}']

    fatal, none = says('kenoh fatal'), silent('kenoh fatal')
    for b in 'abxy':
        yield Job('k' + b, 4560, his + full + half(4200, 'right', b), fatal, every=10)
    for b in 'ab':
        yield Job('r' + b, 4560, raoh + full + half(4200, 'right', b), none, every=10)  # plain Raoh never has it
        yield Job('a' + b, 4560, his + full + half(4200, 'right', '') + ['up@4224', 'right@4224', f'{b}@4242'], fatal, every=10)
        for late in (6, 12, 18):
            yield Job(f'j{late}{b}', 4400, his + full + jump(4200, late, b), fatal, every=6)
    yield Job('jr', 4400, raoh + full + jump(4200, 12, 'b'), none, every=6)


# --- Training ----------------------------------------------------------------------------------------

def training():
    start = TRAINING + keys('a@1500 a@1620')

    def setting(at, line, right):
        """Enemy or training page: pause, open the first of them, go down, change, resume."""
        out = [f'start@{at}'] + seq(at + 30, 'down down down a', 30) + seq(at + 150, 'down ' * line, 30)
        return out + seq(at + 160 + 30 * line, 'right ' * right, 30) + [f'start@{at + 190 + 30 * (line + right)}']

    # The round is live from about frame 3550; Start does nothing before that.
    # The mouse on the pause menu: each line, the command list scrolled three ways, a setting of Training turned, out of each page, and the fight goes on.
    lines = ' '.join(f'300,{150 + 32 * i}@{3850 + 10 * i}' for i in range(7))
    yield Job('mouse_pause', 4500, start + ['start@3750'], both(ends_with(FIGHT), says(*(f'mouse: line {i}' for i in range(7)), 'line 2 clicked', 'line 3 clicked', 'line 4 clicked')), env={
        'HNK_MOUSE': lines + ' c300,214@3960 w0,-3@3990 c600,400@4010 c200,80@4030 r0,0@4060 c300,246@4090 c500,246@4120 r0,0@4150 c300,278@4180 r0,0@4210 c300,150@4240'})
    # KEY CONFIG over a fight, left by the right button, then EXIT.
    yield Job('mouse_exit', 4700, start + ['start@3750'], both(ends_with(FIGHT, TITLE), says('line 1 clicked', 'line 6 clicked')), env={
        'HNK_MOUSE': 'c300,182@3800 c400,118@3850 r0,0@3900 c300,342@3950'})
    hits, near = mash(4360, 4740, 30, 'axb'), hold('right', 4100, 4350)
    yield Job('t_open', 4750, start + near + hits, says('training hit'), every=30)
    enemy = ['start@3750'] + seq(3780, 'down down down down a', 30) + seq(3930, 'down down', 30) + ['left@3990', 'start@4050']
    # DISPLAY on ALL, with the hitboxes, then the same presses ending on INPUT: the fight goes the same way.
    def boxes(name, turns, check):
        return Job(name, 4900, start + ['start@3750'] + seq(3780, 'down down down a down down down', 30) + seq(4000, turns, 20) + ['start@4120']
                   + hold('right', 4170, 4400) + mash(4410, 4880, 30, 'axby'), check, every=30)

    def same_fight(r):
        plain = play(boxes('t_plain', 'right right right left left', None))
        shutil.rmtree(plain.folder, ignore_errors=True)
        one, two = ([x for x in y.lines if x.startswith(('training hit', 'dummy '))] for y in (r, plain))
        return ([] if one == two and any('hit' in x for x in one) else ['the fight went another way']) + (
            [] if 'hitboxes of 2' in r.log and 'hitboxes' not in plain.log else ['hitboxes missing, or there unasked'])
    yield boxes('t_boxes', 'right right right right right', same_fight)
    yield Job('t_guard', 4750, start + enemy + near + hits, both(silent('training hit'), blocks), every=30)
    yield Job('t_reset', 4950, start + hold('right', 3750, 3950) + mash(3960, 4150, 30, 'axb') + keys('start@4410 y@4450'),
              says('training hit', 'training reset'), every=30)
    yield Job('t_star', 5150, start + setting(3750, 2, 1) + hold('right', 4070, 4250) + mash(4260, 5140, 24, 'axb'),
              says('training hit'), every=30)
    # With life recovery off the dummy can be beaten, and the match starts over instead of ending.
    rush = [k for i, f in enumerate(range(4320, 11900, 24)) for k in (f'right@{f}', f'{"axb"[i % 3]}@{f + 8}')]
    yield Job('t_beaten', 11920, start + setting(3750, 4, 1) + hold('right', 4150, 4310) + rush, starts_over)
    lists = keys('a@1000 down@1420 start@1480 a@1540') + seq(3900, 'start down down a ' + 'down ' * 7)
    yield Job('qk', 4700, lists, fine, every=20)  # Ken-Oh's command list, then Raoh's in English
    yield Job('ql', 4700, keys('a@1000 down@1420 a@1540') + seq(3900, 'start down down a ' + 'down ' * 7), fine,
              options='language=1\n', every=20)


def blocks(r):
    stunned = [line for line in r.starting('dummy') if int(re.search(r'stun (\d+)', line)[1]) > 0]
    return [] if stunned else ['the dummy never blocked']


def starts_over(r):
    life = [int(x) for x in re.findall(r'^dummy .* life (-?\d+)', r.log, re.M)]
    down = next((i for i, x in enumerate(life) if x <= 0), None)
    if down is None:
        return [f'the dummy was never beaten, lowest life {min(life)}']
    return ([] if 192 in life[down:] else ['no new match']) + ([] if r.scenes[-1] == FIGHT else [f'scenes {r.scenes}'])


# --- Survival ----------------------------------------------------------------------------------------

def survival():
    rush = [k for i, f in enumerate(range(2600, 9000, 22)) for k in (f'right@{f}', f'{"aybx"[i % 4]}@{f + 3}')]
    yield Job('su1', 9000, SURVIVAL + rush, both(visits(SELECT, VERSUS, FIGHT, RANKING, TITLE), says('survival fight 1 lost')),
              options='level=0\n')
    yield Job('su2', 9000, SURVIVAL, both(visits(SELECT, VERSUS, FIGHT, RANKING, TITLE), says('survival fight 1 lost')),
              env={'HNK_ROUND_FRAMES': '300'})
    many = mash(2600, 16000, 18, 'aybx')
    yield Job('w1', 16000, SURVIVAL + many + hold('right', 2600, 15990), ten_wins, options='level=0\n', env={'HNK_WEAK': '10'}, every=40)
    early = [k for k in many if int(k.split('@')[1]) < 8000]
    yield Job('w2', 11000, SURVIVAL + early + hold('right', 2600, 8000), says('survival fight 3 won'),
              options='level=0\nlanguage=1\n', env={'HNK_WEAK': '3'}, every=30)


def ten_wins(r):
    fights = re.findall(r'survival fight (\d+) (\w+) score (\d+)', r.log)
    wrong = [] if [f[:2] for f in fights[:10]] == [(str(i), 'won') for i in range(1, 11)] else [f'fights {fights}']
    top = r.read('survival_ranking.txt').split('\n')[0].split()
    return wrong + ([] if top[:1] == [fights[9][2]] else [f'the table starts with {top}'])


# --- History ----------------------------------------------------------------------------------------

def flags(n):
    return '1' * n + '0' * (77 - n)


def album(cursor, have=0, half=0, full=0):
    return f'{cursor} {half} {full} {flags(have)}\n'


def history():
    def job(name, frames, more, before, after, **k):
        return Job(name, frames, HISTORY + more, keeps('history.txt', after) if isinstance(after, str) else after,
                   files={'history.txt': before}, **k)
    yield job('h1', 2600, seq(1500, 'down down down up left right', 90) + keys('down@2100 right@2200 down@2300'), album(14), fine, every=20)
    yield job('h2', 3000, keys('right@1500 down@1600 a@1700 down@1800 select@1900 select@1960 b@2100 a@2300 start@2500'), album(80), fine,
              options='history_open=1\n', every=20)
    fight = [k for i, f in enumerate(range(2600, 7800, 22)) for k in (f'right@{f}', f'{"aybx"[i % 4]}@{f + 3}')]
    yield job('h3', 8000, ['a@1500'] + fight, album(8), visits(VERSUS, FIGHT, TITLE), options='level=0\n', every=40)
    yield job('h4', 2600, keys('start@1900 start@2300'), album(14, 39), album(14, 39, 1), every=20)       # half-way reward
    yield job('h5', 6000, keys('down@1500 a@1600'), album(231, 40, 1), visits(STAFF))
    yield job('h6', 2600, keys('start@1900 start@2300'), album(80, 77, 1), album(80, 77, 1, 1), every=20)  # last reward
    yield job('h7', 2200, keys('a@1500 b@1900'), album(81, 30), fine, options='language=0\n', every=20)
    yield job('h_bad', 1800, [], 'nonsense', fine)


ROWS = [8, 10, 27, 31, 56, 67, 80, 113, 116, 119, 131, 135, 137, 151, 167, 177, 181, 211, 226]  # each battle's row
PAIRS = [(3, 4), (0, 4), (0, 8), (0, 4), (9, 5), (0, 5), (0, 3), (5, 1), (0, 1), (2, 1), (0, 6), (9, 6), (5, 6), (0, 7),
         (0, 7), (0, 2), (2, 1), (0, 1), (0, 1)]
GOALS = [[2], [3, 4], [5, 7, 8, 10, 11, 70], [6, 9, 12, 13], [14, 15, 51], [16, 17, 18, 19], [0, 1, *range(20, 34)],
         [35, 36], [37, 40], [38, 39], [42, 43, 47], [41, 44], [45, 46, 48, 49, 50], [52, 53, 54], [56, 57, 58, 59, 60],
         [34, 61, 62], [55, *range(63, 70)], [71, 72], [73, 74, 75, 76]]
# picture: the fighter and move that give it
MOVES = {5: (0, 99), 9: (0, 224), 61: (0, 228), 40: (1, 89), 75: (1, 207), 35: (1, 222), 74: (1, 238), 66: (2, 156),
         65: (2, 183), 69: (2, 187), 23: (3, 102), 31: (3, 125), 1: (3, 150), 2: (3, 155), 32: (3, 156), 25: (3, 176),
         20: (3, 193), 6: (4, 99), 12: (4, 187), 4: (4, 210), 13: (4, 231), 17: (5, 228), 52: (7, 97), 57: (7, 207),
         10: (8, 159), 8: (8, 182), 41: (9, 89), 14: (9, 139), 51: (9, 211), 44: (9, 222)}


def battle(name, number, more, check, forced, options='level=0\n', frames=4600, **env):
    return Job(name, frames, HISTORY + more, check, options=options, files={'history.txt': album(ROWS[number])},
               env={'HNK_ACTS': forced, **env}, every=900, allow_unmapped=True)


def pictures():
    for number, pair in enumerate(PAIRS):
        for p in GOALS[number]:
            if p in MOVES and MOVES[p][0] in pair:
                who, move = MOVES[p]
                yield battle(f'u{number}_{p}', number, ['a@1500'], says(f'history picture {p}'),
                             f'{pair.index(who)}:{move}', frames=4150)


def answers(text, move=None):
    """The computer reacted, and its fighter then did that move."""
    def check(r):
        said = any(text in line for line in r.starting('history computer'))
        return ([] if said else ['no reaction']) + ([] if move is None or move in r.moves(1) else [f'never did move {move}'])
    return check


def computer():
    go = ['a@1550']
    quiet = silent('history computer')
    yield battle('hc_raoh', 7, go, answers('answers move 188', 182), ','.join(['0:188'] * 8))
    yield battle('hc_shin', 1, go, answers('answers move 16', 158), ','.join(['0:161', '0:162'] * 4))
    yield battle('hc_juda', 12, go, answers('answers move 207', 207), ','.join(['0:207'] * 6), HNK_STARS='0')
    yield battle('hc_stance', 3, go, answers('takes his stance', 228), 'x', HNK_STARS='0')
    yield battle('hc_stance_not', 3, go, silent('takes his stance'), 'x', HNK_STARS='3')
    yield battle('hc_ken', 3, ['left@1450'] + go, answers('answers move 228'), ','.join(['0:228'] * 6))
    yield battle('hc_kenoh', 18, go, says('kenoh strength'), ','.join(['1:207'] * 3))
    yield battle('hc_raoh_not', 8, go, quiet, 'x')


# --- the rebalancing switch, and Jagi ------------------------------------------------------------------

def balance():
    shin = [k for r in range(32) for k in motion(3250 + 75 * r, '236' if r % 8 else '623', 'x', (3, 5, 2, 7)[r // 8])]
    rei = [k for r in range(32) for k in motion(3250 + 75 * r, '623', 'a', 2 if r < 16 else 5)]
    cases = {  # battle, which side, buttons, forced moves, moves that must happen, edits that must follow
        'shin': (3, True, shin, 'x', {159}, ['fighter 4 list 13abc']),
        'rei': (5, True, rei, 'x', {161}, ['list 130b0 word 1314c is 608000']),
        'heart': (2, True, ['y@5600'], '0:210,0:229,0:164,0:210,0:229,0:164', {164, 210, 229},
                  ['fighter 8 list 16e30', 'fighter 8 list 16fcc', 'fighter 8 list 18904', 'list 14e4c word 14e68 is 100012']),
        'mamiya': (4, False, hold('right', 3300, 5600, 9), ','.join(['0:187'] * 14), {187},
                   ['fighter 9 list 18e84'])}  # 18e98 follows only some of her hits
    for name, (number, second, inputs, forced, wanted, edits) in cases.items():
        for rule in (0, 1):
            def check(r, wanted=wanted, edits=edits, rule=rule):
                did = [f'move {x} never came' for x in wanted - set(r.moves(0))]
                return did + (says(*edits)(r) if rule else silent('ps2 balance')(r))
            yield battle(f'ba_{name}{rule}', number, (['left@1450'] if second else []) + ['a@1550'] + inputs, check, forced,
                         options=f'level=0\nps2_balance={rule}\n', frames=5700)


def jagi():
    """His "say my name" super, by real inputs in the Arcade edition, in both languages."""
    def super_move(at, button_late, step=4, path='6321463214'):
        held = {}
        for i, n in enumerate(path):
            for d in {'6': ['right'], '3': ['down', 'right'], '2': ['down'], '1': ['down', 'left'], '4': ['left']}[n]:
                runs = held.setdefault(d, [])
                if runs and runs[-1][1] == at + i * step:
                    runs[-1][1] += step
                else:
                    runs.append([at + i * step, at + i * step + step])
        out = []
        for d, runs in held.items():
            for first, last in runs:
                out.append(f'{d}@{first}')
                while first + 8 < last:
                    first = min(first + 8, last - 8)
                    out.append(f'{d}@{first}')
        return out + [f'b@{at + (len(path) - 1) * step + button_late}']

    keys_ = keys('coin@900 coin@930 coin@960 coin@990 start@1100 p2start@1400') + seq(1500, 'down down down', 50) + keys('a@1750 p2a@1850')
    keys_ += hold('right', 3340, 3560, 6)
    for r in range(3):
        keys_ += hold('right', 3650 + 600 * r, 3780 + 600 * r, 6) + super_move(3804 + 600 * r, (1, 2, 4)[r])
    for name, language in (('jg_en', 1), ('jg_jp', 0)):
        yield Job(name, 5700, keys_, lambda r: [] if {192, 193, 194, 195} <= set(r.moves(0)) else ['no super'],
                  options=f'language={language}\n', env={'HNK_ACTS': 'x'}, arcade=True)


# --- random buttons for a long time -------------------------------------------------------------------

def soak():
    def noise(seed, first, last, player=''):
        dice = random.Random(seed)
        names = ['left', 'right', 'right', 'up', 'down', 'down', 'a', 'b', 'x', 'y', 'c']
        return [f'{player}{dice.choice(names)}@{f}' for f in range(first, last, 6)]
    two = keys('down@1000 down@1040 a@1080 down@1480 start@1530 a@1580 p2down@1480 p2start@1530 p2a@1600')
    yield Job('s1', 9000, two + noise(1, 2700, 9000) + noise(2, 2700, 9000, 'p2'), fine, every=900)
    yield Job('s2', 9000, keys('a@1000 a@1500') + noise(3, 2600, 9000), fine, options='language=1\n', every=900)
    yield Job('s3', 9000, noise(5, 1000, 9000), fine, options='ps2_mixes=1\n', every=900)


def dev():
    """The developers' menu from the Tab key: in, every screen it offers, a fight with every debug page, and out. The sound player."""
    line, tab = [], {'HNK_DEV_AT': '1640'}
    yield Job('dev_out', 2400, line + ['start@1950'], visits(0, TITLE), pictures=True, env=tab)
    # From a fight it goes by the title.
    yield Job('dev_fight', 5200, keys('a@1000 a@1400'), lambda r: [] if r.scenes[-3:] == [FIGHT, TITLE, 0] else [f'{r.scenes}'], env={'HNK_DEV_AT': '4300'})
    # And from a page of Option.
    yield Job('dev_option', 2400, OPTION + ['a@1400'], visits(0), env=tab)
    for n in range(1, 21):
        empty = 2 <= n <= 5  # a name and nothing else: the menu stays
        yield Job(f'dev_{n}', 2900, line + seq(1900, 'down down down down', 25) + ['a@2010'] + seq(2050, 'down ' * n, 16) + [f'a@{2070 + 16 * n}'],
                  visits(0) if empty else visits(0, n), env=tab)
    turns = [f'coin@{2400 + 30 * i}' for i in range(38)]
    yield Job('dev_debug', 3700, line + ['a@1950'] + turns + ['start@3600'],
              lambda r: [] if r.log.count('debug page') == 38 and r.scenes[-3:] == [0, FIGHT, 0] else [f'{r.log.count("debug page")} pages, {r.scenes[-4:]}'], env=tab)
    sounds = OPTION + seq(1300, 'down down down down a', 30) + seq(1480, 'down down down down left down', 30)
    yield Job('dev_effects', 1700 + 105 * 24, sounds + [x for i in range(105) for x in (f'a@{1690 + 24 * i}', f'right@{1702 + 24 * i}')],
              lambda r: [] if (n := len(set(r.starting('effect ')))) == 105 and 'effect 125' in r.log else [f'{n} effects'])
    yield Job('dev_announcer', 2300, sounds[:-2] + ['left@1600', 'left@1620', 'down@1650', 'a@1700', 'left@1800', 'a@1850'],
              both(says('voice bank 0 line 0'), says('voice bank 0 line 7')))


def no_disc():
    """Without the PS2 files: the arcade machine, with coins, its own pictures and its own music."""
    nowhere = {'HNK_PS2_DIR': os.path.join(ROOT, 'docs')}
    plays = both(visits(SELECT, VERSUS, FIGHT), silent('uploads replaced'), says('only the Arcade edition'))
    yield Job('no_disc', 6400, [f'coin@{2000}'] + [f'start@{f}' for f in range(600, 3600, 100)] + mash(3650, 6400, 40), plays, env=nowhere, sound=True)

    def disc_added(r):
        later = play(Job('no_disc_later', 1700, keys('down@1000 a@1040'), None, settings=r.read('config.toml')))
        shutil.rmtree(later.folder, ignore_errors=True)
        return [] if SELECT in later.scenes else [f'with the disc it is still the arcade machine: {later.scenes}']
    # A start without the disc leaves nothing behind that keeps the Console edition away once the disc is there.
    yield Job('no_disc_first', 900, [], disc_added, env=nowhere)
    # Asking for the other edition does not help.
    yield Job('no_disc_console', 1500, keys('down@1000 a@1040'), lambda r: [] if SELECT not in r.scenes else ['it has the PS2 menu'],
              env=nowhere, options='language=0\n')


def picking():
    """One pad picks both fighters: its own, then the opponent. The second pad has no say."""
    def who(one, two):
        def check(r):
            first = [x.split() for x in r.starting('side ') if ' at 0 ' in x]
            return [] if [x[7] for x in first] == [str(one), str(two)] else [f'fought {first}']
        return check
    menu = {'vs_cpu': 'down@1000 a@1080', 'training': ' '.join(f'down@{1000 + 30 * i}' for i in range(4)) + ' a@1130'}
    for name, way in menu.items():
        yield Job(f'pick_{name}', 4000, keys(way + ' down@1500 down@1520 p2down@1560 a@1640 down@1720 down@1740 down@1760 a@1880 a@1960'),
                  who(2, 4), env={'HNK_ACTS': 'x'})
    # Only ARCADE has a clock there. On Raoh Start chooses Ken-Oh, elsewhere it leaves.
    yield Job('select_waits', 2300, keys('down@1000 down@1040 a@1080'), ends_with(SELECT))
    yield Job('select_clock', 2600, keys('a@1000'), visits(SELECT, VERSUS))
    yield Job('select_kenoh', 1700, keys('down@1000 down@1040 a@1080 start@1500'), ends_with(SELECT))
    yield Job('select_leave', 1900, keys('down@1000 down@1040 a@1080 p2down@1460 start@1540'), ends_with(SELECT, TITLE))


def waits(r):
    """The game stands still while the engine's menu is open, and goes on after."""
    at = [int(line.split()[-1]) for line in r.starting('menu ')]
    return [] if len(at) == 2 and at[1] - at[0] <= 2 else [f'menu opened and closed at frames {at}']


def walls():
    """Both walk away from each other: they stop at the sides of the picture, further apart in a wide one."""
    apart = keys('down@1000 down@1040 a@1080 a@1480 p2a@1560') + hold('left', 3500, 4100) + [f'p2{k}' for k in hold('right', 3500, 4100)]

    def stop(gap):
        def check(r):
            last = [float(x) for x in r.starting('walls ')[-1].replace('fighters', '').replace('view', '').replace('zoom', '').split()[1:]]
            left, right, one, two = last[:4]
            return [] if abs(two - one - gap) < 5 and left < one and two < right else [f'ended at {last}']
        return check
    yield Job('menu_waits', 1500, [], waits, env={'DREAM_MENU_AT': '1100'})
    yield Job('walls', 4100, apart, stop(640))
    yield Job('walls_wide', 4100, apart, stop(888), settings='[video]\nwidescreen = true\n')

    def super_fills(r):
        """Behind Souther's super: lightning up to the edge. And his arm, which is cut off there, never ends where the 4:3 picture would."""
        lit = cut = 0
        for path in r.pictures():
            with open(path, 'rb') as f:
                _, size, _, data = (f.readline(), f.readline(), f.readline(), f.read())
            wide, high = map(int, size.split())
            strip = lambda x, y0, y1: [data[(y * wide + i) * 3:(y * wide + i) * 3 + 3] for y in range(high * y0 // 100, high * y1 // 100, 2) for i in range(x, x + 8)]
            blue = lambda dots: sum(d[2] for d in dots) > 2 * sum(d[0] for d in dots) and sum(d[2] for d in dots) > 20 * len(dots)
            skin = lambda dots: sum(d[0] > 110 and d[0] > 1.3 * d[2] for d in dots)
            if blue(strip(wide * 84 // 100, 25, 80)):
                lit += blue(strip(wide - 8, 2, 80))
                edge = wide // 8  # of the 4:3 picture
                cut += skin(strip(edge + 2, 20, 80)) > 20 and not skin(strip(edge - 12, 20, 80))
        return [] if lit and not cut else [f'lightning at the edge in {lit} pictures, the arm cut off in {cut}']
    yield Job('super_wide', 4300, keys('down@1000 down@1040 a@1080') + seq(1480, 'down ' * 7, 14) + keys('a@1640 p2a@1680'), super_fills,
              settings='[video]\nwidescreen = true\n', window='640x360', env={'HNK_ACTS': '0:170'}, every=3, pictures=True)


def states():
    """A saved state comes back in its own edition. The other one refuses it and plays on."""
    def from_console(where):
        first = play(Job('state_first', 2300, TRAINING, None, env={'DREAM_SAVE_AT': '2000'}))
        shutil.copytree(os.path.join(first.folder, 'states'), os.path.join(where, 'states'))
        shutil.rmtree(first.folder, ignore_errors=True)
    load = {'DREAM_LOAD_AT': '1300'}
    yield Job('state_console', 2700, TRAINING, says('state.saved', 'state.loaded'), env={'DREAM_SAVE_AT': '2000', 'DREAM_LOAD_AT': '2300'})
    # Started as Arcade from the command line, then Console chosen in the menu, which starts the game again.
    yield Job('choose_console', 1500, [], lambda r: [] if r.log.count('edition=0 (inactive)') == 1 and re.search(r'edition=0 (?!\(inactive)', r.log)
              else ['did not come back as Console'], env={'DREAM_CHOOSE_AT': '900'}, arcade=True)
    yield Job('state_arcade', 2000, [], both(says('state.layout_failed'), silent('state.loaded')), env=load, arcade=True, before=from_console)


GROUPS = dict(states=states, no_disc=no_disc, picking=picking, walls=walls, dev=dev, startup=startup, modes=modes, options=options, filters=filters, kenoh=kenoh, training=training, survival=survival, history=history,
              pictures=pictures, computer=computer, balance=balance, jagi=jagi, soak=soak)
