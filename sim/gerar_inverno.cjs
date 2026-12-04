// Gera faces/inverno.json: noite de Natal em tela cheia, desenhada numa grade lógica de 80x80 (cada ponto = 3x3 px).
// A cena parada é fatiada em sprites de até 32x32 (céu e chão liso ficam por conta dos retângulos); as luzes da árvore
// e a fumaça são quadros; a neve cai em 6 camadas com "motion", só abaixo da hora (formato 2, firmware 1.26.0+).
// Uso: node sim/gerar_inverno.cjs   (depois sh sim/build.sh para a prévia faces/inverno.png e o catálogo)
const fs = require('fs');
const N = 80, S = 3;
const PAL = { // cena: até 15 cores por sprite
  k: '#0a0f24', d: '#12302f', g: '#1d5546', G: '#2e7d5b', f: '#1b2b4d', h: '#34497f', H: '#5168a3',
  s: '#8da0cf', n: '#c4d2ee', w: '#eef3ff', b: '#4a2a21', B: '#7b4a30', r: '#b8383c', y: '#ffd36b', o: '#f08a3c',
};
const SKY = (() => { const a = [0x0b, 0x11, 0x2e], b = [0x27, 0x3a, 0x6c], rows = [0, 9, 17, 24, 30, 35, 40, 44, 48], o = []; rows.forEach((r, i) => { const t = Math.pow(i / (rows.length - 1), 1.3); o.push([r, '#' + a.map((v, k) => Math.round(v + (b[k] - v) * t).toString(16).padStart(2, '0')).join('')]); }); return o; })();
const cv = Array.from({ length: N }, () => Array(N).fill(null));
const P = (x, y, c) => { x = Math.round(x); y = Math.round(y); if (x >= 0 && y >= 0 && x < N && y < N && c) cv[y][x] = c; };
const R = (x, y, w, h, c) => { for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) P(x + i, y + j, c); };
const H = (x0, x1, y, c) => { for (let x = x0; x <= x1; x++) P(x, y, c); };
const get = (x, y) => (y >= 0 && y < N && x >= 0 && x < N ? cv[y][x] : null);
let groundTop = 60;

