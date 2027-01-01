"""Plays the real game with scripted buttons and reads back what it reported.

Every run gets a folder of its own under local/test-runs, with fresh settings and saves, so the player's
own files are never touched. Buttons are written 'name@frame' and last 8 frames; 'p2' in front of the name
is player 2. a is light punch, x light kick, b heavy punch, y heavy kick.
"""
import glob
import os
import re
import shutil
import subprocess
from dataclasses import dataclass, field

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
GAME = os.environ.get('HNK_GAME') or os.path.join(ROOT, 'build-window', 'game', 'hnk_boot.exe')  # HNK_GAME: another build
RUNS = os.path.join(ROOT, 'local', 'test-runs')
PACKS = os.path.join(ROOT, 'local', 'ps2')


@dataclass
class Job:
    """One run of the game. `check` gets the Result and returns what is wrong, as a list of texts."""
    name: str
    frames: int
    keys: list
    check: object
    options: str = ''            # console_options.txt
    settings: str = ''           # config.toml: display, sound and input settings
    files: dict = field(default_factory=dict)
    env: dict = field(default_factory=dict)
    arcade: bool = False
    every: int = 60              # with --pictures: one picture each so many frames
    pictures: bool = False       # take them even without --pictures
    sound: bool = False
    window: str = ''             # its size, to take pictures of the window and not of the machine's screen
    before: object = None        # called with the folder before the game starts
    code: int = 0                # how the program must end
    allow_unmapped: bool = False  # forced moves can touch what a real fight would have set up


class Result:
    def __init__(self, job, code, log):
        self.job, self.code, self.log = job, code, log
        self.folder = folder(job)
        self.lines = log.splitlines()
        self.scenes = [int(x) for x in re.findall(r'scene (\d+) at frame', log)]

    def starting(self, text):
        return [line for line in self.lines if line.startswith(text)]

    def moves(self, side):
        return [int(x) for x in re.findall(rf'side {side} move (\d+)', self.log)]

    def read(self, name):
        path = os.path.join(self.folder, name)
        return open(path, encoding='utf8').read() if os.path.exists(path) else ''

    def has(self, name):
        return os.path.exists(os.path.join(self.folder, name))

    def pictures(self):
        return sorted(glob.glob(os.path.join(self.folder, 'screenshot*')))

    def pixels(self, step=101):
        """Some of the last picture's colour values."""
        with open(self.pictures()[-1], 'rb') as f:
            return f.read()[20::step]


def folder(job):
    return os.path.join(RUNS, job.name)


