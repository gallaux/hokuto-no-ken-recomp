"""Checks on the recorded sound: the volume settings, and the song only the PS2 has."""
import glob
import os
import sys
import wave

import numpy as np

from harness import ROOT

RATE = 44100
PER_FRAME = RATE / 59.94


def recording(result):
    with wave.open(os.path.join(result.folder, 'sound.wav')) as f:
        return np.frombuffer(f.readframes(f.getnframes()), np.int16).reshape(-1, 2).astype(float)


def loudness(name):
    """In a fight, seconds 55 to 80: loud with everything on, quieter without music, nothing with all of it off."""
    low, high = {'all': (800, 9000), 'no_music': (200, 9000), 'none': (0, 1), 'loud': (6500, 12000)}[name]

    def check(result):
        x = recording(result)[int(3300 * PER_FRAME):int(4900 * PER_FRAME)]
        level = float(np.sqrt((x ** 2).mean()))
        return [] if low <= level <= high else [f'level {level:.0f}, wanted {low} to {high}']
    return check


def namida(result):
    """The song is compared with the disc's own recording at three places."""
    sys.path.insert(0, os.path.join(ROOT, 'tools', 'hnk'))
    import build_music
    discs = [x for x in glob.glob(os.path.join(ROOT, '..', '*.iso')) if 'English' not in x]
    songs = build_music.group(build_music.rd(discs[0], 1942585 * 2048, 6688), b'GIBM')
    song = build_music.pcm(discs[0], *songs[20]).astype(float)[:48000 * 60].mean(1)
    song = np.interp(np.arange(len(song) * RATE // 48000) * 48000 / RATE, np.arange(len(song)), song)
    x, wrong = recording(result), []
    for second in (30, 45, 60):
        part = x[second * RATE:(second + 3) * RATE].mean(1)
        n = 1 << (len(song) + len(part)).bit_length()
        fit = np.fft.irfft(np.fft.rfft(song, n) * np.conj(np.fft.rfft(part, n)), n)[:len(song) - len(part)]
        same = song[int(fit.argmax()):][:len(part)]
        match = float((same * part).sum() / np.sqrt((same ** 2).sum() * (part ** 2).sum() + 1))
        if match < 0.95:
            wrong.append(f'at {second} s it matches the disc by {match:.2f}')
    return wrong