// ---------- elementos ----------
function hills(base, amp, f1, f2, ph, lit, shade, rows) {
  for (let x = 0; x < N; x++) {
    const t = Math.round(base - amp * (0.6 * Math.sin(x * f1 + ph) + 0.4 * Math.sin(x * f2 + ph * 2)));
    for (let y = t; y < rows; y++) P(x, y, y - t < 2 ? lit : shade);
  }
}
function farForest(bottom, col, seed) {
  let r = seed;
  const rnd = () => (r = (r * 1103515245 + 12345) & 0x7fffffff) / 0x7fffffff;
  for (let x = -2; x < N + 2; x += 2 + (rnd() * 2 | 0)) {
    const h = 4 + (rnd() * 5 | 0);
    for (let j = 0; j < h; j++) { const w = Math.floor(j / 2); H(x - w, x + w, bottom - h + j + 1, col); }
  }
  R(0, bottom, N, 2, col);
}
function pine(cx, base, h, snowy = true) {
  const tiers = 3, th = Math.ceil(h / tiers) + 1;
  for (let t = 0; t < tiers; t++) {
    const top = base - h + t * (th - 2), wmax = 2 + t * 2 + Math.floor(h / 8);
    for (let j = 0; j < th; j++) {
      const y = top + j, w = Math.round((j / (th - 1)) * wmax);
      for (let i = -w; i <= w; i++) P(cx + i, y, i > 0 ? 'd' : 'g');
      P(cx - w - 1, y, 'k'); P(cx + w + 1, y, 'k');
      if (snowy && j === th - 1) { H(cx - w, cx - 1, y, 'n'); P(cx - w, y - 1, 'w'); }
    }
    if (snowy) P(cx - 1, top + 1, 'w');
  }
  R(cx - 1, base + 1, 3, 1, 'b'); H(cx - 1, cx + 4, base + 2, 's');
}
const bulbs = []; let treeStar = null;
function xmasTree(cx, base, h) {
  const tiers = 4, th = Math.ceil(h / tiers) + 2;
  for (let t = 0; t < tiers; t++) {
    const top = base - h + 2 + t * (th - 3), wmax = 2 + t * 2 + Math.floor(h / 9);
    for (let j = 0; j < th; j++) {
      const y = top + j, w = Math.round((j / (th - 1)) * wmax);
      for (let i = -w; i <= w; i++) P(cx + i, y, i > 1 ? 'd' : i < -w + 2 ? 'G' : 'g');
      P(cx - w - 1, y, 'k'); P(cx + w + 1, y, 'k');
      if (j === th - 1) { H(cx - w, cx + w, y, 'd'); H(cx - w, cx - w + 2, y - 1, 'n'); P(cx + w - 1, y - 1, 'n'); }
    }
    for (let j = 3; j < th - 1; j += 2) {
      const y = top + j, w = Math.round((j / (th - 1)) * wmax);
      bulbs.push([cx - w + 1 + ((j + t) % 3), y]);
      bulbs.push([cx + w - 1 - ((j + t * 2) % 3), y + 1]);
      if (j % 4 === 1) bulbs.push([cx + ((t + j) % 3) - 1, y]);
    }
  }
  R(cx - 1, base + 1, 3, 3, 'b'); P(cx + 1, base + 1, 'k');
  treeStar = [cx, base - h + 1];
  P(cx, base - h, 'y'); H(cx - 1, cx + 1, base - h + 1, 'y'); P(cx, base - h + 2, 'y');
}
function cabin(x, base, w) {
  const wallH = 10, roofH = Math.ceil(w / 2) - 2;
  const wy = base - wallH + 1;
  for (let j = 0; j < wallH; j++) H(x, x + w - 1, wy + j, j % 3 === 2 ? 'b' : 'B');
  for (let j = 0; j < wallH; j++) { P(x - 1, wy + j, 'k'); P(x + w, wy + j, 'k'); P(x, wy + j, (j % 3 === 2) ? 'k' : 'b'); P(x + w - 1, wy + j, 'b'); }
  for (let j = 1; j < wallH; j += 3) { P(x - 1, wy + j, 'B'); P(x + w, wy + j, 'B'); }
  const win = (wx) => { R(wx - 1, wy + 2, 7, 6, 'k'); R(wx, wy + 3, 5, 4, 'y'); H(wx, wx + 4, wy + 5, 'o'); P(wx + 2, wy + 3, 'o'); P(wx + 2, wy + 4, 'o'); P(wx + 2, wy + 6, 'o'); H(wx - 1, wx + 5, wy + 8, 'w'); };
  win(x + 3); win(x + w - 9);
  const dx = x + Math.floor(w / 2) - 2;
  R(dx, wy + 3, 5, 7, 'k'); R(dx + 1, wy + 4, 3, 6, 'b'); P(dx + 3, wy + 7, 'y');
  for (let j = 0; j < roofH; j++) {
    const y = wy - 1 - j, l = x - 3 + j, r = x + w + 2 - j;
    H(l, r, y, 'r'); P(l, y, 'k'); P(r, y, 'k');
  }
  for (let j = 0; j < roofH; j++) {
    const y = wy - 2 - j, l = x - 3 + j, r = x + w + 2 - j;
    if (j < roofH - 1) { H(l, r, y, 'w'); P(r, y, 's'); P(r - 1, y, 'n'); if (j === 0) { H(l, r, y, 'n'); P(r, y, 's'); } }
  }
  H(x - 3, x + w + 2, wy - 1, 'r');
  for (let i = x - 3; i <= x + w + 2; i += 3) P(i, wy, 'w');
  const top = wy - roofH - 1;
  const chx = x + w - 6, chTop = top - 2;
  R(chx, chTop, 4, 6, 'r'); P(chx + 1, chTop + 3, 'b'); P(chx + 3, chTop + 2, 'b'); P(chx + 2, chTop + 5, 'b');
  H(chx - 1, chx + 4, chTop - 1, 'w'); H(chx - 1, chx + 4, chTop, 'n'); P(chx + 4, chTop, 's');
  for (let j = 0; j < 4; j++) { P(chx + 4, chTop + 1 + j, 'k'); P(chx - 1, chTop + 1 + j, 'k'); }
  H(x - 2, x + w + 3, base + 1, 's'); H(x, x + w + 4, base + 2, 's');
  for (let j = 3; j < 8; j += 2) P(dx + 2 + Math.round(Math.sin(j * 0.5) * 2), base + j, 's');
  return { chimney: [chx + 1, chTop - 1] };
}
function snowman(cx, base) {
  // sombra no chão
  H(cx - 5, cx + 7, base + 1, 's'); H(cx - 3, cx + 5, base + 2, 's');
  const ball = (cy, r) => {
    for (let y = -r - 1; y <= r + 1; y++) for (let x = -r - 1; x <= r + 1; x++) {
      const d = x * x + y * y;
      if (d <= r * r + r) { const l = (x + 1) * (x + 1) + (y + 1) * (y + 1); P(cx + x, cy + y, x + y >= r ? 's' : l <= r * r * 0.5 ? 'w' : 'n'); }
      else if (d <= (r + 1) * (r + 1) + r) P(cx + x, cy + y, 'h');
    }
  };
  ball(base - 4, 4); ball(base - 11, 3); ball(base - 16, 2);
  P(cx - 1, base - 17, 'k'); P(cx + 1, base - 17, 'k'); P(cx + 1, base - 16, 'o'); P(cx + 2, base - 16, 'o'); P(cx + 3, base - 16, 'o');
  H(cx - 3, cx + 3, base - 14, 'r'); P(cx - 2, base - 13, 'r'); P(cx - 2, base - 12, 'r'); P(cx - 3, base - 11, 'r'); H(cx - 1, cx + 2, base - 14, 'r');
  P(cx, base - 11, 'k'); P(cx, base - 9, 'k'); P(cx, base - 5, 'k'); P(cx, base - 3, 'k');
  H(cx - 3, cx + 3, base - 19, 'k'); R(cx - 2, base - 22, 5, 3, 'k'); H(cx - 2, cx + 2, base - 20, 'r');
  P(cx - 4, base - 11, 'b'); P(cx - 5, base - 12, 'b'); P(cx - 6, base - 13, 'b'); P(cx - 7, base - 13, 'b'); P(cx - 6, base - 14, 'b');
  P(cx + 4, base - 11, 'b'); P(cx + 5, base - 11, 'b'); P(cx + 6, base - 12, 'b'); P(cx + 7, base - 13, 'b'); P(cx + 7, base - 14, 'b');
}
function present(x, base, w, h, body, shade, rib) {
  R(x, base - h + 1, w, h, body); for (let j = 0; j < h; j++) P(x + w - 1, base - h + 1 + j, shade);
  const m = x + Math.floor(w / 2); for (let j = 0; j < h; j++) P(m, base - h + 1 + j, rib);
  H(x, x + w - 1, base - h + 2, rib);
  H(x - 1, x + w, base + 1, 'k'); for (let j = 0; j < h; j++) { P(x - 1, base - h + 1 + j, 'k'); P(x + w, base - h + 1 + j, 'k'); }
  H(x, x + w - 1, base - h, 'k'); P(m - 1, base - h - 1, rib); P(m + 1, base - h - 1, rib); P(m, base - h, rib);
}

