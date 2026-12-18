// Gera faces/lanterna-dourada.json: noite de festa de inspiração chinesa, desenhada do zero (formato 1, sem firmware novo).
// Duas lanternas vermelhas que respiram fora de compasso, nuvens auspiciosas douradas, o losango com 福 ("sorte") de pé,
// brilhos miúdos e a hora dourada com halo. O único texto fixo em chinês (福) é sprite: aparece em qualquer idioma.
// {WD}/{MO}/{DD} saem no idioma do relógio (com o pacote de idioma chinês, "周三").
// O 福 vem da Fusion Pixel 12px (OFL-1.1, TakWolf); o resto é desenho próprio.
// Uso: node sim/gerar_lanterna.cjs   (depois sh sim/build.sh para a prévia e o catálogo)
const fs = require('fs'), path = require('path');

const grid = (w, h) => Array.from({ length: h }, () => Array(w).fill('.'));
const rows = g => g.map(r => r.join(''));
const put = (g, x, y, c) => { if (y >= 0 && y < g.length && x >= 0 && x < g[0].length) g[y][x] = c; };

// ---------- lanterna (14 x 22): tampa, corpo oval com gomos, brilho que respira e borla que balança ----------
const LPAL = { k: '#6e4a1a', G: '#ffd35c', g: '#c98f2c', d: '#7a1219', r: '#b8232a', R: '#e2382e', y: '#ff9f3a', Y: '#ffe08a', t: '#d9a03a' };
function lanterna(glow, sway) {
  const g = grid(14, 22);
  put(g, 6, 0, 'k'); put(g, 7, 0, 'k');
  for (let x = 4; x <= 9; x++) put(g, x, 1, 'G');
  for (let x = 3; x <= 10; x++) put(g, x, 2, 'g');
  for (let y = 3; y <= 15; y++)
    for (let x = 0; x < 14; x++) {
      const dx = (x + 0.5 - 7) / 7, dy = (y + 0.5 - 9.5) / 6.6, d2 = dx * dx + dy * dy;
      if (d2 > 1) continue;
      let c = d2 > 0.72 ? 'd' : (x === 3 || x === 10) ? 'r' : 'R';
      if (d2 < glow) c = 'y';
      if (d2 < glow * 0.3) c = 'Y';
      put(g, x, y, c);
    }
  for (let x = 3; x <= 10; x++) put(g, x, 16, 'g');
  for (let x = 4; x <= 9; x++) put(g, x, 17, 'G');
  put(g, 6, 18, 'g'); put(g, 7, 18, 'g');
  for (let y = 19; y <= 21; y++) {
    const s = y === 19 ? 0 : sway;
    for (let x = 5; x <= 8; x++) if ((x + y) % 2 === 0 || y === 19) put(g, x + s, y, 't');
  }
  return rows(g);
}
const GLOW = [0.22, 0.30, 0.36, 0.30], SWAY = [0, 0, 1, 0];
const lanternaA = { fps: 2, pal: LPAL, frames: [0, 1, 2, 3].map(i => lanterna(GLOW[i], SWAY[i])) };
const lanternaB = { fps: 2, pal: LPAL, frames: [2, 3, 0, 1].map(i => lanterna(GLOW[i], -SWAY[i])) };

// ---------- nuvem auspiciosa (32 x 14): duas volutas em espiral sobre um corpo escuro e uma cauda ----------
function nuvem() {
  const W = 32, H = 14, g = grid(W, H);
  const corpo = (x, y) => (x - 8) ** 2 + (y - 7) ** 2 <= 42 || (x - 20) ** 2 + (y - 8.5) ** 2 <= 22 ||
    (y >= 9 && y <= 12 && x >= 8 && x <= 27);
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) if (corpo(x, y)) {
    const borda = [[1, 0], [-1, 0], [0, 1], [0, -1]].some(([a, b]) => !corpo(x + a, y + b));
    g[y][x] = borda ? 'G' : 'c';
  }
  const espiral = (cx, cy, r0, r1, voltas, sentido) => {
    for (let a = 0; a <= voltas * 2 * Math.PI; a += 0.05) {
      const r = r0 + (r1 - r0) * a / (voltas * 2 * Math.PI);
      put(g, Math.round(cx + sentido * r * Math.cos(a + Math.PI)), Math.round(cy + r * Math.sin(a + Math.PI)), 'g');
    }
  };
  espiral(8, 7, 0.8, 4.6, 1.6, 1);
  espiral(20, 8.5, 0.6, 3.0, 1.3, -1);
  for (let x = 27; x <= 31; x++) put(g, x, x >= 30 ? 10 : 11, 'G');  // ponta da cauda subindo
  return rows(g);
}

// ---------- losango com 福 (27 x 27), de pé ----------
const FU = ['#...#######.', '.#..........', '###..#####..', '..#..#...#..', '.#...#####..', '.##.........',
  '##.########.', '.#..#..#..#.', '.#..#######.', '.#..#..#..#.', '.#..#######.'];
