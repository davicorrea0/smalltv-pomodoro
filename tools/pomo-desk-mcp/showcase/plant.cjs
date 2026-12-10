// Writes plant.json, the live-data miniapp served to MCP clients as a worked example.
// Fields: pl_um (soil moisture, 0 to 100) and pl_est (OK, SEDE or SEM SINAL), sent together.
// Usage: node tools/pomo-desk-mcp/showcase/plant.cjs
const fs = require('fs');

const W = 24, H = 24;
const grid = () => Array.from({ length: H }, () => Array(W).fill('.'));
const put = (g, x, y, c) => { x = Math.round(x); y = Math.round(y); if (g[y] && x >= 0 && x < W) g[y][x] = c; };
const rows = g => g.map(r => r.join(''));

// ---------- the pot, the same in every drawing so the anchor never moves ----------
function pot(g) {
  for (let x = 5; x <= 18; x++) { put(g, x, 15, x > 14 ? 'q' : 'p'); put(g, x, 16, x > 14 ? 'q' : 'P'); }
  for (let y = 17; y <= 22; y++) {
    const inset = Math.floor((y - 17) / 2);
    for (let x = 6 + inset; x <= 17 - inset; x++) put(g, x, y, x > 14 - inset ? 'q' : x < 8 + inset ? 'P' : 'p');
  }
  for (let x = 6; x <= 17; x++) put(g, x, 14, 'd');
  for (let x = 8; x <= 15; x++) put(g, x, 23, 'k');
}
// A leaf is a short curved stroke: lit on the upper side, shaded below, with a dark tip.
function leaf(g, [x0, y0], [cx, cy], [x1, y1], width) {
  for (let i = 0; i <= 24; i++) {
    const t = i / 24, u = 1 - t;
    const x = u * u * x0 + 2 * u * t * cx + t * t * x1, y = u * u * y0 + 2 * u * t * cy + t * t * y1;
    const w = Math.round(width * Math.sin(Math.PI * Math.min(0.92, t * 0.85 + 0.15)));
    for (let k = -w; k <= w; k++) put(g, x, y + k * 0.8, k < 0 ? 'L' : k === 0 ? 'g' : 'G');
    if (i === 24) put(g, x, y, 'G');
  }
}
// healthy: five leaves reaching up, the tips moving one pixel in turn
function healthy(phase) {
  const g = grid();
  const sway = [[0, 0], [1, 0], [0, 1], [-1, 0]][phase];
  leaf(g, [11, 14], [4, 8], [2 + sway[0], 11 - sway[1]], 2);
  leaf(g, [12, 14], [20, 8], [21 - sway[0], 11 - sway[1]], 2);
  leaf(g, [11, 14], [5, 1], [6 - sway[0], 3 + sway[1]], 2);
  leaf(g, [12, 14], [19, 2], [17 + sway[0], 3 + sway[1]], 2);
  leaf(g, [11, 14], [11, 5], [12 + sway[0], 1], 1);
  pot(g);
  return rows(g);
}
// thirsty: the same leaves fallen over the rim, and a drop that asks for water
function thirsty(drop) {
  const g = grid();
  leaf(g, [11, 14], [2, 8], [2, 20], 1);
  leaf(g, [12, 14], [21, 8], [21, 20], 1);
  leaf(g, [11, 14], [5, 6], [4, 13], 1);
  leaf(g, [12, 14], [17, 7], [19, 13], 1);
  pot(g);
  if (drop !== null) {
    const y = 1 + drop;
    for (const [x, dy] of [[12, 0], [11, 1], [12, 1], [10, 2], [11, 2], [12, 2], [13, 2], [10, 3], [11, 3], [12, 3], [13, 3], [11, 4], [12, 4]]) put(g, x, y + dy, 'w');
    put(g, 11, y + 2, 'W');
  }
  return rows(g);
}
function unknown() {
  const g = grid();
  pot(g);
  for (const [x, y] of [[9, 4], [10, 3], [11, 3], [12, 3], [13, 3], [14, 4], [14, 5], [13, 6], [12, 7], [11, 8], [11, 9], [11, 11], [12, 11]]) {
    put(g, x, y, 'w'); put(g, x + (y === 3 ? 0 : 1), y, 'w');
  }
  return rows(g);
}

