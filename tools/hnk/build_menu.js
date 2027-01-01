// Menu artwork from the PS2 disc: pause menu, command lists and option screens.
// usage: node build_menu.js <out.pak> <disc.iso> [<english folder>]
// The folder holds the English patch as prepare_ps2.py unpacks it. It is laid over the Japanese disc in
// memory, which makes both languages available. A disc that is already patched works alone, in English.
const fs = require('fs'), D = require('./codecs.js');
const DATA = 1942589 * 2048, SIZE = 611346432;
const PAUSE = 0x754d000, OPTION = 0x5e3e000, RESULT = 0x5d30800, TITLE = 0x5ca3800, KEYS = 0x7546800,
      CITY = 0x4c16800;
// Ken, Raoh, Toki, Jagi, Shin, Rei, Juda, Souther, Mr. Heart, Mamiya
const COMMANDS =
    [0x42b000, 0xad4000, 0x10e7800, 0x1681000, 0x1bf3000, 0x2107000, 0x25ee800, 0x2bb8000, 0x3237000, 0x3693800];
const PORTRAITS = [
  0x4cde000, 0x4ceb000, 0x4d09800, 0x4d18000, 0x4d4f800, 0x4d27800, 0x4d5d800, 0x4d3f800, 0x4cf9000, 0x4d34000,
  0x4d6d000
];
// History album: artwork, its 80 full pictures (640x544, one file each), the kanji font (16x16, two bits
// a pixel, in Shift-JIS order), and in the program its 237 rows and four lists of captions.
const ALBUM = 0x5eca000, FONT = 0x73c3800, ROWS = 237;
const ALBUM_PICTURES = [
  0x649c800, 0x64da000, 0x6519000, 0x654d000, 0x658c000, 0x659f800, 0x65da000, 0x6608800, 0x6626800, 0x664c000,
  0x6678000, 0x66a8000, 0x66cd000, 0x66f5000, 0x670d000, 0x6743800, 0x677d000, 0x67a8800, 0x67d7000, 0x6806800,
  0x6838000, 0x685e800, 0x689f000, 0x68df800, 0x6921000, 0x694f800, 0x698e000, 0x69a7000, 0x69e4000, 0x6a26800,
  0x6a60000, 0x6a9f800, 0x6ae0000, 0x6b21800, 0x6b5f000, 0x6b75000, 0x6b9b800, 0x6bca000, 0x6bfc800, 0x6c2f000,
  0x6c61800, 0x6c92000, 0x6cc1800, 0x6cf5800, 0x6d10800, 0x6d3d800, 0x6d74000, 0x6da0000, 0x6dd2800, 0x6e05000,
  0x6e1f000, 0x6e4d800, 0x6e71800, 0x6e9e000, 0x6ed1000, 0x6efd000, 0x6f24800, 0x6f4c800, 0x6f65800, 0x6f8f000,
  0x6fcf800, 0x700e800, 0x703d800, 0x706e000, 0x70b1800, 0x70f2800, 0x711b000, 0x715e800, 0x719c800, 0x71dc800,
  0x720b000, 0x723e800, 0x726d000, 0x7299000, 0x72d9800, 0x7312800, 0x7326800, 0x734f000, 0x736f800, 0x7387000,
];
const JAPANESE_KEN = '01e0b86e';  // MD5 of the first command list, which tells the discs apart