function losango() {
  const N = 27, c = 13, g = grid(N, N);
  for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) {
    const d = Math.abs(x - c) + Math.abs(y - c);
    if (d <= 13) g[y][x] = d === 13 ? 'G' : d === 12 ? 'g' : d === 10 ? 'g' : 'R';
  }
  FU.forEach((r, y) => [...r].forEach((ch, x) => { if (ch === '#') g[8 + y][8 + x] = 'Y'; }));
  return rows(g);
}

// ---------- brilho miúdo (5 x 5), dois em fases diferentes ----------
const BRILHO = [['.....', '.....', '..g..', '.....', '.....'], ['.....', '..g..', '.gYg.', '..g..', '.....'],
  ['..g..', '..Y..', 'gYYYg', '..Y..', '..g..'], ['.....', '..g..', '.gYg.', '..g..', '.....']];
const brilhoA = { fps: 3, pal: { g: '#c98f2c', Y: '#ffe08a' }, frames: BRILHO.concat([BRILHO[0], BRILHO[0]]) };
const brilhoB = { fps: 3, pal: { g: '#c98f2c', Y: '#ffe08a' }, frames: [BRILHO[0], BRILHO[0], BRILHO[0]].concat(BRILHO.slice(1)) };

const pack = {
  format: 1,
  id: 'lanterna-dourada',
  name: 'Lanterna dourada',
  name_en: 'Golden lantern',
  name_es: 'Farol dorado',
  desc: 'Noite de festa: lanternas, nuvens e o 福 da sorte. 福: Fusion Pixel (OFL)',
  desc_en: 'Festival night: lanterns, clouds and the lucky 福. 福: Fusion Pixel (OFL)',
  desc_es: 'Noche de fiesta: faroles, nubes y el 福 de la suerte. 福: Fusion Pixel (OFL)',
  author: 'davicorrea0',
  bg: '#2a0c12',
  sprites: {
    lanternaA, lanternaB,
    nuvem: { pal: { G: '#ffd35c', g: '#c98f2c', c: '#4a1218' }, px: nuvem() },
    fu: { pal: { G: '#ffd35c', g: '#c98f2c', R: '#c8262c', Y: '#ffe08a' }, px: losango() },
    brilhoA, brilhoB,
  },
  layers: [
    { type: 'rect', x: 0, y: 0, w: 240, h: 9, color: '#4a2412' },
    { type: 'rect', x: 0, y: 9, w: 240, h: 2, color: '#c98f2c' },
    { type: 'line', x: 40, y: 11, x2: 40, y2: 16, size: 2, color: '#c98f2c' },
    { type: 'line', x: 200, y: 11, x2: 200, y2: 16, size: 2, color: '#c98f2c' },
    { type: 'sprite', sprite: 'lanternaA', x: 19, y: 16, size: 3 },
    { type: 'sprite', sprite: 'lanternaB', x: 179, y: 16, size: 3 },
    { type: 'sprite', sprite: 'brilhoA', x: 78, y: 70, size: 2 },
    { type: 'sprite', sprite: 'brilhoB', x: 152, y: 68, size: 2 },
    { type: 'sprite', sprite: 'brilhoB', x: 6, y: 118, size: 2 },
    { type: 'sprite', sprite: 'brilhoA', x: 224, y: 120, size: 2 },
    { type: 'text', x: 120, y: 26, font: 'pixel', size: 2, align: 'center', color: '#ffd35c', text: '{WD}' },
    { type: 'text', x: 120, y: 48, font: 'pixel', size: 2, align: 'center', color: '#f3d9b0', text: '{MO}.{DD}' },
    { type: 'text', x: 120, y: 88, font: 'geo', size: 58, w: 7, align: 'center', color: '#ffd35c', text: '{HH}:{MM}',
      glow: '#ff8a2a', base: '#2a0c12', spread: 2, pulse: 4000 },
    { type: 'sprite', sprite: 'nuvem', x: 6, y: 152, size: 2 },
    { type: 'sprite', sprite: 'nuvem', x: 170, y: 152, size: 2 },
    { type: 'sprite', sprite: 'fu', x: 93, y: 160, size: 2 },
    { type: 'mascot', x: 14, y: 190, size: 2, mood: 'auto' },
    { type: 'text', x: 52, y: 196, font: 'pixel', size: 3, color: '#f3d9b0', text: '{FOCOS}' },
    { type: 'weather', x: 166, y: 204, size: 5, when: 'weather' },
    { type: 'text', x: 226, y: 197, font: 'pixel', size: 2, align: 'right', color: '#f3d9b0', text: '{TEMP}°', when: 'weather' },
  ],
};
const out = path.join(__dirname, '..', 'faces', 'lanterna-dourada.json');
fs.writeFileSync(out, JSON.stringify(pack) + '\n');
console.log(out, fs.statSync(out).size, 'bytes');