const POT = { p: '#d9693f', P: '#f08a57', q: '#9c4330', d: '#5a2c22', k: '#14202e' };
const sprites = {
  bem: { fps: 2, pal: { ...POT, g: '#3fbf5f', G: '#217a45', L: '#8ee86a' }, frames: [0, 1, 2, 3].map(healthy) },
  sede: { fps: 3, pal: { ...POT, g: '#b59a3c', G: '#7a5f2a', L: '#d9c25a', w: '#7fd8ff', W: '#ffffff' }, frames: [thirsty(0), thirsty(2), thirsty(4), thirsty(null)] },
  duvida: { pal: { p: '#8a90a0', P: '#a9afbd', q: '#636979', d: '#3b404d', k: '#14202e', w: '#ffc233' }, px: unknown() }
};

// ---------- screen: one color block per state, one focal number, the time always bottom right ----------
const OK = 'x.pl_est=OK', SEDE = 'x.pl_est=SEDE', FALHA = 'x.pl_est=SEM SINAL', NADA = '!x.pl_est';
const rect = (x, y, w, h, r, color, when) => ({ type: 'rect', x, y, w, h, r, color, ...(when ? { when } : {}) });
const text = (x, y, value, size, color, when, align = 'center') =>
  ({ type: 'text', x, y, font: 'pixel', size, color, align, text: value, ...(when ? { when } : {}) });
const icon = (name, when) => ({ type: 'sprite', sprite: name, x: 14, y: 40, size: 4, when });
const bar = (color, track, when) => ({ type: 'bar', x: 14, y: 160, w: 212, h: 14, r: 6, value: 'x.pl_um', max: 100, color, track, when });
const word = (pt, en, es) => ({ pt, en, es });

const layers = [
  rect(0, 0, 240, 240, 0, '#6a1424', SEDE),
  rect(0, 0, 240, 240, 0, '#4d3300', FALHA),
  rect(0, 0, 240, 240, 0, '#4d3300', NADA),
  text(14, 16, word('PLANTA', 'PLANT', 'PLANTA'), 2, '#f4f6ff', undefined, 'left'),
  icon('bem', OK), icon('sede', SEDE), icon('duvida', FALHA), icon('duvida', NADA),
  // on a reported fault the last value stays on screen, in amber so it does not read as current
  ...[['#f4f6ff', OK], ['#f4f6ff', SEDE], ['#ffc233', FALHA]].map(([color, when]) =>
    ({ type: 'text', x: 174, y: 62, font: 'bebas', size: 72, color, align: 'center', overlay: true, text: '{x.pl_um}', when })),
  text(174, 76, '--', 6, '#ffc233', NADA),
  text(172, 140, word('UMIDADE %', 'MOISTURE', 'HUMEDAD %'), 2, '#f4f6ff'),
  bar('#3be07f', '#16697a', OK),
  bar('#ff6a70', '#9b2638', SEDE),
  bar('#ffb020', '#7a5200', FALHA),
  rect(14, 160, 212, 14, 6, '#7a5200', NADA),
  text(120, 184, word('TUDO BEM', 'ALL GOOD', 'TODO BIEN'), 3, '#7dffa6', OK),
  text(120, 184, word('REGAR', 'WATER ME', 'REGAR'), 3, '#ffd0d3', SEDE),
  text(120, 184, word('SEM SINAL', 'NO SIGNAL', 'SIN SENAL'), 3, '#ffc233', FALHA),
  text(120, 184, word('SEM DADOS', 'NO DATA', 'SIN DATOS'), 3, '#ffc233', NADA),
  rect(164, 208, 68, 24, 8, '#14202e'),
  text(228, 212, '{HH}:{MM}', 2, '#f4f6ff', undefined, 'right')
];

const desc = 'Umidade da planta: envie pl_um (0 a 100) e pl_est (OK, SEDE, SEM SINAL) juntos';
const face = { format: 2, id: 'plant', name: 'Planta', name_en: 'Plant', name_es: 'Planta', author: 'pomo-desk-mcp', desc, bg: '#0b4654', sprites, layers };
const json = '{\n' + Object.entries(face).map(([key, value]) => '  ' + JSON.stringify(key) + ': ' + (
  key === 'layers' ? '[\n' + value.map(l => '    ' + JSON.stringify(l)).join(',\n') + '\n  ]'
    : key === 'sprites' ? '{\n' + Object.entries(value).map(([n, s]) => '    ' + JSON.stringify(n) + ': ' + JSON.stringify(s)).join(',\n') + '\n  }'
      : JSON.stringify(value))).join(',\n') + '\n}\n';
module.exports = json;
if (require.main === module) {
  fs.writeFileSync(__dirname + '/plant.json', json);
  console.log(json.length, 'bytes', layers.length, 'layers');
}