function open({iso, english}) {
  const h = fs.openSync(iso, 'r'), P = Buffer.alloc(SIZE);
  for (let pos = 0; pos < SIZE;) {
    const n = fs.readSync(h, P, pos, Math.min(1 << 28, SIZE - pos), DATA + pos);
    if (!n) throw Error('short disc image');
    pos += n;
  }
  fs.closeSync(h);
  if (english) {
    const data = fs.readFileSync(english + '/data.bin');
    for (const [to, from, n] of JSON.parse(fs.readFileSync(english + '/data.json'))) data.copy(P, to, from, from + n);
  }
  return P;
}
// Shared palettes: 5-bit colours, entry 0 transparent.
function palettes(P, o) {
  const at = P.lastIndexOf('PALH', o);
  if (at < 0 || o - at > 0x8000) return [];
  const n = P.readUInt32LE(at + 12), start = i => at + P.readUInt32LE(at + 16 + 4 * i), R = [];
  for (let i = 0; i < n; i++) {
    const z = start(i) + 12,
          count = Math.min(256, ((i + 1 < n ? start(i + 1) : z + (R.length ? R[i - 1].length * 2 : 512)) - z) >> 1),
          r = [];
    for (let j = 0; j < count; j++) {
      const v = P.readUInt16LE(z + 2 * j);
      r.push([v >> 10 & 31, v >> 5 & 31, v & 31].map(e => Math.round(e * 255 / 31)).concat(j ? 255 : 0));
    }
    R.push(r);
  }
  return R;
}
function piece(P, o, p, shared) {
  const f = p.f, b = o + p.o, small = (f >> 4 & 15) === 1, own = (f >> 12 & 15) === 6, n = p.w * p.h,
        bytes = small ? n / 2 : n;
  const skip = own ? small ? 64 : 1024 : 0;
  let pal = shared, ix;
  if (own) {
    pal = small ? Array.from({length: 16}, (_, j) => [0, 1, 2, 3].map(e => P[b + 16 + j * 4 + e])) : D.ps2pal(P, b);
    pal = pal.map(c => [c[0], c[1], c[2], Math.min(255, c[3] * 2)]);
  }
  if ((f >> 16 & 15) === 6) {
    const t = Buffer.concat([P.subarray(b, b + 16), P.subarray(b + 16 + skip, b + 16 + skip + bytes * 2 + 4096)]);
    t.writeUInt16LE(0, 2);
    ix = D.ps2(t, 0, bytes).d;
  } else
    ix = P.subarray(b + 16 + skip);
  const c = Buffer.alloc(n * 4);
  for (let t = 0; t < n; t++) {
    const v = small ? t & 1 ? ix[t >> 1] >> 4 : ix[t >> 1] & 15 : ix[t];
    c.set(pal[v] || [0, 0, 0, 0], t * 4);
  }
  return c;
}
class Image {
  constructor(w, h) {
    this.w = w;
    this.h = h;
    this.d = Buffer.alloc(w * h * 4);
  }
  put(src, sw, sh, x0, y0) {
    for (let y = 0; y < sh; y++)
      for (let x = 0; x < sw; x++) {
        const X = x0 + x, Y = y0 + y, q = (y * sw + x) * 4;
        if (X >= 0 && Y >= 0 && X < this.w && Y < this.h && src[q + 3])
          src.copy(this.d, (Y * this.w + X) * 4, q, q + 4);
      }
  }
}
// A whole picture. Pieces are placed relative to the picture's own origin.
function picture(P, o, i, pal) {
  const s = D.texh(P, o)[i], im = new Image(s.w, s.h);
  for (const p of s.p) {
    const r = p.r.split(',').map(Number);
    im.put(piece(P, o, p, pal), p.w, p.h, r[0], r[1]);
  }
  return im;
}
// Pieces side by side, as the pause menu draws names.
function strip(P, o, i, pal) {
  const s = D.texh(P, o)[i], im = new Image(64 * s.p.length, 64);
  s.p.forEach((p, k) => im.put(piece(P, o, p, pal), p.w, p.h, 64 * k, 0));
  return im;
}
function commands(P, o) {
  const s = D.texh(P, o)[0], im = new Image(640, Math.floor(s.p.length / 5) * 128);
  s.p.forEach((p, i) => im.put(piece(P, o, p, null), p.w, p.h, i % 5 * 128, Math.floor(i / 5) * 128));
  return im;
}

