// Builds local/ps2/art.pak: PS2 replacements for the arcade's lossy (VQ, 4-bit-per-channel) art
// and for its 4-bit palettes. Usage: node build_pack.js <decrypted cart> <ps2 iso> <out>
'use strict';
const fs = require('fs'), D = require('./codecs.js');
const [, , cart, iso, out] = process.argv;
const rd = (f, o, n) => {
  const h = fs.openSync(f, 'r'), b = Buffer.alloc(n);
  let g = 0;
  while (g < n) {
    const r = fs.readSync(h, b, g, n - g, o + g);
    if (!r) throw Error('short read ' + f);
    g += r
  }
  fs.closeSync(h);
  return b
};
const A = rd(cart, 0x1002800, 0x4b1a800), P = rd(iso, 1942589 * 2048, 0x7608800);
// --- the renderer's content hash (framework/render/src/texture.cpp, hash_bytes) ---
const M = (1n << 64n) - 1n, K = 1099511628211n;
function hash(b) {
  let h = 14695981039346656037n, n = b.length, p = 0;
  const v = o => b.readBigUInt64LE(o);
  if (n >= 32) {
    let a = h, c = h ^ 0x9e3779b97f4a7c15n, d = h ^ 0xbf58476d1ce4e5b9n, e = h ^ 0x94d049bb133111ebn;
    while (n >= 32) {
      a = (a ^ v(p)) * K & M;
      c = (c ^ v(p + 8)) * K & M;
      d = (d ^ v(p + 16)) * K & M;
      e = (e ^ v(p + 24)) * K & M;
      p += 32;
      n -= 32
    }
    h = ((((a ^ c) * K & M) ^ ((d ^ e) * K & M)) * K) & M
  }
  while (n >= 8) {
    h = (h ^ v(p)) * K & M;
    p += 8;
    n -= 8
  }
  while (n--) h = (h ^ BigInt(b[p++])) * K & M;
  return h
}
// Every picture table before `end`, one entry per picture, with a key made of its size and pieces.
const sets = (b, end) => {
  const L = [];
  let o = -1;
  while ((o = b.indexOf('TEXH', o + 1)) >= 0 && o < end) {
    if (o % 16 || b.readUInt16LE(o + 8) != 4) continue;
    for (const s of D.texh(b, o)) {
      s.at = o;
      s.key = s.w + 'x' + s.h + '|' + s.p.map(p => p.r + ',' + p.w + ',' + p.h).join('|');
      L.push(s)
    }
  }
  return L
};
const nib = (f, n) => f >>> n & 15;
// A vector-quantised arcade piece as RGBA. fmt: 0 ARGB1555, 1 RGB565, 2 ARGB4444.
function vq(b, p, fmt) {
  const w = p.w, h = p.h, ix = D.untw(b.subarray(2048), w / 2, h / 2), o = new Uint8Array(w * h * 4);
  for (let y = 0; y < h; y++)
    for (let x = 0; x < w; x++) {
      const v = b.readUInt16LE(ix[(y >> 1) * (w / 2) + (x >> 1)] * 8 + ((x & 1) * 2 + (y & 1)) * 2),
            j = (y * w + x) * 4;
      if (fmt == 2) {
        o[j] = (v >> 8 & 15) * 17;
        o[j + 1] = (v >> 4 & 15) * 17;
        o[j + 2] = (v & 15) * 17;
        o[j + 3] = (v >> 12) * 17
      } else if (fmt == 1) {
        o[j] = (v >> 11) * 255 / 31;
        o[j + 1] = (v >> 5 & 63) * 255 / 63;
        o[j + 2] = (v & 31) * 255 / 31;
        o[j + 3] = 255
      } else {
        o[j] = (v >> 10 & 31) * 255 / 31;
        o[j + 1] = (v >> 5 & 31) * 255 / 31;
        o[j + 2] = (v & 31) * 255 / 31;
        o[j + 3] = v >> 15 ? 255 : 0
      }
    }
  return o
}
// The PS2's twin of a piece: indexes and palette, or null when it is stored another way.
function ps(s, p) {
  const b = s.at + p.o;
  if (nib(p.f, 12) != 6) return null;
  const c = nib(p.f, 16), n = p.w * p.h;
  let ix;
  if (c == 7)
    ix = P.subarray(b + 16 + 1024, b + 16 + 1024 + n);
  else if (c == 6) {
    const r = D.ps2(P, b, n);
    if (r.n != n) return null;
    ix = r.d
  } else
    return null;
  return { ix, pal: D.ps2pal(P, b).map(c => [c[0], c[1], c[2], Math.min(255, Math.round(c[3] * 255 / 128))]) }
}
// Kind 4 is the game's main compression. Kind 1 (arcade 0x8c0102a8) writes a doubled byte once more
// and then how often it repeats.
const tile = (s, p) => {
  const n = 2048 + p.w * p.h / 4, at = s.at + p.o;
  if (nib(p.f, 16) == 4) return Buffer.from(D.aw(A, at, n).d);
  const o = Buffer.alloc(n), end = at + p.s - (p.f >>> 9 & 3);
  let q = at, i = 0, last = -1;
  while (q < end && i <= n) {
    const b = A[q];
    if (b == last) {
      let c = A[q + 1];
      while (c-- && i < n) o[i++] = b;
      q += 2;
      last = -1
    } else {
      if (i < n) o[i] = b;
      i++;
      last = b;
      q++
    }
  }
  if (i != n) st.badSize = (st.badSize || 0) + 1;
  return o
};
// Mean squared difference between an arcade piece and its twin.
const err = (u, q) => {
  let e = 0, n = q.ix.length;
  for (let i = 0; i < n; i++) {
    const c = q.pal[q.ix[i]], a = u[i * 4 + 3] / 255, b = c[3] / 255;
    for (let k = 0; k < 3; k++) e += (u[i * 4 + k] * a - c[k] * b) ** 2;
    e += (u[i * 4 + 3] - c[3]) ** 2
  }
  return e / (n * 4)
};
const as = sets(A, A.length), pm = new Map();
for (const s of sets(P, P.length)) {
  if (!s.p.length) continue;
  (pm.get(s.key) || pm.set(s.key, []).get(s.key)).push(s)
}
const db = e => 10 * Math.log10(65025 / Math.max(e, .01)), left = new Map(), miss = {};
const seen = new Map(), st = {
  retiled: 0,
  vqTiles: 0,
  noTwin: 0,
  poor: 0,
  effects: 0,
  redrawn: 0,
  packed: 0,
  dup: 0
},
      worst = [];
