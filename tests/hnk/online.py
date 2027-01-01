"""Online VS: pairs of hidden copies meet on the online screens of this computer and play.
usage: python tests/hnk/online.py [name ...] [--keep]     about a minute, in real time

Nothing reaches the network: the copies talk over 127.0.0.1, and the router is a pretend one.
"""
import http.server
import os
import re
import shutil
import subprocess
import sys
import threading
import time

from harness import GAME, PACKS, ROOT, RUNS

PADS = {f'SDL_{n}': '0' for n in ('XINPUT_ENABLED', 'JOYSTICK_HIDAPI', 'JOYSTICK_RAWINPUT', 'JOYSTICK_DIRECTINPUT',
                                  'JOYSTICK_WGI', 'JOYSTICK_GAMEINPUT')}
# Past the makers' names and the title, then VS ONLINE.
MENU = ['start@200', 'start@700', 'down@800', 'down@830', 'down@860', 'a@900']
HOST = MENU + ['a@970', 'a@1420']                      # HOST A GAME, later START
FOUND = MENU + ['down@1050', 'down@1080', 'down@1110', 'a@1140']    # the game this network lists
LETTERS = 'ABCDEFGHIKLMNOPRSTUVWXY'                    # as a controller goes through them
FIGHT = 'mash@150-2300'
LEAVE = ','.join(f'start@{at},up@{at + 30},a@{at + 60}' for at in (2400, 2600, 2800))
QUICK = {'HNK_ROUND_FRAMES': '300'}