function drift(x0, x1, y) { for (let x = x0; x <= x1; x++) { const t = (x - x0) / (x1 - x0), hh = Math.round(Math.sin(t * Math.PI) * 2); for (let j = 0; j <= hh; j++) P(x, y - j, j === hh ? 'w' : 'n'); P(x, y + 1, t > 0.5 ? 's' : 'n'); } }
// ---------- composições ----------
let layout;
function ground(top) {
  groundTop = top;
  R(0, top, N, N - top, 'n');
  for (let x = 0; x < N; x++) P(x, top, (x * 7) % 11 < 4 ? 's' : 'n');
}
{
  hills(50, 4, 0.09, 0.21, 0.6, 'H', 'h', 62);
  farForest(57, 'f', 7);
  ground(59);
  const cab = cabin(9, 66, 26);
  pine(3, 65, 18); pine(76, 64, 16);
  xmasTree(52, 66, 26);
  present(44, 69, 5, 4, 'r', 'b', 'y'); present(57, 69, 5, 3, 'G', 'g', 'y'); present(50, 70, 3, 2, 'y', 'o', 'r');
  snowman(67, 70);
  drift(0, 13, 76); drift(66, 79, 77);
  layout = { cab, clock: { x: 120, y: 14, align: 'center' }, date: { x: 120, y: 76, align: 'center' }, moon: [63, 29], focos: { x: 120, y: 222 }, stars: [[2, 31], [36, 33]] };
}

