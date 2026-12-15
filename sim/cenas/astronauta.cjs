// Astronauta: espaço profundo em tela cheia, planeta grande com anel, nebulosa, astronauta flutuando devagar.
const { cena, slice, backLayers, anim, path, loop, clock, text, write, DATE, FOCOS, original, saida } = require('./cena.cjs');
const c = cena({
  pal: {
    k: '#05060f', // contorno
    a: '#3f63a8', b: '#7aa0d8', e: '#25386a', // lua azul
    p: '#c4583c', P: '#e07a4a', q: '#8a3a32', Q: '#5a2430', r: '#f2a66a', // planeta (luz da esquerda)
    m: '#3a1a28', // lado da noite
    h: '#7fd0ff', // borda da atmosfera
    n: '#d9c7a0', N: '#a08a6a', // anel
    s: '#f4f1df', t: '#9aa6d6', // estrelas
  },
});
c.gradient('#060818', '#1a1640', [0, 12, 24, 36, 48, 60, 70]);
const { P, H, disc } = c;
const rnd = c.rng(5);
// planeta grande no canto de baixo à direita, luz de cima à esquerda
const cx = 66, cy = 66, R = 22, A = 34, B = 8, rot = -0.12;
const ring = (front) => { for (let t = 0; t < 720; t++) { const th = t / 720 * Math.PI * 2; if ((Math.sin(th) > 0) !== front) continue; for (const w of [0, 1, 2]) { const ex = (A - w) * Math.cos(th), ey = (B - w * 0.3) * Math.sin(th); const x = cx + ex * Math.cos(rot) - ey * Math.sin(rot), y = cy + ex * Math.sin(rot) + ey * Math.cos(rot); const k = front ? (w === 0 ? 'n' : 'N') : (w === 1 ? 'N' : 'n'); if (!front && Math.hypot(x - cx, y - cy) <= R) continue; if (w === 2) { if (front && Math.hypot(x - cx, y - cy) < R - 1) P(x, y + 1, 'm'); continue; } P(x, y, k); } } };
ring(false);
const planet = (dx, dy, d, ph = 0) => {
  const lit = (-dx * 0.7 - dy * 0.7) / R;
  const band = Math.round(Math.sin((dy + dx * 0.22) * 0.42) * 1.5);
  if (d > R - 1.2 && lit > 0) return 'h';
  if (lit < -0.5) return 'm';
  if (lit < -0.3) return (dx + dy) % 2 ? 'm' : 'Q';
  if (lit < -0.05) return band > 0 ? 'q' : 'Q';
  if (lit > 0.55) return band < 0 ? 'P' : 'r';
  return band > 0 ? 'P' : band < 0 ? 'q' : 'p';
};
disc(cx, cy, R, planet);
for (const [x, y, r] of [[54, 53, 2], [61, 60, 1.5], [50, 64, 1.3], [66, 50, 1.4], [58, 75, 1.8]]) disc(x, y, r, (dx, dy) => dx + dy > 0 ? 'P' : 'q');
ring(true);
const tiles = slice(c);