for (const s of as) {
  if (s.type & 1) continue;
  const V = s.p.filter(p => nib(p.f, 12) == 2);
  if (!V.length) continue;
  const cand = pm.get(s.key) || [], cache = new Map();
  s.p.forEach((p, i) => {
    if (nib(p.f, 12) != 2) return;
    st.vqTiles++;
    const raw = tile(s, p), h = hash(raw);
    if (seen.has(h)) {
      st.dup++;
      return
    }
    let best = null;
    for (const c of cand) {
      let q = cache.get(c.at + ':' + c.p[i].o);
      if (q === undefined) {
        try {
          q = ps(c, c.p[i])
        } catch (e) {
          q = null
        }
        cache.set(c.at + ':' + c.p[i].o, q)
      }
      if (!q) continue;
      for (const f of [2, 1, 0]) {
        const e = err(vq(raw, p, f), q);
        if (!best || e < best[0]) best = [e, q, f]
      }
    }
    if (best && db(best[0]) >= 20) {
      seen.set(h, {w: p.w, h: p.h, q: best[1]});
      st.packed++;
      return
    }
    (left.get(s) || left.set(s, []).get(s)).push({p, raw, h})
  })
}
// --- second pass: the PS2 often cuts the same picture into other tile sizes. Compare whole pictures. ---
// A whole picture put together from its pieces.
function canvas(s, get) {
  const o = new Uint8Array(s.w * s.h * 4);
  let any = 0;
  for (const p of s.p) {
    const t = get(p);
    if (!t) continue;
    any = 1;
    const [x0, y0, x1, y1] = p.r.split(',').map(Number);
    for (let y = 0; y < Math.min(p.h, y1 - y0); y++)
      for (let x = 0; x < Math.min(p.w, x1 - x0); x++) {
        const X = x0 + x, Y = y0 + y;
        if (X < 0 || Y < 0 || X >= s.w || Y >= s.h) continue;
        const i = (y * p.w + x) * 4, j = (Y * s.w + X) * 4;
        o[j] = t[i];
        o[j + 1] = t[i + 1];
        o[j + 2] = t[i + 2];
        o[j + 3] = t[i + 3]
      }
  }
  return any ? o : null
}
const psc = new Map(), pcan = s => {
  const k = s.at + ':' + s.p[0].o;
  if (!psc.has(k))
    psc.set(k, canvas(s, p => {
              try {
                const q = ps(s, p);
                if (!q) return null;
                const o = new Uint8Array(q.ix.length * 4);
                for (let i = 0; i < q.ix.length; i++) o.set(q.pal[q.ix[i]], i * 4);
                return o
              } catch (e) {
                return null
              }
            }));
  return psc.get(k)
};
// --- third pass: effects. The PS2 keeps them in 16 colours and in files with the same pictures in the
// same order, so a file is found by its list of picture sizes. ---
const tables = b => {
  const F = [];
  let o = -1;
  while ((o = b.indexOf('TEXH', o + 1)) >= 0) {
    if (o % 16 || b.readUInt16LE(o + 8) != 4) continue;
    const t = D.texh(b, o);
    F.push({o, t, sizes: t.map(s => s.w + 'x' + s.h).join()})
  }
  return F
};
const pf = new Map();
for (const f of tables(P)) (pf.get(f.sizes) || pf.set(f.sizes, []).get(f.sizes)).push(f);
const af = new Map();
for (const f of tables(A)) af.set(f.o, f);
// A piece in 16 colours, or in 256 with the same packing.
function piece16(at, p) {
  const b = at + p.o, small = nib(p.f, 4) == 1, n = p.w * p.h, bytes = small ? n / 2 : n, skip = small ? 64 : 1024;
  if (nib(p.f, 12) != 6 || nib(p.f, 16) != 6) return null;
  const pal =
      (small ? Array.from({length: 16}, (_, j) => [0, 1, 2, 3].map(e => P[b + 16 + j * 4 + e])) : D.ps2pal(P, b))
          .map(c => [c[0], c[1], c[2], Math.min(255, Math.round(c[3] * 255 / 128))]);
  const t = Buffer.concat([P.subarray(b, b + 16), P.subarray(b + 16 + skip, b + 16 + skip + bytes * 2 + 4096)]);
  t.writeUInt16LE(0, 2);
  const ix = D.ps2(t, 0, bytes).d, o = new Uint8Array(n * 4);
  for (let i = 0; i < n; i++) o.set(pal[small ? (i & 1 ? ix[i >> 1] >> 4 : ix[i >> 1] & 15) : ix[i]], i * 4);
  return o
}
const whole = new Map();
function wholePicture(f, i) {
  const k = f.o + ':' + i;
  if (!whole.has(k)) {
    const s = f.t[i];
    let c = null;
    try {
      c = s.p.every(p => nib(p.f, 12) == 6) ? canvas(s, p => piece16(f.o, p)) : null
    } catch (e) {
    }
    whole.set(k, c)
  }
  return whole.get(k)
}
// Palette and indexes when they are enough, which saves most of the space.
function compact(w, h, o) {
  const m = new Map(), pal = [], ix = new Uint8Array(w * h);
  for (let i = 0; i < w * h; i++) {
    const v = o.readUInt32LE(i * 4);
    let j = m.get(v);
    if (j === undefined) {
      if (pal.length == 256) return {w, h, rgba: o};
      m.set(v, j = pal.length);
      pal.push([o[i * 4], o[i * 4 + 1], o[i * 4 + 2], o[i * 4 + 3]])
    }
    ix[i] = j
  }
  while (pal.length < 256) pal.push([0, 0, 0, 0]);
  return { w, h, q: {ix, pal} }
}
// The PS2 pixels for one arcade piece of an effect.
function effect(s, p, raw) {
  const f = af.get(s.at);
  if (!f) return null;
  const i =
      f.t.findIndex(t => t.w == s.w && t.h == s.h && t.p.length == s.p.length && t.p.every((q, k) => q.o == s.p[k].o));
  if (i < 0) return null;
  const [x0, y0, x1, y1] = p.r.split(',').map(Number), W = Math.min(p.w, x1 - x0), H = Math.min(p.h, y1 - y0),
                     u = vq(raw, p, 2);
  let best = null;
  for (const g of pf.get(f.sizes) || []) {
    const k = wholePicture(g, i);
    if (!k) continue;
    let e = 0, n = 0;
    const o = Buffer.from(u);
    for (let y = 0; y < H; y++)
      for (let x = 0; x < W; x++) {
        const X = x0 + x, Y = y0 + y;
        if (X < 0 || Y < 0 || X >= s.w || Y >= s.h) continue;
        const c = (y * p.w + x) * 4, j = (Y * s.w + X) * 4, a = u[c + 3] / 255, b = k[j + 3] / 255;
        for (let q = 0; q < 3; q++) e += (u[c + q] * a - k[j + q] * b) ** 2;
        e += (u[c + 3] - k[j + 3]) ** 2;
        n += 4;
        for (let q = 0; q < 4; q++) o[c + q] = k[j + q]
      }
    if (n && (!best || e / n < best.e)) best = { e: e / n, o }
  }
  // Under 20 dB the PS2 changed the colours or the outline, or drew it again (Rei's after-images, at 10,
  // same poses and anchors).
  return best && db(best.e) >= 9 ? {t: compact(p.w, p.h, best.o), redrawn: db(best.e) < 20} : null
}
const bySize = new Map();
for (const L of pm.values())
  for (const s of L) {
    if (!s.p.some(p => nib(p.f, 12) == 6)) continue;
    const k = s.w + 'x' + s.h;
    (bySize.get(k) || bySize.set(k, []).get(k)).push(s)
  }