// ---------- fatiar a cena em sprites (céu e chão liso ficam transparentes) ----------
const flat = (x, y) => cv[y][x] === null || (y > groundTop && cv[y][x] === 'n');
const sprites = {}, tiles = [];
let top = N; for (let y = 0; y < N && top === N; y++) for (let x = 0; x < N; x++) if (!flat(x, y)) { top = y; break; }
const rows = []; for (let y = top; y < N; y += 32) rows.push([y, Math.min(N, y + 32)]);
const cols = [[0, 32], [32, 64], [64, 80]];
let ti = 0;
for (const [y0, y1] of rows) for (const [x0, x1] of cols) {
  let bx0 = 99, by0 = 99, bx1 = -1, by1 = -1;
  for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) if (!flat(x, y)) { bx0 = Math.min(bx0, x); by0 = Math.min(by0, y); bx1 = Math.max(bx1, x); by1 = Math.max(by1, y); }
  if (bx1 < 0) continue;
  const used = new Set(), px = [];
  for (let y = by0; y <= by1; y++) { let s = ''; for (let x = bx0; x <= bx1; x++) { const c = flat(x, y) ? '.' : cv[y][x]; if (c !== '.') used.add(c); s += c; } px.push(s); }
  const pal = {}; for (const c of [...used].sort()) pal[c] = PAL[c];
  const name = 'cena' + ti++;
  sprites[name] = { pal, px };
  tiles.push({ type: 'sprite', sprite: name, size: S, x: bx0 * S, y: by0 * S });
}