def code_for(ip, port):
    """The same sums as framework/netplay/room_code.cpp, written apart from it."""
    usual, value = port == 7997, 0
    for part in ip.split('.'):
        value = value << 8 | int(part)
    length, bits = (8, 32) if usual else (12, 48)
    if not usual:
        value = value << 16 | port
    value ^= 0x3b94d1e7a26c & (1 << bits) - 1
    count = len(LETTERS) ** length >> bits
    value = value * count + ((value * 0x9e3779b97f4a7c15 & (1 << 64) - 1) >> 32) % count
    return ''.join(LETTERS[value // len(LETTERS) ** i % len(LETTERS)] for i in range(length))


def typing(code):
    """TYPE A CODE with the buttons of a controller. A held direction repeats, so each press is short."""
    keys, at = MENU + ['down@970', 'a@1010'], 1070
    for i, letter in enumerate(code):
        steps = LETTERS.index(letter)
        first = 'down' if steps <= len(LETTERS) // 2 else 'up'
        turns = steps if first == 'down' else len(LETTERS) - steps
        if i:
            keys.append(f'right@{at}')
            at += 12
        else:  # from nothing, down starts at A and up at the last one
            turns += first == 'down'
        for _ in range(turns):
            keys.append(f'{first}@{at}')
            at += 12
    return keys + [f'a@{at + 20}'], at + 20


class Router(http.server.BaseHTTPRequestHandler):
    """As much of a router as the game talks to."""
    asked = []

    def log_message(self, *_):
        pass

    def answer(self, text):
        self.send_response(200)
        self.end_headers()
        self.wfile.write(text.encode())

    def do_GET(self):
        self.answer('<root><serviceList><service><serviceType>urn:schemas-upnp-org:service:WANIPConnection:1'
                    '</serviceType><controlURL>/control</controlURL></service></serviceList></root>')

    def do_POST(self):
        body = self.rfile.read(int(self.headers['Content-Length'])).decode()
        action = self.headers['SOAPAction'].strip('"').split('#')[1]
        port = re.search(r'<NewExternalPort>(\d+)<', body)
        self.asked.append((action, int(port[1]) if port else 0))
        self.answer(f'<u:{action}Response><NewExternalIPAddress>127.0.0.1</NewExternalIPAddress></u:{action}Response>')


def start(name, keys, match, env, frames, options, settings=''):
    where = os.path.join(RUNS, name)
    shutil.rmtree(where, ignore_errors=True)
    os.makedirs(where)
    text = open(os.path.join(ROOT, 'game', 'game.toml'), encoding='utf8').read().replace('../local/', '../../../local/')
    text = text.replace('local/nvram/aw_flash.bin', f'local/test-runs/{name}/aw_flash.bin')
    for file, content in (('game.toml', text), ('config.toml', settings), ('opt.txt', options)):
        with open(os.path.join(where, file), 'w', encoding='utf8') as f:
            f.write(content)
    env = {**os.environ, **PADS, 'DREAM_HIDDEN': '1', 'USERNAME': 'Player', 'DREAM_SETTINGS': os.path.join(where, 'config.toml'),
           'HNK_PS2_DIR': PACKS, 'HNK_SCENE_TRACE': '1', 'HNK_OPTIONS_FILE': os.path.join(where, 'opt.txt'),
           'DREAM_MATCH_KEYS': match, **env}
    log = open(os.path.join(where, 'log.txt'), 'wb')
    return subprocess.Popen([GAME, '--config', os.path.join(where, 'game.toml'), '--window', '--no-audio',
                             '--present-mode', 'immediate', '--max-frames', str(frames), '--press', ','.join(keys)],
                            cwd=where, env=env, stdout=log, stderr=log)


def pair(name, port, host=None, guest=None, env={}, host_env={}, guest_env={}, guest_options='', host_options='', host_settings='', guest_settings='', frames=1500):
    """host and guest: (buttons on the way there, buttons in the match). What each said, and how it ended."""
    common = {'DREAM_MATCH_PORT': str(port), 'DREAM_NO_ROUTER': '1', **QUICK, **env}
    if 'DREAM_ROUTER' in common:
        del common['DREAM_NO_ROUTER']
    runs, out = [], []
    for side, script, own, options, settings, seed in (('host', host, host_env, host_options, host_settings, '1'),
                                                     ('guest', guest, guest_env, guest_options, guest_settings, '2')):
        if script:
            runs.append((f'{name}_{side}', start(f'{name}_{side}', script[0], script[1],
                                                 {**common, 'DREAM_MATCH_SEED': seed, **own}, frames, options, settings)))
    until = time.time() + 130
    for folder, run in runs:
        try:
            run.wait(max(1, until - time.time()))
        except subprocess.TimeoutExpired:
            run.kill()
            run.wait()
        with open(os.path.join(RUNS, folder, 'log.txt'), encoding='utf8', errors='replace') as f:
            out.append((run.returncode, f.read()))
    return out


def scenes(log):
    """Of the match: after the window changed hands, until it was over. A scene that came on a wrong guess is taken
    back and comes again, so 7 8 7 8 is 7 8. That both really agree is for the game to say: it compares its memory."""
    part, out = log.split('LAN backend=')[-1].split('online over')[0], []
    for x in re.findall(r'scene (-?\d+) at', part):
        out.append(int(x))
        while len(out) >= 4 and out[-4:-2] == out[-2:]:
            del out[-2:]
    return out


def over(log):
    return re.findall(r'online over: ?(.*)', log)


def same(a, b, *through):
    one, two = scenes(a[1]), scenes(b[1])
    n = min(len(one), len(two))
    wrong = [] if one[:n] == two[:n] and n else [f'scenes differ: {one} {two}']
    return wrong + [f'never came to scene {x}' for x in through if x not in one[:n]]


def ended(side, code, *notices):
    wrong = [] if side[0] == code else [f'exit code {side[0]}']
    return wrong if over(side[1])[:1] == list(notices) else wrong + [f'ended with {over(side[1])}, wanted {list(notices)}']


def whole():
    """A match to its winner and on, then the host leaves by the pause menu."""
    h, g = pair('on_whole', 7811, (HOST, f'{FIGHT},{LEAVE}'), (FOUND, FIGHT))
    return same(h, g, 7, 8, 1) + ended(h, 0, '') + ended(g, 0, '')


def wins():
    """Matches follow each other until somebody leaves. The line over the bars has the names, then also the wins."""
    h, g = pair('on_wins', 7881, (HOST, 'mash@150-4100'), (FOUND, 'mash@150-4000,quit@4000'),
                host_options='wins=0\nonline_name=JOE\n', guest_options='online_name=0123456789\n')
    lines = set(re.findall(r'over the bars: (.*)', h[1])) & set(re.findall(r'over the bars: (.*)', g[1]))
    lines = {x.strip() for x in lines}
    wrong = [] if {'JOE', '0123456789'} <= lines and lines & {'JOE 1WIN', '0123456789 1WIN'} else [f'the bars said {sorted(lines)}']
    again = scenes(h[1])
    return wrong + same(h, g, 7, 8, 1) + ([] if again.count(1) > 1 else [f'only one match: {again}']) + ended(h, 0, '0123456789 left')


def bad_line():
    """60 ms each way, uneven, 3 of 100 lost; the guest's own settings are other ones. The guest leaves."""
    h, g = pair('on_line', 7821, (HOST, FIGHT), (FOUND, f'{FIGHT},{LEAVE}'), env={'DREAM_MATCH_LINE': '60 15 3'},
                host_options='violence=0\nwins=1\nbalance=1\nonline_name=JOE\n', guest_options='language=0\nlevel=4\ntime=1\nmusic=10\nonline_name=JACK\n')
    back = [int(x) for x in re.findall(r'rollbacks=(\d+)', h[1] + g[1])] + [int(x) for x in re.findall(r' (\d+)RB', h[1] + g[1])]
    return same(h, g, 7, 8, 1) + ended(h, 0, '') + ended(g, 0, '') + ([] if back and max(back) > 0 else ['nothing was ever taken back'])


def walls(log):
    """How far apart the walls of the fights were, at normal zoom."""
    found = [line.split() for line in log.splitlines() if line.startswith('walls')]
    return {round((float(w[2]) - float(w[1])) * float(w[-1]), -1) for w in found}


def personal():
    """What only one of them sees and hears may differ: filter, mixes, buttons, clear text, volumes. Widescreen is the host's."""
    h, g = pair('on_personal', 7891, (HOST, FIGHT + ',quit@2400'), (FOUND, FIGHT),
                host_settings='[video]\nwidescreen = true\nfilter = "crt_geom"\n',
                host_options='ps2_mixes=1\nclear_text=1\nhistory_open=1\np1_buttons=11 10 5 4 3 2 1 0\np1_type=3\nbgm_level=0\nonline_name=JOE\n',
                guest_options='online_name=JACK\n')
    wrong = [] if all(w and min(w) >= 850 for w in (walls(h[1]), walls(g[1]))) else [f'walls {walls(h[1])} {walls(g[1])}']
    return wrong + same(h, g, 7, 8, 1) + ended(h, 0, '') + ended(g, 0, 'JOE left')


def guest_wide():
    """Only the guest has widescreen on: both fight between the walls of the host's 4:3 picture."""
    h, g = pair('on_guest_wide', 7893, (HOST, FIGHT + ',quit@2400'), (FOUND, FIGHT), guest_settings='[video]\nwidescreen = true\n',
                host_options='online_name=JOE\n')
    wrong = [] if all(w and max(w) <= 650 for w in (walls(h[1]), walls(g[1]))) else [f'walls {walls(h[1])} {walls(g[1])}']
    return wrong + same(h, g, 7, 8, 1) + ended(h, 0, '') + ended(g, 0, 'JOE left')


def vanished():
    """The guest's computer goes off in the fight."""
    h, g = pair('on_gone', 7831, (HOST, 'mash@150-4000'), (FOUND, 'mash@150-1500,gone@1500'))
    return same(h, g, 7) + ended(h, 0, 'The connection was lost') + ([] if g[0] == 9 else [f'guest exit {g[0]}'])


def by_code():
    """The router opens the port, the guest types the code. Then the host leaves on the character select."""
    server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Router)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    keys, last = typing(code_for('127.0.0.1', 7841))
    host = MENU + ['a@970', f'a@{last + 260}']
    # Before the other one is here the first line is COPY CODE, so nothing is pressed until then.
    h, g = pair('on_code', 7841, (host, 'start@600'), (keys, ''), frames=last + 300,
                env={'DREAM_ROUTER': f'http://127.0.0.1:{server.server_port}/desc.xml'})
    server.shutdown()
    names = [a for a, _ in Router.asked]
    wrong = [] if 'AddPortMapping' in names and ('DeletePortMapping', 7841) in Router.asked else [f'router was asked {Router.asked}']
    return wrong + same(h, g, 7) + ended(h, 0, '') + ended(g, 0, '')


def nobody():
    """A right code for a computer that is not there, and a wrong one."""
    keys, last = typing(code_for('127.0.0.1', 7859))
    good = pair('on_nobody', 7851, guest=(keys, ''), frames=last + 800)[0]
    keys, last = typing('ABCDEFG')
    bad = pair('on_mistake', 7853, guest=(keys, ''), frames=last + 100)[0]
    return ended(good, 0, 'Nobody answered') + ended(bad, 0, 'That code has a mistake')


def names():
    """The host is called by its login name, the guest has none to use and gets a number. The guest leaves: the host reads who did."""
    h, g = pair('on_names', 7861, (HOST, ''), (FOUND, 'quit@400'), host_env={'USERNAME': 'mary-jane w'}, guest_env={'USERNAME': 'Admin'})
    host_name = 'online_name=MARY\n' in open(os.path.join(RUNS, 'on_names_host', 'opt.txt'), encoding='utf8').read()
    kept = re.search(r'online_name=(PLAYER\d{4})\n', open(os.path.join(RUNS, 'on_names_guest', 'opt.txt'), encoding='utf8').read())
    return ([] if host_name else ['the host is not called by its login']) + same(h, g, 7) + (ended(h, 0, kept[1] + ' left') if kept else ['the guest was given no name'])


def renaming():
    """With a controller, the name that was there goes and another one comes."""
    keys = MENU + ['down@970', 'down@1000', 'a@1030', 'left@1070', 'left@1085', 'left@1100', 'down@1130', 'right@1150', 'down@1170', 'a@1200']
    alone = pair('on_renaming', 7863, guest=(keys, ''), guest_options='online_name=KEN\n', frames=1300)[0]
    text = open(os.path.join(RUNS, 'on_renaming_guest', 'opt.txt'), encoding='utf8').read()
    # The next start finds it: saving the options once more writes the same name.
    again = start('on_again', MENU + ['b@970', 'down@1010', 'down@1030', 'down@1050', 'down@1070', 'a@1100', 'b@1150', 'b@1190'], '', {'DREAM_NO_ROUTER': '1'}, 1300, text)
    again.wait(60)
    after = open(os.path.join(RUNS, 'on_again', 'opt.txt'), encoding='utf8').read()
    return ([] if alone[0] == 0 else [f'exit code {alone[0]}']) + ([] if 'online_name=AB\n' in text and 'online_name=AB\n' in after
                                                                 else ['the new name was not kept'])


TESTS = dict(personal=personal, guest_wide=guest_wide, wins=wins, names=names, renaming=renaming, whole=whole, bad_line=bad_line, vanished=vanished, by_code=by_code, nobody=nobody)


def main():
    names = [a for a in sys.argv[1:] if not a.startswith('-')] or list(TESTS)
    began, results = time.time(), {}

    def run(name):
        try:
            results[name] = TESTS[name]()
        except Exception as e:
            results[name] = [f'{type(e).__name__} {e}']
        print('FAIL' if results[name] else 'ok  ', name, '; '.join(results[name]), flush=True)

    threads = [threading.Thread(target=run, args=(n,)) for n in names]
    for t in threads:
        t.start()
    for t in threads:
        t.join()
    bad = [n for n in names if results[n]]
    if not bad and '--keep' not in sys.argv:
        for folder in os.listdir(RUNS):
            if folder.startswith('on_'):
                shutil.rmtree(os.path.join(RUNS, folder), ignore_errors=True)
    print(f'{len(names) - len(bad)} of {len(names)} passed in {time.time() - began:.0f} s')
    sys.exit(bool(bad))


if __name__ == '__main__':
    main()