// astronauta 24x26: capacete grande com viseira dourada refletindo, mochila, braço acenando; luz de cima à esquerda
// astronauta 26x28: capacete grande, viseira dourada com brilho, membros grossos, luvas e botas azuis, contorno
// grosso automático; luz de cima à esquerda. 4 quadros a 2 fps: o braço acena devagar (2 s em cima, 2 s mais baixo),
// um brilho atravessa a viseira e a luz da mochila acende em 1 quadro de 4.
function astro(f) {
  const W = 26, H = 28, g = Array.from({ length: H }, () => Array(W).fill(null));
  const p = (x, y, k) => { x = Math.round(x); y = Math.round(y); if (x >= 0 && y >= 0 && x < W && y < H) g[y][x] = k; };
  const blob = (cx, cy, rx, ry, fn) => { for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { const dx = (x - cx) / rx, dy = (y - cy) / ry; if (dx * dx + dy * dy <= 1) p(x, y, fn(dx, dy)); } };
  const limb = (x0, y0, x1, y1, r, fn) => { const n = Math.ceil(Math.hypot(x1 - x0, y1 - y0) * 2); for (let k = 0; k <= n; k++) { const t = k / n, cx = x0 + (x1 - x0) * t, cy = y0 + (y1 - y0) * t; for (let y = Math.floor(cy - r); y <= cy + r; y++) for (let x = Math.floor(cx - r); x <= cx + r; x++) if ((x - cx) ** 2 + (y - cy) ** 2 <= r * r + 0.3) p(x, y, fn(x - cx, y - cy)); } };
  const suit = (dx, dy) => dx + dy > 0.9 ? 'd' : dx + dy > 0.25 ? 'g' : 'w';
  const ARM = [[21.5, 11], [22, 11.6], [22.6, 12.8], [23, 14.4], [23, 15.2], [22.6, 13.6], [22.1, 12.2], [21.7, 11.3]], KICK = [0, 0.3, 0.7, 1.1, 1.2, 0.9, 0.5, 0.2];
  for (let y = 11; y < 21; y++) for (let x = 2; x < 6; x++) p(x, y, x < 3 ? 'g' : y > 18 ? 'd' : 'g');
  p(3, 13, f === 6 ? 'r' : 'R');
  limb(10, 22, 9.5, 25, 1.7, (dx) => dx > 0.6 ? 'g' : 'w');
  limb(15, 22, 18, 25 - KICK[f], 1.7, (dx, dy) => dx + dy > 0.8 ? 'g' : 'w');
  for (let x = 7; x <= 12; x++) for (let y = 25; y <= 26; y++) p(x, y, y === 26 || x === 12 ? 'B' : 'b');
  for (let x = 16; x <= 21; x++) for (let y = 25 - Math.round(KICK[f]); y <= 26 - Math.round(KICK[f]); y++) p(x, y, y === 26 - Math.round(KICK[f]) || x === 21 ? 'B' : 'b'); if (0) p(x, y, y === 26 || x === 21 ? 'B' : 'b');
  for (let y = 15; y <= 23; y++) for (let x = 7; x <= 17; x++) p(x, y, x >= 16 ? 'g' : y >= 22 ? 'g' : 'w');
  for (let x = 7; x <= 17; x++) p(x, 21, 'o');
  for (let y = 16; y <= 19; y++) for (let x = 10; x <= 14; x++) p(x, y, y === 16 ? 'c' : 'b');
  p(11, 17, 'h'); p(13, 18, 'o');
  limb(7, 17, 4.5, 21, 1.6, (dx, dy) => dx + dy > 0.7 ? 'g' : 'w');
  const [hx, hy] = ARM[f];
  limb(17, 17, hx, hy, 1.6, (dx, dy) => dx + dy > 0.7 ? 'g' : 'w');
  blob(hx + 0.8, hy - 1.2, 1.7, 1.6, (dx, dy) => dx + dy > 0.3 ? 'B' : 'b');
  blob(12, 8.5, 8, 7.6, suit);
  blob(12.6, 8.4, 5.4, 4.6, (dx, dy) => dx + dy > 0.55 ? 'Y' : dx + dy < -0.75 ? 'v' : 'y');
  p(9, 6, 'h'); p(10, 6, 'h'); p(9, 7, 'h');
  // brilho que atravessa a viseira (diagonal), um passo por quadro
  const gx = [9, 11, 13, 15, 17, 99, 99, 99][f];
  for (let k = 0; k < 3; k++) { const x = gx - k, y = 5 + k * 1.4; if (g[Math.round(y)]?.[x] === 'y' || g[Math.round(y)]?.[x] === 'Y') p(x, y, 'v'); }
  for (let x = 6; x <= 17; x++) p(x, 15, 'd');
  const out = g.map(r => r.slice());
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) if (!g[y][x] && [[1, 0], [-1, 0], [0, 1], [0, -1]].some(([dx, dy]) => g[y + dy]?.[x + dx])) out[y][x] = 'k';
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { const dx = (x - 12.6) / 6.3, dy = (y - 8.4) / 5.5, r = dx * dx + dy * dy; if (r > 0.82 && r <= 1.15 && g[y][x] && !'yYvh'.includes(g[y][x])) out[y][x] = 'k'; }
  return out;
}
anim(c, 'astro', 26, 28, 8, 4, { k: '#0e1226', w: '#f4f6fb', g: '#c4cbe0', d: '#8e98b8', b: '#3d6cf0', B: '#2840b0', y: '#f5b42e', Y: '#c27a1c', v: '#ffe9a6', c: '#5fe2ff', h: '#ffffff', o: '#f08a3a', r: '#ff4a3a', R: '#7a2a2a' }, (P, f) => astro(f).forEach((r, y) => r.forEach((k, x) => k && P(x, y, k))));
// satélite cruzando devagar, com a luz da antena piscando (1 de 2 quadros, 1 fps)
anim(c, 'sat', 9, 6, 2, 1, { k: '#0a0f24', b: '#3a5aa8', B: '#6f8fe0', g: '#c8ccd8', r: '#ff5a4a', R: '#5a2430' }, (P, f) => {
  ['....r....', 'bBk.k.bBk', 'bBkgggbBk', 'bBkgkgbBk', 'bBkgggbBk', '...k.k...'].forEach((s, y) => [...s].forEach((ch, x) => ch !== '.' && P(x, y, ch === 'r' ? (f ? 'r' : 'R') : ch)));
});
// lua azul pequena, derivando devagar
anim(c, 'lua', 13, 13, 1, 1, { a: '#3f63a8', b: '#7aa0d8', e: '#25386a', h: '#bfe4ff' }, (P) => {
  for (let y = 0; y < 13; y++) for (let x = 0; x < 13; x++) { const dx = x - 6, dy = y - 6, d = Math.hypot(dx, dy); if (d > 6) continue; const lit = (-dx * 0.7 - dy * 0.7) / 6; P(x, y, lit < -0.35 ? 'e' : lit < 0.1 ? 'a' : lit < 0.5 ? 'b' : 'h'); }
  P(4, 5, 'a'); P(7, 9, 'a'); P(8, 3, 'b');
});
// estrelas: cada uma brilha num quadro diferente (4 quadros a 2 fps)
{
  const st = [[1, 2], [8, 7], [14, 1], [20, 9], [5, 10], [12, 5]];
  anim(c, 'estrelas', 22, 12, 4, 1, { a: '#ffffff', b: '#aab4e0', c: '#4a5590' }, (P, f) => st.forEach(([x, y], i) => {
    const on = (i + f) % 4;
    if (on === 0) { P(x, y, 'a'); if (i % 3 === 0) { P(x - 1, y, 'c'); P(x + 1, y, 'c'); P(x, y - 1, 'c'); P(x, y + 1, 'c'); } }
    else P(x, y, on === 2 ? 'c' : 'b');
  }));
}
// foguetinho que cruza rara vez (a cada 60 s), com a chama de 3 quadros
anim(c, 'foguete', 17, 7, 3, 6, { k: '#0a0f24', w: '#f2f4fa', g: '#aab2cc', r: '#e0574a', b: '#3d6cf0', y: '#ffd23a', o: '#ff8a2a', O: '#ffe9a0' }, (P, f) => {
  ['...kkkkkk......', '..kwwwwwwkk....', '.kwwbbwwwwwkk..', 'kgwwbbwwwwwwwk.', '.kwwwwwwwwwkk..', '..kgggggggk....', '...kkkkkk......'].forEach((row, y) => [...row].forEach((ch, x) => ch !== '.' && P(x + 2, y, ch)));
  const fl = [[3, 3], [3, 3], [4, 3]][f];
  for (let i = 0; i < fl[0]; i++) P(1 - i, 3, i === 0 ? 'O' : i === 1 ? 'y' : 'o');
  if (f === 1) { P(0, 2, 'o'); P(0, 4, 'o'); }
  P(15, 3, 'r');
});
// brilho no anel: uma estrelinha que pisca de tempos em tempos (6 quadros a 3 fps)
anim(c, 'brilho', 5, 5, 6, 3, { a: '#ffffff', b: '#ffe9a0' }, (P, f) => { const t = [0, 1, 2, 1, 0, 0][f]; if (t >= 1) P(2, 2, 'a'); if (t >= 2) { P(1, 2, 'b'); P(3, 2, 'b'); P(2, 1, 'b'); P(2, 3, 'b'); } });
// o planeta gira: uma faixa do disco com duas tempestades que andam da esquerda para a direita (8 quadros a 1 fps)
{
  const X0 = 46, Y0 = 55, W = 32, Hh = 10;
  anim(c, 'giro', W, Hh, 8, 2, c.PAL, (Pf, f) => {
    for (let y = 0; y < Hh; y++) for (let x = 0; x < W; x++) {
      const gx = X0 + x, gy = Y0 + y, dx = gx - cx, dy = gy - cy, d = Math.hypot(dx, dy);
      if (d > R) continue;
      const base = c.get(gx, gy); if (!base || 'nN'.includes(base)) { if (base) Pf(x, y, base); continue; }
      let k = base;
      const lat = Math.sqrt(Math.max(0, 1 - (dy / R) ** 2)) * R;
      for (const [ph, sy, rx] of [[0, 59.5, 4.6], [Math.PI, 62, 3.4]]) {
        const lon = f / 8 * Math.PI + ph, sx = cx + Math.sin(lon) * lat * 0.85, vis = Math.cos(lon);
        if (vis < 0.15) continue;
        const e = ((gx - sx) / (rx * vis)) ** 2 + ((gy - sy) / 1.9) ** 2;
        if (e <= 0.45) k = 'r'; else if (e <= 1) k = (gx - sx) < 0 ? 'P' : 'q'; else if (e <= 1.5) k = 'Q';
      }
      Pf(x, y, k);
    }
  });
  c.giro = { x: X0 * 3, y: Y0 * 3 };
}
// estrela cadente: rara (passa uma vez a cada 47 s)
anim(c, 'cadente', 8, 4, 1, 1, { a: '#ffffff', b: '#9fb4ff', c: '#4a5a9a' }, (P) => {
  P(7, 0, 'a'); P(6, 1, 'a'); P(5, 1, 'b'); P(4, 2, 'b'); P(3, 2, 'c'); P(1, 3, 'c');
});