// ---------- animados ----------
{ // lâmpadas: cada uma fica mais fraca em 1 de 4 quadros, defasadas (nada apaga)
  const bx = bulbs.map(b => b[0]), by = bulbs.map(b => b[1]);
  const x0 = Math.min(...bx, treeStar[0] - 1), y0 = Math.min(...by, treeStar[1] - 1), x1 = Math.max(...bx, treeStar[0] + 1), y1 = Math.max(...by);
  const cols4 = [['Y', 'y'], ['R', 'r'], ['C', 'c'], ['Y', 'y'], ['W', 'Y']];
  const frames = [];
  for (let f = 0; f < 4; f++) {
    const g = Array.from({ length: y1 - y0 + 1 }, () => Array(x1 - x0 + 1).fill('.'));
    bulbs.forEach(([x, y], i) => { const [hi, lo] = cols4[i % cols4.length]; g[y - y0][x - x0] = ((i * 3 + f) % 4 === 0) ? lo : hi; });
    const sx = treeStar[0] - x0, sy = treeStar[1] - y0;
    if (sy - 1 >= 0) g[sy - 1][sx] = f % 2 ? 'Y' : 'W';
    g[sy][sx] = 'W';
    frames.push(g.map(r => r.join('')));
  }
  sprites.luzes = { fps: 1, pal: { W: '#fff6d8', Y: '#ffd86a', y: '#c99238', R: '#ff6a5c', r: '#a33a3a', C: '#9fe6ff', c: '#4f86a8' }, frames };
  layout.luzes = { x: x0 * S, y: y0 * S };
}
{ // fumaça: 4 lufadas que sobem, crescem e somem no céu (8 quadros)
  const W = 7, Hh = 10, frames = [], NF = 8;
  const shape = [[[0, 0], [1, 0]], [[0, 0], [1, 0], [0, -1]], [[0, 0], [1, 0], [0, -1]], [[0, 0], [1, 0], [0, -1], [1, -1]], [[0, 0], [1, 0], [0, -1], [1, -1], [-1, 0]], [[0, 0], [1, 0], [0, -1], [1, -1], [-1, 0], [2, -1]], [[0, 0], [1, 0], [0, -1], [1, -1], [2, 0]], [[0, 0], [1, -1], [2, 0]]];
  for (let f = 0; f < NF; f++) {
    const g = Array.from({ length: Hh }, () => Array(W).fill('.'));
    for (let k = 0; k < 4; k++) {
      const age = (f + k * 2) % NF, y = Math.round(Hh - 1 - age * 1.15), x = Math.round(2 + Math.sin(age * 0.8) * 0.8 + age * 0.35);
      const c = age < 3 ? 'a' : age < 6 ? 'b' : 'c';
      for (const [i, j] of shape[age]) if (y + j >= 0 && y + j < Hh && x + i >= 0 && x + i < W) g[y + j][x + i] = c;
    }
    frames.push(g.map(r => r.join('')));
  }
  sprites.fumaca = { fps: 3, pal: { a: '#b4bfdc', b: '#8291bb', c: '#53639a' }, frames };
  layout.fumaca = { x: (layout.cab.chimney[0] - 2) * S, y: (layout.cab.chimney[1] - Hh + 1) * S };
}
{ // lua crescente com halo pontilhado
  const D = 15, g = [];
  for (let y = 0; y < D; y++) { let s2 = ''; for (let x = 0; x < D; x++) {
    const dx = x - 7, dy = y - 7, d = dx * dx + dy * dy, ex = x - 10, ey = y - 5, e = ex * ex + ey * ey;
    s2 += d <= 26 && e > 20 ? (d > 18 || e < 30 ? 'b' : (x < 6 && y > 7 ? 'c' : 'a')) : '.'; } g.push(s2); }
  sprites.lua = { pal: { a: '#fff3d1', b: '#e9d49a', c: '#cdb57a', h: '#2a3a6c' }, px: g };
}
{ // estrelas: cada uma respira num quadro diferente
  const W = 30, Hh = 12, st = [[2, 2], [9, 7], [15, 1], [22, 5], [28, 9], [5, 10], [19, 10], [26, 1]], frames = [];
  for (let f = 0; f < 4; f++) {
    const g = Array.from({ length: Hh }, () => Array(W).fill('.'));
    st.forEach(([x, y], i) => { const on = (i + f) % 4 === 0; g[y][x] = i % 3 === 0 ? 'a' : 'b'; if (on && i % 2 === 0) g[y][x] = 'a'; else if (!on && i % 3 === 2) g[y][x] = 'c'; });
    frames.push(g.map(r => r.join('')));
  }
  // paradas: trocar de quadro junto com as luzes dobraria a área redesenhada a cada segundo
  sprites.estrelas = { pal: { a: '#f4f1df', b: '#a9b4d8', c: '#56648f' }, px: frames[1] };
}
{ // neve: longe (miúda, escala 2) e perto (escala 3), em quadros pequenos para pouca área redesenhada
  const far = Array.from({ length: 13 }, () => Array(13).fill('.')), near = Array.from({ length: 10 }, () => Array(10).fill('.'));
  [[1, 1, 'a'], [10, 4, 'b'], [5, 8, 'b'], [11, 12, 'a']].forEach(([x, y, c]) => far[y][x] = c);
  [[1, 1, 'w'], [8, 4, 'v'], [4, 8, 'w']].forEach(([x, y, c]) => near[y][x] = c);
  sprites.neve_longe = { pal: { a: '#c9d5f2', b: '#8494c2' }, px: far.map(r => r.join('')) };
  sprites.neve_perto = { pal: { w: '#f4f7ff', v: '#c9d5f2' }, px: near.map(r => r.join('')) };
}
// A neve cai só abaixo da hora (y >= 70): um floco por cima do texto com overlay obrigaria a redesenhar a hora e a
// sombra a cada quadro. Devagar (5 a 8 px/s), cada camada só se move a cada 1 ou 2 quadros.
const snowLayers = [], SNOW_TOP = 70;
function fall(sprite, size, x, period, phase, dx) {
  const h = (sprite === 'neve_longe' ? 13 : 10) * size, y0 = SNOW_TOP, y1 = 240, total = y1 - y0;
  const yp = Math.round(y0 + total * phase), ta = Math.round(period * (1 - phase));
  const xAt = t => Math.round(x + dx * Math.sin(t / period * Math.PI * 2));
  const keys = [{ t: 0, x: xAt(0), y: yp }];
  if (phase === 0) keys.push({ t: period, x: xAt(0), y: y1 });
  else keys.push({ t: ta, x: xAt(ta), y: y1 }, { t: ta + 1, x: xAt(ta + 1), y: y0 }, { t: period, x: xAt(0), y: yp });
  snowLayers.push({ type: 'sprite', sprite, size, x: 0, y: 0, motion: { period, keys } });
}
[[30, 34000, 0.15], [118, 36000, 0.6], [196, 32000, 0.35]].forEach(([x, p, ph]) => fall('neve_longe', 2, x, p, ph, 3));
[[70, 22000, 0.45], [160, 21000, 0.8], [8, 23000, 0.1]].forEach(([x, p, ph]) => fall('neve_perto', 3, x, p, ph, 4));

