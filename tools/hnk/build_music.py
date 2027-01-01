"""Builds local/ps2/music.pak: PS2 48 kHz stereo music, time-aligned to the arcade's tracks.
Usage: python build_music.py <decrypted cart> <ps2 iso> <out>"""
import sys, struct, zlib
import numpy as np
from concurrent.futures import ProcessPoolExecutor
TB = [230, 230, 230, 230, 307, 409, 512, 614]

def rd(p, o, n):
    with open(p, 'rb') as f:
        f.seek(o); return f.read(n)

def group(idx, tag):
    o = idx.find(tag, 0x190); n, = struct.unpack('<I', idx[o + 4:o + 8])
    v = struct.unpack(f'<{2 * n}I', idx[o + 8:o + 8 + 8 * n]); return list(zip(v[::2], v[1::2]))

def aica(d):
    st = 127; p = 0; o = []
    for b in d:
        for n in (b & 15, b >> 4):
            df = st * (2 * (n & 7) + 1) >> 3
            p = max(-32768, min(32767, p - df if n & 8 else p + df)); o.append(p)
            st = max(127, min(24576, st * TB[n & 7] >> 8))
    return np.array(o, np.float64)

def pcm(iso, o, s):
    r = np.frombuffer(rd(iso, 1942589 * 2048 + o, s // 1024 * 1024), '<i2').reshape(-1, 2, 256)
    return np.stack([r[:, 0].ravel(), r[:, 1].ravel()], 1)

def band(x, sr):
    X = np.fft.rfft(x); f = np.fft.rfftfreq(len(x), 1 / sr); X[(f < 200) | (f > 4000)] = 0
    return np.fft.irfft(X, len(x))

def track(a):
    cart, iso, i, (ao, asz), (po, psz) = a
    st = pcm(iso, po, psz); mid = st.astype(np.float64).mean(1)
    pts = []; W = 22050 * 3; total = asz * 2
    whole = aica(rd(cart, 0x1002800 + ao, min(asz, 11025 * 60)))
    for s in np.linspace(0, max(0, len(whole) - W), 5).astype(int):
        q = whole[s:s + W]
        if len(q) < 8000 or q.std() < 40: continue
        t48 = np.arange(int(len(q) * 48000 / 22050)) / 48000
        q48 = band(np.interp(t48, np.arange(len(q)) / 22050, q), 48000)
        c = int(s * 48000 / 22050); R = 48000 * 2; lo = max(0, c - R); y = band(mid[lo:c + len(q48) + R], 48000)
        if len(y) < len(q48): continue
        n = 1 << (len(y) + len(q48)).bit_length()
        z = np.fft.irfft(np.fft.rfft(y, n) * np.conj(np.fft.rfft(q48, n)), n)[:len(y) - len(q48) + 1]
        j = int(z.argmax()); w = y[j:j + len(q48)]
        pts.append((lo + j - c, float((w * q48).sum() / np.sqrt((w**2).sum() * (q48**2).sum() + 1)), float(np.sqrt((q48**2).mean() / ((w**2).mean() + 1)))))
    good = [p for p in pts if p[1] > .6] or pts
    lag = int(np.median([p[0] for p in good])); gain = float(np.median([p[2] for p in good]))
    return i, ao, asz, lag, gain, st.tobytes(), pts

if __name__ == '__main__':
    cart, iso, out = sys.argv[1:4]
    A, P = group(rd(cart, 0x1000800, 0x18d0), b'GIBM'), group(rd(iso, 1942585 * 2048, 6688), b'GIBM')
    with ProcessPoolExecutor(6) as ex: R = list(ex.map(track, [(cart, iso, i, A[i], P[i]) for i in range(1, len(A))]))
    # "Namida (Inst.)" is only on the PS2. It has no arcade data to match, so the game asks for it by number.
    if len(P) > 20:
        o, size = P[20]; R.append((20, o, 0, 0, float(np.median([r[4] for r in R])), pcm(iso, o, size).tobytes(), []))
    # chunk index: crc32 of every 32-byte block of arcade ADPCM -> (track, block)
    blocks = []
    for i, ao, asz, *_ in R:
        d = rd(cart, 0x1002800 + ao, asz)
        blocks += [(zlib.crc32(d[k * 32:k * 32 + 32]), i << 24 | k) for k in range(asz // 32)]
    blocks.sort(); B = np.array(blocks, '<u4')
    head = 16 + 32 * len(R); off = head + B.nbytes
    with open(out, 'wb') as f:
        f.write(b'HNKMUS1\0' + struct.pack('<II', len(R), len(B)))
        for i, ao, asz, lag, gain, d, pts in R:
            f.write(struct.pack('<IIifQQ', i, asz, lag, gain, off, len(d) // 4)); off += len(d)
        f.write(B.tobytes())
        for r in R: f.write(r[5])
    for i, ao, asz, lag, gain, d, pts in R: print(f'track {i:2} lag {lag:6} gain {gain:.3f}', [(p[0], round(p[1], 2)) for p in pts])
    u = np.unique(B[:, 0]).size; print('blocks', len(B), 'unique', u, 'MB', round(off / 1e6))