for (const [s, L] of left) {
  const C = bySize.get(s.w + 'x' + s.h) || [];
  for (const {p, raw, h} of L) {
    if (seen.has(h)) {
      st.dup++;
      continue
    }
    const [x0, y0, x1, y1] = p.r.split(',').map(Number), W = Math.min(p.w, x1 - x0), H = Math.min(p.h, y1 - y0);
    let best = null;
    const us = [2, 1, 0].map(f => vq(raw, p, f));
    for (const c of C) {
      const k = pcan(c);
      if (!k) continue;
      for (let f = 0; f < 3; f++) {
        const u = us[f];
        const sc = step => {
          let e = 0, n = 0;
          for (let y = step >> 1; y < H; y += step)
            for (let x = step >> 1; x < W; x += step) {
              const X = x0 + x, Y = y0 + y;
              if (X < 0 || Y < 0 || X >= s.w || Y >= s.h) continue;
              const i = (y * p.w + x) * 4, j = (Y * s.w + X) * 4, a = u[i + 3] / 255, b = k[j + 3] / 255;
              for (let q = 0; q < 3; q++) e += (u[i + q] * a - k[j + q] * b) ** 2;
              e += (u[i + 3] - k[j + 3]) ** 2;
              n += 4
            }
          return n ? e / n : 1e9
        };
        const q = sc(5);
        if (best && q > best[0] * 1.5 + 20) continue;
        const e = sc(1);
        if (!best || e < best[0]) best = [e, c, 2 - f, u]
      }
    }
    if (!best || db(best[0]) < 20) {
      const e = effect(s, p, raw);
      if (e) {
        seen.set(h, e.t);
        st[e.redrawn ? 'redrawn' : 'effects']++;
        continue
      }
    }
    if (!best) {
      st.noTwin++;
      const g = s.at < 0x2a8b800 ? 'CH' :
          s.at < 0x2f4f000       ? 'BG' :
          s.at < 0x41fa000       ? 'CP' :
          s.at < 0x4461000       ? 'BU' :
                                   'S2';
      miss[g] = (miss[g] || 0) + 1;
      continue
    }
    if (db(best[0]) < 20) {
      st.poor++;
      worst.push([s.at.toString(16), s.w + 'x' + s.h, db(best[0]).toFixed(1)]);
      continue
    }
    const k = pcan(best[1]), o = Buffer.from(best[3]);
    for (let y = 0; y < H; y++)
      for (let x = 0; x < W; x++) {
        const X = x0 + x, Y = y0 + y;
        if (X < 0 || Y < 0 || X >= s.w || Y >= s.h) continue;
        const j = (Y * s.w + X) * 4;
        for (let q = 0; q < 4; q++) o[(y * p.w + x) * 4 + q] = k[j + q]
      }
    seen.set(h, {w: p.w, h: p.h, rgba: o});
    st.retiled++
  }
}
// --- palettes: PS2 5-bit colours keyed by the 16 arcade ARGB4444 words they truncate to ---
// Rows of every shared palette in `b` stored in format `want`.
const rows = (b, want) => {
  const R = [];
  let o = -1;
  while ((o = b.indexOf('PALH', o + 1)) >= 0) {
    if (o % 16) continue;
    const sz = b.readUInt32LE(o + 4), n = b.readUInt32LE(o + 12);
    if (n > 4000 || sz > 1 << 20) continue;
    for (let i = 0; i < n; i++) {
      const z = o + b.readUInt32LE(o + 16 + 4 * i);
      if (z + 12 > b.length || b[z + 1] != want) continue;
      const c = b[z] * b.readUInt16LE(z + 2);
      for (let k = 0; k + 16 <= c; k += 16) {
        const r = [];
        for (let j = 0; j < 16; j++) r.push(b.readUInt16LE(z + 12 + 2 * (k + j)));
        R.push(r)
      }
    }
  }
  return R
};
const t4 = v => (v >> 11 & 15) << 8 | (v >> 6 & 15) << 4 | (v >> 1 & 15), pp = new Map();
for (const r of rows(P, 1)) {
  const k = r.map(t4).join();
  if (!pp.has(k)) pp.set(k, r)
}
const pals = new Map();
let pr = 0, pm2 = 0;
for (const r of rows(A, 2)) {
  pr++;
  const m = pp.get(r.map(v => v & 0xfff).join());
  if (!m) continue;
  pm2++;
  pals.set(r.join(), [r, m])
}
// --- write: 'HNKART1\0', counts, texture index, palette table, pixel data ---
const T = [...seen].sort((x, y) => x[0] < y[0] ? -1 : 1), hd = Buffer.alloc(16 + T.length * 24 + pals.size * 80);
hd.write('HNKART1\0', 0, 'latin1');
hd.writeUInt32LE(T.length, 8);
hd.writeUInt32LE(pals.size, 12);
let off = hd.length, o = 16;
const body = [];
for (const [h, t] of T) {
  hd.writeBigUInt64LE(h, o);
  hd.writeUInt16LE(t.w, o + 8);
  hd.writeUInt16LE(t.h, o + 10);
  hd.writeBigUInt64LE(BigInt(off), o + 16);
  o += 24;
  if (t.rgba) {
    hd.writeUInt32LE(1, o - 24 + 12);
    body.push(t.rgba);
    off += t.rgba.length;
    continue
  }
  const b = Buffer.alloc(1024 + t.w * t.h);
  t.q.pal.forEach((c, i) => b.set(c, i * 4));
  b.set(t.q.ix, 1024);
  body.push(b);
  off += b.length
}
const e5 = v => v << 3 | v >> 2;
for (const [r, m] of pals.values()) {
  for (let j = 0; j < 16; j++) {
    hd.writeUInt16LE(r[j], o + j * 2);
    const v = m[j];
    hd[o + 32 + j * 3] = e5(v >> 10 & 31);
    hd[o + 33 + j * 3] = e5(v >> 5 & 31);
    hd[o + 34 + j * 3] = e5(v & 31)
  }
  o += 80
}
fs.writeFileSync(out, Buffer.concat([hd, ...body]));
console.log(st, 'palette rows', pr, 'matched', pm2, 'unique', pals.size, 'MB', (off / 1e6).toFixed(1));
console.log('no twin by group', miss);
console.log('poor', worst.slice(0, 40).join(' '));