// ---------- camadas ----------
const L = [];
for (let i = 1; i < SKY.length; i++) { const yA = SKY[i][0] * S, yB = (i + 1 < SKY.length ? SKY[i + 1][0] : groundTop) * S; L.push({ type: 'rect', x: 0, y: yA, w: 240, h: yB - yA, color: SKY[i][1] }); }
L.push({ type: 'rect', x: 0, y: groundTop * S, w: 240, h: 240 - groundTop * S, color: PAL.n });
for (const [sx, sy] of layout.stars) L.push({ type: 'sprite', sprite: 'estrelas', size: S, x: sx * S, y: sy * S });
L.push({ type: 'sprite', sprite: 'lua', size: S, x: layout.moon[0] * S, y: layout.moon[1] * S });
L.push(...snowLayers.filter(l => l.sprite === 'neve_longe'));
L.push(...tiles);
L.push({ type: 'sprite', sprite: 'fumaca', size: S, x: layout.fumaca.x, y: layout.fumaca.y });
L.push({ type: 'sprite', sprite: 'luzes', size: S, x: layout.luzes.x, y: layout.luzes.y });
L.push(...snowLayers.filter(l => l.sprite === 'neve_perto'));
const ck = layout.clock;
L.push({ type: 'text', x: ck.x + 2, y: ck.y + 2, font: 'outfit', size: 52, align: ck.align, color: '#060a1a', overlay: true, text: '{HH}:{MM}' });
L.push({ type: 'text', x: ck.x, y: ck.y, font: 'outfit', size: 52, align: ck.align, color: '#f6f1e4', overlay: true, text: '{HH}:{MM}' });
L.push({ type: 'text', x: layout.date.x, y: layout.date.y, font: 'pixel', size: 2, align: layout.date.align, color: '#b8c5ea', text: '{WD} {DD} {MON}  {TEMP}°' });
L.push({ type: 'text', x: layout.focos.x, y: layout.focos.y, font: 'pixel', size: 2, align: layout.focos.align || 'center', color: '#4f6499', text: { pt: '{FOCOS}/{META} focos', en: '{FOCOS}/{META} done', es: '{FOCOS}/{META} focos' } });

const pack = {
  format: 2, id: 'inverno', name: 'Inverno', name_en: 'Winter', author: 'davicorrea0',
  desc: 'Noite de Natal na neve: a árvore com luzes, a cabana aquecida, o boneco de neve e a neve caindo',
  desc_en: 'Christmas night in the snow: the lit tree, the warm cabin, the snowman and falling snow',
  bg: SKY[0][1], sprites, layers: L,
};
let raw = 0;
for (const k in sprites) { const s = sprites[k], fr = s.frames || [s.px]; raw += 34 + fr.length * Math.ceil(fr[0].length * fr[0][0].length / 2); if (Object.keys(s.pal).length > 15) throw new Error('pal>15 ' + k); }
const txt = JSON.stringify(pack);
fs.writeFileSync(process.argv[2] || require('path').join(__dirname, '../faces/inverno.json'), txt);
console.log('inverno: camadas', L.length, 'sprites', Object.keys(sprites).length, 'tiles', tiles.length, 'raw', raw, 'motion', L.filter(l => l.motion).length, 'bytes', txt.length);
