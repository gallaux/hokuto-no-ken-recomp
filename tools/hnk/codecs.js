'use strict';
// Decoders for both discs' packed data, used by build_pack.js and build_menu.js.

// The arcade's main compression, after the cartridge's own routine at 0xc98. n: bytes to produce.
exports.aw = function(b, p, n) {
  const w = i => b.readUInt16LE(p + i * 2) * 4 + p;
  let c = w(0), m = w(1), y = w(2), l = w(3), cb = 0, cv = 0, mb = 0, mv = 0, cur = [0, 1], prv = [0, 2], r11 = 0,
      r14 = 0, o = new Uint32Array(n / 4), i = 0;
  const g = () => {
    if (!cb) {
      cv = b.readUInt32LE(c);
      c += 4;
      cb = 32
    }
    const v = cv & 3;
    cv >>>= 2;
    cb -= 2;
    return v
  };
  while (i < o.length) {
    const k = g();
    let v, rep = 0, msk = 0;
    if (k == 0) {
      const s = g();
      if (s == 0) {
        prv = cur.slice();
        cur = [b[y], b[y + 1]];
        y += 2
      } else if (s == 1) {
        prv = cur.slice();
        cur[0] = b[y++]
      } else if (s == 2) {
        const t = cur;
        cur = prv;
        prv = t
      } else {
        prv = cur.slice();
        cur[1] = b[y++]
      }
      msk = 1
    } else if (k == 1)
      msk = 1;
    else if (k == 2) {
      v = b.readUInt32LE(l);
      l += 4
    } else {
      const s = g();
      if (s == 0) {
        v = b[y++] * 0x01010101 >>> 0
      } else if (s == 1) {
        rep = b[y++];
        v = r11
      } else if (s == 2)
        v = r14;
      else
        v = r11;
    }
    if (msk) {
      if (!mb) {
        mv = b.readUInt32LE(m);
        m += 4;
        mb = 32
      }
      const q = mv & 15;
      mv >>>= 4;
      mb -= 4;
      v = (cur[q & 1] | cur[q >> 1 & 1] << 8 | cur[q >> 2 & 1] << 16 | cur[q >> 3] << 24) >>> 0
    }
    r14 = r11;
    r11 = v;
    for (let z = Math.max(1, rep); z-- && i < o.length;) o[i++] = v;
  }
  return { d: new Uint8Array(o.buffer), l }
};
const tw = n => {
  let r = 0;
  for (let i = 0; i < 10; i++) r |= (n >> i & 1) << (2 * i);
  return r
};
// Undoes the Dreamcast's twiddled pixel order.
exports.untw = function(s, w, h) {
  const o = new Uint8Array(w * h), k = Math.min(w, h);
  for (let y = 0; y < h; y++)
    for (let x = 0; x < w; x++) {
      const bx = Math.floor(x / k), by = Math.floor(y / k);
      o[y * w + x] = s[(bx + by) * k * k + (tw(y % k) | tw(x % k) << 1)]
    }
  return o
};
// The PS2's compression, in its plain form.
exports.ps2 = function(b, p, n) {
  let s = p + 16 + b.readUInt16LE(p), c = p + 16, o = new Uint8Array(n + 4096), i = 0, m = 0, v = 0;
  const g = () => {
    m >>>= 1;
    if (!m) {
      v = b.readUInt32LE(c);
      c += 4;
      m = 0x80000000
    }
    return (v & m) !== 0
  };
  for (;;) {
    if (!g()) {
      o[i++] = b[s++];
      continue
    }
    let q, k;
    if (g()) {
      const x = b[s++];
      if (g()) {
        i += x & 128 ? ((x & 127) + 16) * 8 : x + 2;
        continue
      }
      q = (x >> 6) + 1;
      k = (x & 63) + 2
    } else {
      q = b[s] + 1;
      k = b[s + 1] + 3;
      s += 2;
      if (q == 1 && k == 3) break
    }
    if (q > i || i + k > o.length) throw Error('damaged data');
    for (; k--; i++) o[i] = o[i - q]
  }
  return { d: o.subarray(0, n), n: i }
};
// A picture table (TEXH): every picture's size and pieces.
exports.texh = function(b, o) {
  const n = b.readUInt32LE(o + 12), R = [];
  for (let i = 0; i < n; i++) {
    const s = o + b.readUInt32LE(o + 32 + 4 * i),
          t = {type: b.readUInt16LE(s), w: b.readUInt16LE(s + 4), h: b.readUInt16LE(s + 6), p: []},
          k = b.readUInt16LE(s + 2);
    for (let q = 0; q < k; q++) {
      const z = s + 24 + q * 32;
      t.p.push({
        f: b.readUInt32LE(z),
        o: b.readUInt32LE(z + 4),
        s: b.readUInt32LE(z + 12),
        w: b.readInt16LE(z + 20),
        h: b.readInt16LE(z + 22),
        r: [24, 26, 28, 30].map(e => b.readInt16LE(z + e)).join()
      })
    }
    R.push(t)
  }
  return R
};
const B0 = exports.ps2;
exports.ps2 = function(b, p, n) {  // dispatches the variants used by SLPM_666.60 0x290600 / 0x290880
  const h = i => b.readUInt16LE(p + 2 * i), pal = h(1) ? 1024 : 0;
  if (h(7) === 3) {
    let c = p + 16 + pal, s = c + h(0), k = c + h(6), o = new Uint8Array(n + 4096), i = 0, m = 0, v = 0, nx = 0;
    const g = () => {
      m >>>= 1;
      if (!m) {
        v = b.readUInt32LE(c);
        c += 4;
        m = 0x80000000
      }
      return (v & m) !== 0
    };
    for (;;) {
      if (!g()) {
        let q = b[k + (nx >> 1)];
        q = nx & 1 ? q >> 4 : q & 15;
        nx++;
        o[i++] = g() ? q | 16 : q;
        continue
      }
      let q, l;
      if (g()) {
        const x = b[s++];
        q = (x >> 6) + 1;
        l = (x & 63) + 2
      } else {
        q = b[s] + 1;
        l = b[s + 1] + 3;
        s += 2;
        if (q == 1 && l == 3) break
      }
      if (q > i || i + l > o.length) throw Error('damaged data');
      for (; l--; i++) o[i] = o[i - q]
    }
    return { d: o.subarray(0, n), n: i }
  }
  if (!pal) return B0(b, p, n);
  // B with embedded palette: shift the header view past the palette
  const t = Buffer.from(b.subarray(p + pal, p + pal + Math.min(n * 2 + 4096, b.length - p - pal)));
  t.writeUInt16LE(h(0), 0);
  return B0(t, 0, n)
};
// A PS2 palette of 256, whose middle rows are stored swapped.
exports.ps2pal = (b, p) => {
  const o = [];
  for (let i = 0; i < 256; i++) {
    const j = (i & 0xe7) | ((i & 8) << 1) | ((i & 16) >> 1);
    o.push([0, 1, 2, 3].map(k => b[p + 16 + j * 4 + k]))
  }
  return o
};