const L = [...backLayers(c)];
// estrelas paradas atrás da hora (retângulos: não fazem a hora redesenhar)
for (const [x, y, w, k] of [[20, 20, 3, '#ffffff'], [60, 10, 2, '#aab4e0'], [204, 28, 2, '#ffffff'], [226, 66, 3, '#aab4e0'], [8, 60, 2, '#aab4e0'], [176, 8, 2, '#aab4e0']]) L.push({ type: 'rect', x, y, w, h: w, color: k });
L.push({ type: 'sprite', sprite: 'estrelas', size: 3, x: 6, y: 110 }, { type: 'sprite', sprite: 'estrelas', size: 3, x: 150, y: 112 });
L.push({ type: 'sprite', sprite: 'lua', size: 3, x: 0, y: 0, motion: loop([[188, 96], [194, 92], [200, 96], [194, 100]], 60000) });
L.push(...tiles);
L.push({ type: 'sprite', sprite: 'foguete', size: 3, x: 0, y: 0, motion: { period: 60000, keys: [{ t: 0, x: 260, y: 130 }, { t: 48000, x: 260, y: 130 }, { t: 48001, x: 255, y: 128 }, { t: 57000, x: -60, y: 110 }, { t: 60000, x: -60, y: 110 }] } });
L.push({ type: 'sprite', sprite: 'giro', size: 3, x: c.giro.x, y: c.giro.y });
L.push({ type: 'sprite', sprite: 'sat', size: 3, x: 0, y: 0, motion: path(-30, 106, 250, 94, 60000, 0.75) });
L.push({ type: 'sprite', sprite: 'cadente', size: 3, x: 0, y: 0, motion: { period: 47000, keys: [{ t: 0, x: 260, y: 100 }, { t: 44000, x: 260, y: 100 }, { t: 44001, x: 210, y: 96 }, { t: 46000, x: -30, y: 160 }, { t: 47000, x: 260, y: 100 }] } });
L.push({ type: 'sprite', sprite: 'brilho', size: 3, x: 117, y: 198 });
L.push({ type: 'sprite', sprite: 'astro', size: 3, x: 0, y: 0, motion: loop([[46, 100], [51, 96], [55, 101], [49, 105], [44, 102]], 20000) });
L.push(...clock({ x: 120, y: 14, color: '#f2efe6', shadow: '#03040c' }));
L.push(text(120, 76, '#aab4dc', DATE));
L.push(text(14, 222, '#8f9ad0', FOCOS, 'left'));
write(c, { id: 'astronauta', name: 'Astronauta', name_en: 'Astronaut', author: 'davicorrea0',
  desc: 'Um astronauta flutuando no espaço profundo, perto de um planeta com anel, com nebulosa e satélite passando',
  desc_en: 'An astronaut drifting in deep space near a ringed planet, with a nebula and a passing satellite',
  bg: c.bands[0][1] }, L, saida('astronauta'));