// SLPM_666.60, found through the disc's root folder: the two discs keep it in different places.
function program({iso, english}) {
  if (english) return fs.readFileSync(english + '/program.elf');
  const h = fs.openSync(iso, 'r'), read = (at, n) => {
    const b = Buffer.alloc(n);
    fs.readSync(h, b, 0, n, at);
    return b;
  };
  const v = read(16 * 2048, 2048), root = read(v.readUInt32LE(158) * 2048, v.readUInt32LE(166));
  const at = root.indexOf('SLPM_666.60') - 33;
  if (at < 0) throw Error('no SLPM_666.60 on the disc');
  const b = read(root.readUInt32LE(at + 2) * 2048, root.readUInt32LE(at + 10));
  fs.closeSync(h);
  return b;
}
class Album {
  constructor(P, disc) {
    this.P = P;
    this.pal = palettes(P, ALBUM);
    this.exe = program(disc);
  }
  // Palette for each picture that has none of its own, as PS2 0x2a8df0 and its data give them.
  bank(i) {
    const at = [
      [5, 5, 5], [7, 7, 5], [16, 16, 9], [57, 57, 6], [58, 58, 7], [148, 157, 1], [159, 159, 8], [160, 160, 2],
      [163, 163, 9], [164, 178, 3], [179, 179, 10], [1, 1, 13], [145, 146, 14], [147, 147, 1], [161, 162, 12],
      [6, 8, 5], [3, 4, 15], [9, 9, 15], [56, 56, 11]
    ].find(([a, z]) => i >= a && i <= z);
    return this.pal[at ? at[2] : 0] || [];
  }
  // The translation keeps its longer texts in a part of its own.
  at(va) {
    const e = this.exe, first = e.readUInt32LE(28);
    for (let i = 0; i < e.readUInt16LE(44); i++) {
      const [type, from, to, , size] = [0, 1, 2, 3, 4].map(k => e.readUInt32LE(first + 32 * i + 4 * k));
      if (type === 1 && va >= to && va < to + size) return from + va - to;
    }
    throw Error('text outside the program: ' + va.toString(16));
  }
  bytes(va, n) {
    if (!va) return Buffer.alloc(0);
    const o = this.at(va), z = this.exe.indexOf(0, o);
    return this.exe.subarray(o, Math.min(z, o + n));
  }
  pointer(va) { return this.exe.readUInt32LE(this.at(va)); }
  row(i) {
    const o = 0x2e71d0 + 100 * i;
    return {
      head: [0, 1, 2, 3].map(k => this.exe[o - 0x100000 + 0x80 + k]),
      text: [this.bytes(o + 4, 48), this.bytes(o + 52, 48)]
    };
  }
  caption(i) {
    return [this.bytes(this.pointer(0x2ecfb0 + 4 * i), 160), this.bytes(this.pointer(0x2ece70 + 4 * i), 160)];
  }
  // A line of English in the same font's full-width letters, closed up to their own widths.
  latin(b) {
    const signs = {
      '\'': 0x8166,
      '"': 0x8168,
      ',': 0x8143,
      '.': 0x8144,
      '!': 0x8149,
      '?': 0x8148,
      ':': 0x8146,
      '-': 0x817c,
      '(': 0x8169,
      ')': 0x816a,
      '/': 0x815e,
      '%': 0x8193,
      '&': 0x8195,
      '~': 0x8160
    };
    const code = c => c >= '0' && c <= '9' ? 0x824f + c.charCodeAt(0) - 48 :
        c >= 'A' && c <= 'Z'               ? 0x8260 + c.charCodeAt(0) - 65 :
        c >= 'a' && c <= 'z'               ? 0x8281 + c.charCodeAt(0) - 97 :
                                             signs[c];
    const cut = [];
    let x = 0;
    for (const ch of b.toString('latin1')) {
      const s = code(ch);
      if (!s) {
        x += 6;
        continue;
      }
      const g = this.line(Buffer.from([s >> 8, s & 255]));
      let from = 16, to = 0;
      for (let p = 0; p < 256; p++)
        if (g.d[p * 4 + 3]) {
          from = Math.min(from, p & 15);
          to = Math.max(to, (p & 15) + 1);
        }
      cut.push([g, from, to, x]);
      x += to - from + 2;
    }
    const im = new Image(Math.max(16, x), 16);
    for (const [g, from, to, at] of cut)
      for (let y = 0; y < 16; y++)
        for (let k = from; k < to; k++)
          g.d.copy(im.d, (y * im.w + at + k - from) * 4, (y * 16 + k) * 4, (y * 16 + k) * 4 + 4);
    return im;
  }
  // A line of Japanese as a picture.
  line(b) {
    const n = b.length >> 1, im = new Image(Math.max(16, 16 * n), 16);
    for (let k = 0; k < n; k++) {
      const a = b[2 * k], t = b[2 * k + 1],
            g = FONT + 64 * ((a < 160 ? (a - 129) * 188 : (a - 224) * 188 + 5828) + (t < 127 ? t - 64 : t - 65));
      for (let p = 0; p < 256; p++)
        im.d.set(
            [255, 255, 255, (this.P[g + (p >> 2)] >> (p & 3) * 2 & 3) * 85], ((p >> 4) * im.w + 16 * k + (p & 15)) * 4);
    }
    return im;
  }
}
const [, , out, iso, english] = process.argv;
const discs = english ? [{iso}, {iso, english}] : [{iso}];
const textures = [], sprites = [];
let city;
const key = (set, pic, pal, language) => (set << 24 | language << 20 | pal << 8 | pic) >>> 0;
class Atlas {
  constructor() {
    this.im = new Image(1024, 1024);
    this.x = this.y = this.row = 0;
    this.id = textures.length;
    textures.push(this.im);
  }
  add(im, k) {
    if (this.x + im.w > 1024) {
      this.x = 0;
      this.y += this.row + 2;
      this.row = 0;
    }
    if (this.y + im.h > 1024) throw Error('atlas full');
    this.im.put(im.d, im.w, im.h, this.x, this.y);
    sprites.push([k, this.id, this.x, this.y, im.w, im.h]);
    this.x += im.w + 2;
    this.row = Math.max(this.row, im.h);
  }
}
// Atlases opened as they are needed.
class Shelves {
  add(im, k) {
    try {
      this.a ??= new Atlas();
      this.a.add(im, k);
    } catch {
      this.a = new Atlas();
      this.a.add(im, k);
    }
  }
}
// A word of the first page at the size of the pages' headings, with their red edge.
function heading(from) {
  const w = Math.round(from.w * 1.55), h = 40, body = new Image(w + 4, h + 4), im = new Image(w + 4, h + 4);
  for (let y = 0; y < h; y++)
    for (let x = 0; x < w; x++) {
      const u = (x + 0.5) * from.w / w - 0.5, v = (y + 0.5) * from.h / h - 0.5, sum = [0, 0, 0, 0];
      for (const [i, j] of [[0, 0], [1, 0], [0, 1], [1, 1]]) {
        const X = Math.floor(u) + i, Y = Math.floor(v) + j;
        if (X < 0 || Y < 0 || X >= from.w || Y >= from.h) continue;
        const a = u - Math.floor(u), b = v - Math.floor(v), t = (i ? a : 1 - a) * (j ? b : 1 - b), q = (Y * from.w + X) * 4;
        if (from.d[q + 3]) [0, 1, 2].forEach(k => sum[k] += t * from.d[q + k]), sum[3] += t;
      }
      const c = [0, 1, 2].map(k => Math.round(sum[k] / (sum[3] || 1)));
      if (sum[3] > 0.5 && c[0] + c[1] + c[2] > 150) body.d.set([...c, 255], ((y + 2) * body.w + x + 2) * 4);
    }
  for (let y = 0; y < im.h; y++)
    for (let x = 0; x < im.w; x++)
      for (let j = -2; j <= 2; j++)
        for (let i = -2; i <= 2; i++) {
          const X = x + i, Y = y + j;
          if (i * i + j * j <= 5 && X >= 0 && Y >= 0 && X < im.w && Y < im.h && body.d[(Y * im.w + X) * 4 + 3])
            im.d.set([190, 24, 16, 255], (y * im.w + x) * 4);
        }
  im.put(body.d, im.w, im.h, 0, 0);
  return im;
}
// The Option pages have no K of this size: the stem of an L with the right half of an X against it.
function tallK(P, pal) {
  // Where the right arms of the X begin, row by row. Between them they meet the stem.
  const ARMS = [36, 36, 36, 35, 34, 34, 33, 32, 31, 31, 31, 31, 31, 31, 31, 31, 31, 32, 33, 34, 35, 35, 36, 37];
  const L = picture(P, OPTION, 15, pal), X = picture(P, OPTION, 19, pal), im = new Image(24, 24);
  const put = (from, u, v, x, y) => from.d.copy(im.d, (y * im.w + x) * 4, (v * from.w + u) * 4, (v * from.w + u) * 4 + 4);
  ARMS.forEach((first, y) => {
    for (let x = 0; x < 7; x++) put(L, 90 + x, y < 23 ? Math.min(y, 16) : 23, x, y);
    for (let u = first; u < 45; u++) put(X, u, y, u - 24, y);
    if (y > 8 && y < 16) put(L, 95, y, 6, y);
    if (y === 8 || y === 16) put(L, 90, y, 7, y);
  });
  return im;
}
const silverOf = pal => pal.map(([r, g, b, a]) => {
  const l = 0.3 * r + 0.59 * g + 0.11 * b, v = l < 70 ? l * 0.4 : 120 + l * 0.55;
  return [v * 0.94, v * 0.97, v].map(Math.round).concat(a);
});
// The small letters of the Option values, cut from its words. The rest are drawn to match: strokes
// three wide in the same shading, a lighter edge on the left, a darker one on the right and below.
function smallLetters(P, pal) {
  const R = [], cut = (ch, i, a, z) => {
    const from = picture(P, OPTION, i, pal), im = new Image(z - a, 16);
    for (let y = 0; y < 16; y++)
      from.d.copy(im.d, y * im.w * 4, (y * from.w + a) * 4, (y * from.w + z) * 4);
    R.push([ch, im]);
  };
  for (const [ch, i, a, z] of [
         ['B', 20, 21, 31], ['E', 20, 33, 41], ['G', 20, 43, 53], ['I', 20, 55, 60], ['N', 20, 62, 72],
         ['R', 20, 96, 106], ['A', 21, 50, 61], ['S', 21, 63, 72], ['Y', 21, 74, 87], ['O', 22, 39, 49],
         ['M', 22, 63, 78], ['L', 22, 93, 101], ['H', 23, 40, 50], ['D', 23, 77, 87], ['T', 36, 40, 51],
         ['F', 43, 20, 28]
       ])
    cut(ch, i, a, z);
  for (let n = 0; n < 10; n++) {
    const from = picture(P, OPTION, 46 + n, pal);
    let a = 16, z = 0;
    for (let q = 0; q < 256; q++)
      if (from.d[q * 4 + 3]) a = Math.min(a, q & 15), z = Math.max(z, (q & 15) + 1);
    cut(String(n), 46 + n, a, z);
  }
  const O = '########', U = '###..###', L = '###.....', J = '.....###';
  const shapes = {
    C: [3, O, 2, U, 4, L, 2, U, 3, O], J: [9, J, 2, U, 3, O], P: [3, O, 3, U, 3, O, 5, L], U: [11, U, 3, O],
    Q: [3, O, 8, U, 2, O, 1, J], K: [4, U, 1, '###.###.', 1, '######..', 2, '#####...', 1, '######..', 1, '###.###.', 4, U],
    V: [9, U, 2, '.######.', 3, '..####..'], W: [8, '###..###..###', 4, '#############', 2, '.#####.#####.'],
    X: [4, U, 2, '.######.', 2, '..####..', 2, '.######.', 4, U],
    Z: [3, O, 2, '....####', 2, '...####.', 2, '.####...', 2, '####....', 3, O],
    '%': [4, '##...##', 2, '....##.', 2, '...##..', 2, '..##...', 4, '##...##'], '-': [6, '......', 3, '######', 5, '......'],
    '/': [3, '....###', 4, '...###.', 4, '.###...', 3, '###....'],
    '!': [9, '###', 2, '...', 3, '###'], '.': [11, '...', 3, '###'], "'": [5, '###', 9, '...'],
    '(': [2, '..###', 2, '.###.', 6, '###..', 2, '.###.', 2, '..###'],
    ')': [2, '###..', 2, '.###.', 6, '..###', 2, '.###.', 2, '###..']
  };
  const shade = [
    0x5a8c8c, 0x5f9494, 0x639c9c, 0x73a9a5, 0x84b9b5, 0x94c5c5, 0xa0d0cd, 0xb5ded6, 0xc5e6e6, 0xd8eeee, 0xe8f4f4, 0xf7fbfb,
    0xffffff, 0xffffff
  ];
  for (const [ch, runs] of Object.entries(shapes)) {
    const rows = [];
    for (let i = 0; i < runs.length; i += 2)
      for (let n = 0; n < runs[i]; n++) rows.push(runs[i + 1]);
    const w = rows[0].length, im = new Image(w + 2, 16), on = (x, y) => rows[y]?.[x] === '#',
          put = (x, y, v) => im.d.set([v >> 16, v >> 8 & 255, v & 255, 255], (y * im.w + x) * 4);
    for (let y = 0; y < 15; y++)
      for (let x = -1; x <= w; x++)
        if (on(x, y)) put(x + 1, y + 1, shade[y]);
        else if (on(x + 1, y)) put(x + 1, y + 1, 0x4a6b6b);
        else if (on(x - 1, y) || on(x, y - 1) || on(x - 1, y - 1)) put(x + 1, y + 1, 0x293a3a);
    R.push([ch, im]);
  }
  return R;
}
// A gamepad button, 24x24 like the disc's: a dark round one with a coloured letter, or a light plate.
function button(name, colour) {
  const FONT = {
    A: [14, 17, 17, 31, 17, 17, 17], B: [30, 17, 17, 30, 17, 17, 30], L: [16, 16, 16, 16, 16, 16, 31],
    R: [30, 17, 17, 30, 20, 18, 17], T: [31, 4, 4, 4, 4, 4, 4], X: [17, 17, 10, 4, 10, 17, 17],
    Y: [17, 17, 10, 4, 4, 4, 4], Z: [31, 1, 2, 4, 8, 16, 31]
  };
  const im = new Image(24, 24), at = (x, y, v) => im.d.set([v >> 16 & 255, v >> 8 & 255, v & 255, 255], (y * 24 + x) * 4);
  const grey = v => Math.max(0, Math.min(255, Math.round(v))) * 0x10101;
  for (let y = 0; y < 24; y++)
    for (let x = 0; x < 24; x++)
      if (colour) {
        const d = Math.hypot(x - 9.5, y - 9.5);
        if (d < 10) at(x, y, d > 9 ? 0x101010 : d > 7.6 ? grey(190 - 7 * y) : grey(74 - 2 * y));
      } else if (y >= 4 && y < 17 && x < 20 && !((x === 0 || x === 19) && (y === 4 || y === 16)))
        at(x, y, y === 16 || x === 19 ? 0x606468 : y === 4 || x === 0 ? 0xffffff : grey(232 - 2 * y));
  const LARGE = {
    A: [28, 28, 54, 54, 99, 99, 127, 127, 99, 99], B: [126, 127, 99, 99, 126, 126, 99, 99, 127, 126],
    X: [99, 99, 54, 28, 28, 28, 28, 54, 99, 99], Y: [99, 99, 54, 54, 28, 28, 28, 28, 28, 28]
  };
  if (colour) {
    LARGE[name].forEach((bits, y) => {
      for (let x = 0; x < 7; x++)
        if (bits >> (6 - x) & 1) at(6 + x, 5 + y, colour);
    });
    return im;
  }
  const left = Math.floor((20 - (6 * name.length - 1)) / 2), top = 7;
  [...name].forEach((ch, n) => FONT[ch].forEach((bits, y) => {
    for (let x = 0; x < 5; x++)
      if (bits >> (4 - x) & 1) at(left + 6 * n + x, top + y, 0x101418);
  }));
  return im;
}
const crc = b => require('crypto').createHash('md5').update(b).digest('hex').slice(0, 8);
let first = true, drawn = new Map();
const rows = [];
for (const disc of discs) {
  const P = open(disc), pp = palettes(P, PAUSE), po = palettes(P, OPTION);
  const lists = COMMANDS.map(o => commands(P, o)), language = crc(lists[0].d) === JAPANESE_KEN ? 0 : 1;
  if (first) {
    const a = new Atlas();
    for (let i = 21; i <= 41; i++) a.add(picture(P, PAUSE, i, pp[0]), key(0, i, 0, 0));
    for (let i = 43; i <= 57; i++) a.add(strip(P, PAUSE, i, pp[0]), key(0, i, 0, 0));
    // A silver twin of the "selected" palette, for people who find the PS2's dark red hard to read.
    const silver = pal => pal.map(([r, g, b, a]) => {
      const l = 0.3 * r + 0.59 * g + 0.11 * b, v = l < 70 ? l * 0.4 : 120 + l * 0.55;
      return [v * 0.94, v * 0.97, v].map(Math.round).concat(a);
    });
    po[40] = silver(po[9]);
    const b = new Shelves(),
          opt = (i, ...pals) => pals.forEach(q => b.add(picture(P, OPTION, i, po[q]), key(1, i, q, 0)));
    opt(1, 1);
    opt(3, 2);
    opt(12, 7);
    for (const i of [13, 38, 56, 86]) opt(i, 8);
    for (let i = 4; i <= 10; i++) opt(i, 3, 4);
    opt(11, 5, 6);
    b.add(picture(P, RESULT, 52, palettes(P, RESULT)[5]), key(1, 201, 0, 0));  // a font, 26x26 cells from space
    // "EXTRA", for the settings only this port has, in letters from EXIT and RANKING.
    for (const pal of [3, 4]) {
      const exit = picture(P, OPTION, 10, po[pal]), rank = picture(P, OPTION, 6, po[pal]), im = new Image(106, 26);
      let x = 0;
      for (const [from, a, z] of [[exit, 5, 43], [exit, 53, 75], [rank, 5, 50]]) {
        if (from === rank) x -= 5;  // tuck the A under the T
        for (let y = 0; y < 26; y++)
          for (let k = a; k < z; k++)
            if (from.d[(y * from.w + k) * 4 + 3])
              from.d.copy(im.d, (y * 106 + x + k - a) * 4, (y * from.w + k) * 4, (y * from.w + k) * 4 + 4);
        x += z - a;
      }
      b.add(im, key(1, 200, pal, 0));
      if (pal === 3) b.add(heading(im), key(1, 200, 8, 0));
    }
    // "VS ONLINE", in letters from GAME OPTION, SAVE/LOAD and DISPLAY SETTINGS: picture, first and last
    // column, or a gap. The foot of the A before the V is left out.
    {
      const parts = [[9, 42, 63, true], [9, 0, 24], [0, 0, 9], [4, 98, 123], [4, 198, 220], [9, 91, 109], [7, 29, 38], [4, 198, 220], [4, 70, 90]];
      const im = new Image(parts.reduce((n, [, a, z]) => n + z - a, 0), 26);
      let x = 0;
      for (const [i, a, z, slants] of parts) {
        const from = i && picture(P, OPTION, i, po[3]);
        for (let y = 0; from && y < 26; y++) {
          const skip = slants ? Math.max(0, y - 10) >> 1 : 0;
          from.d.copy(im.d, (y * im.w + x + skip) * 4, (y * from.w + a + skip) * 4, (y * from.w + z) * 4);
        }
        x += z - a;
      }
      b.add(heading(im), key(1, 215, 8, 0));
    }
    for (const i of [14, 15, 16, 17, 18, 19, 87, 88, 89, 90, 91, 92]) opt(i, 9, 10, 40);
    // Lines the PS2 never had, spelled in the letters of the ones it has: picture, first and last column.
    const LETTERS = {
      A: [14, 23, 45], C: [17, 120, 141], D: [18, 1, 22], E: [18, 23, 43], F: [18, 44, 63], G: [14, 1, 22],
      I: [15, 24, 31], L: [15, 90, 110], M: [14, 46, 68], N: [16, 124, 145], O: [17, 34, 55], P: [16, 70, 91],
      R: [92, 23, 44], S: [89, 1, 22], T: [15, 1, 22], W: [16, 1, 24], U: [18, 87, 108], Y: [91, 67, 88],
      B: [90, 1, 22], H: [41, 164, 185], K: ['K', 0, 21], V: [88, 1, 22], X: [19, 22, 45]
    };
    const spell = (word, pal) => {
      const parts = [...word].map(ch => LETTERS[ch]), wide = p => p ? p[2] - p[1] + 1 : 13;
      const im = new Image(parts.reduce((n, p) => n + wide(p), 1), 24);
      let x = 1;
      for (const p of parts) {
        if (p) {
          const from = p[0] === 'K' ? tallK(P, po[pal]) : picture(P, OPTION, p[0], po[pal]);
          for (let y = 0; y < 24; y++)
            for (let k = p[1]; k < p[2]; k++) {
              // The H stands a row low, its foot cut off: up, and the row missing made up in its legs.
              const at = ((p[0] === 41 && y < 8 ? y + 1 : y) * from.w + k) * 4;
              from.d.copy(im.d, (y * im.w + x + k - p[1]) * 4, at, at + 4);
            }
        }
        x += wide(p);
      }
      return im;
    };
    ['FILTER', 'SCREEN MODE', 'WIDESCREEN', 'GAME SPEED', 'LANGUAGE', 'KENOH', 'SONG MIXES', 'CLEAR TEXT', 'HISTORY',
     'BALANCE'].forEach((word, i) => {
      for (const pal of [9, 10, 40]) b.add(spell(word, pal), key(1, 203 + i, pal, 0));
    });
    ['HOST A GAME', 'TYPE A CODE', 'START', 'COPY CODE', 'NAME', 'DEV MENU', 'STRETCH', 'MUSIC', 'ARTWORK'].forEach((word, i) => {
      for (const pal of [9, 10, 40]) b.add(spell(word, pal), key(1, 216 + i, pal, 0));
    });
    smallLetters(P, po[11]).forEach(([ch, im]) => b.add(im, key(11, ch.charCodeAt(0), 0, 0)));
    for (let i = 20; i <= 37; i++) opt(i, 11);
    for (let i = 42; i <= 55; i++) opt(i, 11);
    for (let i = 113; i <= 122; i++) opt(i, 12);
    city = picture(P, CITY, 2, []);
    for (const [i, pal] of [[0, 0], [2, 1]]) {
      const im = picture(P, OPTION, i, po[pal]);
      textures.push(im);
      sprites.push([key(1, i, pal, 0), textures.length - 1, 0, 0, im.w, im.h]);
    }
    // KEY CONFIG, a sheet of its own (PS2 file 30310), as set 10.
    const pk = palettes(P, KEYS), k = new Shelves();
    pk[40] = silver(pk[2]);
    const keys = (i, ...pals) => pals.forEach(q => k.add(picture(P, KEYS, i, pk[q]), key(10, i, q, 0)));
    keys(0, 0);
    keys(1, 1);
    for (let i = 2; i <= 16; i++) keys(i, 2, 3, 40);
    for (let i = 17; i <= 24; i++) keys(i, 4);
    keys(25, 5);
    keys(26, 5);
    keys(27, 6);
    keys(28, 7);
    keys(29, 7);
    // Lines the PS2 never had, in the letters of the ones it has: picture, first and last column. The
    // W is an M upside down.
    const CUTS = {
      A: [14, 2, 19], C: [12, 39, 56], D: [15, 2, 19], E: [16, 2, 18], F: [15, 40, 57], G: [14, 99, 116],
      H: [3, 2, 18], I: [16, 37, 42], L: [15, 96, 112], M: [12, 65, 84], N: [14, 21, 39], O: [7, 39, 57],
      P: [2, 2, 18], R: [12, 2, 18], S: [6, 1, 17], T: [15, 114, 130], U: [15, 76, 94], W: [12, 65, 84],
      Y: [12, 165, 182]
    };
    ['TYPE', 'UP', 'DOWN', 'LEFT', 'RIGHT', 'START', 'SELECT', 'SET UP'].forEach((word, n) => {
      for (const pal of [2, 3, 40]) {
        const im = new Image([...word].reduce((w, ch) => w + (CUTS[ch] ? CUTS[ch][2] - CUTS[ch][1] + 2 : 8), 4), 20);
        let x = 2;
        for (const ch of word) {
          if (!CUTS[ch]) {
            x += 8;
            continue;
          }
          const [i, a, z] = CUTS[ch], from = picture(P, KEYS, i, pk[pal]);
          for (let y = 0; y < 20; y++)
            for (let q = a; q < z; q++) {
              const at = ((ch === 'W' ? 18 - y : y) * from.w + q) * 4;
              if (ch !== 'W' || y < 19) from.d.copy(im.d, (y * im.w + x + q - a) * 4, at, at + 4);
            }
          x += z - a + 2;
        }
        k.add(im, key(10, 60 + n, pal, 0));
      }
    });
    // Buttons of the gamepads the PS2 never knew, in the order of the disc's own: left, top, bottom,
    // right, then the shoulders. 40 on for Xbox, 48 on for Switch.
    const pads = [
      [40, ['X', 'Y', 'A', 'B', 'RB', 'RT', 'LB', 'LT'], [0x4aa0ff, 0xffd23c, 0x5fd35a, 0xff5a4a]],
      [48, ['Y', 'X', 'B', 'A', 'R', 'ZR', 'L', 'ZL'], [0xf0f0f0, 0xf0f0f0, 0xf0f0f0, 0xf0f0f0]]
    ];
    for (const [start, names, colours] of pads)
      names.forEach((name, i) => k.add(button(name, i < 4 ? colours[i] : null), key(10, start + i, 0, 0)));
    // Ranking and Survival result pictures. Numbers are the PS2 texture numbers in set 3; 100 on are
    // the fighters' portraits in roster order, 110 is Ken-Oh.
    const pr = palettes(P, RESULT), r = new Shelves();
    const rank = (pal, ...pics) => pics.forEach(i => r.add(picture(P, RESULT, i, pr[pal]), key(3, i, 0, 0)));
    rank(5, 1, 3, 55);
    rank(11, 46, 54, 47, 58, 45);
    rank(0, 44, 52, 4);
    rank(1, 51);
    rank(6, 48);
    rank(8, 27, 28, 29, 30, 5, 6, 7, 8, 19, 20, 21, 22, 23, 24);
    for (let i = 34; i <= 43; i++) rank(2, i);
    for (let i = 9; i <= 18; i++) rank(4, i);
    const shelves = new Shelves();
    PORTRAITS.forEach((o, i) => shelves.add(picture(P, o, 0, palettes(P, o)[0] || []), key(3, 100 + i, 0, 0)));
    first = false;
  }
  const songs = new Atlas();
  // The album. The translation adds only what it changes.
  const album = new Album(P, disc), art = new Shelves(), print = new Shelves();
  const once = (im, set, number) => {
    const same = crc(im.d), id = set << 8 | number;
    if (drawn.get(id) === same) return;
    if (!drawn.has(id)) drawn.set(id, same);
    art.add(im, key(set, number, 0, language));
  };
  for (let i = 0; i <= 181; i++) once(picture(P, ALBUM, i, album.bank(i)), 4, i);
  ALBUM_PICTURES.forEach((o, i) => once(picture(P, o, 0, []), 5, i));
  if (language === 0) {
    for (let i = 0; i < ROWS; i++)
      album.row(i).text.forEach((b, k) => {
        if (b.length) print.add(album.line(b), key(6 + k, i & 255, 0, 0));
      });
    for (let i = 0; i < 80; i++)
      album.caption(i).forEach((b, k) => {
        if (b.length) print.add(album.line(b), key(8 + k, i, 0, 0));
      });
    print.add(album.line(album.bytes(0x2fb300, 160)), key(8, 100, 0, 0));
  } else {
    for (let i = 0; i < ROWS; i++)
      album.row(i).text.forEach((b, k) => {
        if (b.length) print.add(album.latin(b), key(6 + k, i, 0, 1));
      });
    for (let i = 0; i < 80; i++)
      album.caption(i).forEach((b, k) => {
        if (b.length) print.add(album.latin(b), key(8 + k, i, 0, 1));
      });
    ['Move', 'Text on/off', 'Out', 'In', 'Back'].forEach(
        (t, i) => print.add(album.latin(Buffer.from(t)), key(8, 101 + i, 0, 1)));
  }
  if (!rows.length)
    for (let i = 0; i < ROWS; i++) rows.push(album.row(i).head);
  songs.add(picture(P, TITLE, 28, palettes(P, TITLE).find(p => p.length === 16)), key(1, 202, 0, language));
  for (let i = 93; i <= 123; i++) songs.add(picture(P, OPTION, i, po[12]), key(1, i, 12, language + 1));
  lists.forEach((im, i) => {
    textures.push(im);
    sprites.push([key(2, i, 0, language), textures.length - 1, 0, 0, im.w, im.h]);
  });
}
// What is beside the Option pages in 16:9: two strips of the PS2's ruined city, in the brown of the
// sky that Option has behind it, and darker towards the ground. A fine line closes them.
function besideOption(city, from, lines) {
  const SKY = [93, 62.5, 39], TOP = 64, BOTTOM = 420, WIDE = 107, LINE = [0, 1.25, 0.4];
  const im = new Image(WIDE, BOTTOM - TOP);
  const bright = (x, y) => {
    const q = (y * city.w + x) * 4;
    return city.d[q + 3] ? 0.299 * city.d[q] + 0.587 * city.d[q + 1] + 0.114 * city.d[q + 2] : 7;
  };
  const sky = [];
  for (let y = 73; y < 162; y++)
    for (let x = 6; x < WIDE - 6; x++) sky.push(bright(from + x, y));
  const usual = sky.sort((a, b) => a - b)[sky.length >> 1];
  const fall = y => y < 191 ? 1 : y < 231 ? 1 - 0.18 * (y - 191) / 40 : 0.82 - 0.14 * (y - 231) / 189;
  for (let y = TOP; y < BOTTOM; y++)
    for (let x = 0; x < WIDE; x++) {
      const line = lines === 'right' ? WIDE - 1 - x : x;
      let v = bright(from + x, y) / usual;
      v = v > 1 ? 1 + (v - 1) * 0.28 : v;
      v = (line < LINE.length ? LINE[line] : v) * fall(y);
      im.d.set(SKY.map(c => Math.min(255, Math.round(c * v))).concat(255), ((y - TOP) * WIDE + x) * 4);
    }
  return im;
}
const sides = new Atlas();
sides.add(besideOption(city, 200, 'right'), key(1, 225, 0, 0));
sides.add(besideOption(city, 420, 'left'), key(1, 226, 0, 0));
// "HNKMENU2", counts, sprite records of 16 bytes, texture records of 8 bytes, then pixels. A texture
// of 256 colours or fewer is stored as a palette and one byte a pixel, marked by the top bit of its height.
function pack(t) {
  const seen = new Map(), pal = Buffer.alloc(1024), ix = Buffer.alloc(t.w * t.h);
  for (let i = 0; i < ix.length; i++) {
    const v = t.d[i * 4 + 3] ? t.d.readUInt32LE(i * 4) : 0;
    let k = seen.get(v);
    if (k === undefined) {
      if (seen.size === 256) return null;
      seen.set(v, k = seen.size);
      pal.writeUInt32LE(v, k * 4);
    }
    ix[i] = k;
  }
  return Buffer.concat([pal, ix]);
}
const head = Buffer.alloc(16 + sprites.length * 16 + textures.length * 8);
head.write('HNKMENU2');
head.writeUInt32LE(sprites.length, 8);
head.writeUInt32LE(textures.length, 12);
sprites.forEach((s, i) => {
  head.writeUInt32LE(s[0], 16 + 16 * i);
  for (let j = 1; j < 6; j++) head.writeUInt16LE(s[j], 18 + 16 * i + 2 * j);
});
let at = head.length;
const bodies = textures.map((t, i) => {
  const p = 16 + sprites.length * 16 + i * 8, small = pack(t), body = small || t.d;
  head.writeUInt16LE(t.w, p);
  head.writeUInt16LE(t.h | (small ? 0x8000 : 0), p + 2);
  head.writeUInt32LE(at, p + 4);
  at += body.length;
  return body;
});
fs.writeFileSync(out, Buffer.concat([head, ...bodies]));
console.log(`${sprites.length} menu pictures, ${textures.length} textures, ${(at / 1048576).toFixed(1)} MB`);
// Rows of the album: kind, number, chapter, portrait.
fs.writeFileSync(
    require('path').join(require('path').dirname(out), 'album.txt'), rows.map(r => r.join(' ')).join('\n') + '\n');