def play(job, pictures=False):
    where = folder(job)
    shutil.rmtree(where, ignore_errors=True)
    os.makedirs(where)
    settings = open(os.path.join(ROOT, 'game', 'game.toml'), encoding='utf8').read()
    settings = settings.replace('../local/', '../../../local/')
    settings = settings.replace('local/nvram/aw_flash.bin', f'local/test-runs/{job.name}/aw_flash.bin')
    for name, text in {'game.toml': settings, 'opt.txt': job.options, 'config.toml': job.settings, **job.files}.items():
        os.makedirs(os.path.dirname(os.path.join(where, name)), exist_ok=True)
        with open(os.path.join(where, name), 'w', encoding='utf8', newline='\n') as f:
            f.write(text)
    if job.before:
        job.before(where)
    command = [GAME, '--config', os.path.join(where, 'game.toml'), '--window', '--no-audio', '--unthrottled',
               '--present-mode', 'immediate', '--max-frames', str(job.frames), '--rtc-seed', '1000000000']
    if job.keys:
        command += ['--press', ','.join(job.keys)]
    if pictures or job.pictures:
        command += ['--screenshot-every', str(job.every)]
    if job.window:
        command += ['--screenshot-presented']
    if job.arcade:
        command += ['--edition', 'arcade']
    if job.sound:
        command += ['--wav', os.path.join(where, 'sound.wav')]
    # A gamepad plugged into this computer must not play along.
    pads = {f'SDL_{name}': '0' for name in ('XINPUT_ENABLED', 'JOYSTICK_HIDAPI', 'JOYSTICK_RAWINPUT',
                                            'JOYSTICK_DIRECTINPUT', 'JOYSTICK_WGI', 'JOYSTICK_GAMEINPUT')}
    # The windows stay hidden: nothing pops up or takes the focus from whoever uses this computer.
    env = {**os.environ, **pads, 'DREAM_HIDDEN': '1', 'DREAM_SETTINGS': os.path.join(where, 'config.toml'),
           'HNK_PS2_DIR': PACKS, 'HNK_SCENE_TRACE': '1', 'HNK_PLAIN_START': '1',
           'HNK_OPTIONS_FILE': os.path.join(where, 'opt.txt'), **job.env}
    if job.window:
        env['DREAM_WINDOW_SIZE'] = job.window
    try:
        done = subprocess.run(command, cwd=where, env=env, capture_output=True, timeout=float(os.environ.get('HNK_TIMEOUT', 150)))
        code, output = done.returncode, done.stderr + done.stdout
    except subprocess.TimeoutExpired as e:
        code, output = 'timeout', (e.stderr or b'') + (e.stdout or b'')
    log = output.decode('utf8', 'replace')
    with open(os.path.join(where, 'log.txt'), 'w', encoding='utf8') as f:
        f.write(log)
    return Result(job, code, log)


def problems(result):
    """What no run may show, then what this one was for."""
    job, wrong = result.job, []
    if result.code != job.code:
        wrong.append(f'exit code {result.code}')
    if job.code:
        return wrong + job.check(result)
    for what in ('unmapped memory accesses', 'untranslated call targets'):
        found = re.findall(rf'{what}: (\d+)', result.log)
        if not found:
            wrong.append(f'no report of {what}')
        elif found[-1] != '0' and not (job.allow_unmapped and what.startswith('unmapped')):
            wrong.append(f'{found[-1]} {what}')
    wrong += re.findall(r'fault.*', result.log)[:1]
    try:
        wrong += job.check(result) or []
    except Exception as e:  # a check that cannot read its result has failed too
        wrong.append(f'check failed: {type(e).__name__} {e}')
    return wrong


def sheet(files, out, columns=6, width=320):
    """Pictures side by side in one file."""
    from PIL import Image, ImageDraw
    images = [Image.open(f).convert('RGB') for f in files]
    if not images:
        return
    height = width * images[0].height // images[0].width
    page = Image.new('RGB', (columns * width, (len(images) + columns - 1) // columns * height))
    pen = ImageDraw.Draw(page)
    for i, image in enumerate(images):
        at = i % columns * width, i // columns * height
        page.paste(image.resize((width, height)), at)
        pen.text((at[0] + 3, at[1] + 3), os.path.basename(files[i])[-12:], fill=(255, 255, 0))
    page.save(out)


# --- buttons ---------------------------------------------------------------------------------------

def seq(at, keys, step=40):
    return [f'{k}@{at + step * i}' for i, k in enumerate(keys.split())]


def keys(text):
    return text.split()


def hold(key, first, last, step=8):
    return [f'{key}@{f}' for f in range(first, last, step)]


def mash(first, last, step=30, buttons='abxy', player=''):
    return [f'{player}{buttons[i % len(buttons)]}@{f}' for i, f in enumerate(range(first, last, step))]


DIRECTIONS = {'8': ['up'], '6': ['right'], '2': ['down'], '3': ['down', 'right'], '4': ['left'], '1': ['down', 'left']}


def motion(at, numbers, button, step):
    """A special move, directions as on a number pad, for a fighter on the left."""
    out = [f'{d}@{at + step * i}' for i, n in enumerate(numbers) for d in DIRECTIONS[n]]
    return out + [f'{button}@{at + step * (len(numbers) - 1) + 2}']
