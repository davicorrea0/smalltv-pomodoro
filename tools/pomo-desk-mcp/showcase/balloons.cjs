// Writes balloons.json, the animated scene served to MCP clients as a worked example.
// Everything is drawn on an 80×80 grid shown at 3×, then cut into sprites of at most 32×32.
// Usage: node tools/pomo-desk-mcp/showcase/balloons.cjs
const fs = require('fs');
const S = 3;

const grid = (w, h) => Array.from({ length: h }, () => Array(w).fill('.'));
const put = (g, x, y, c) => { x = Math.round(x); y = Math.round(y); if (g[y] && x >= 0 && x < g[0].length) g[y][x] = c; };
const rows = g => g.map(r => r.join(''));
const copy = g => g.map(r => r.slice());

// ---------- still landscape: far range, near range, pines. One sprite family, three slices. ----------
const LAND = { a: '#7a3f6e', b: '#97507a', c: '#4a2653', d: '#643161', e: '#241636', f: '#f2a672' };
const TOP = 36, HORIZON = 61;
const land = grid(80, HORIZON - TOP);
const ridge = (points) => x => {
  for (let i = 1; i < points.length; i++) {
    const [x0, y0] = points[i - 1], [x1, y1] = points[i];
    if (x <= x1) return Math.round(y0 + (y1 - y0) * (x - x0) / (x1 - x0));
  }
  return points.at(-1)[1];
};
const far = ridge([[0, 46], [9, 40], [17, 47], [24, 44], [34, 57], [45, 56], [56, 38], [64, 45], [70, 41], [79, 47]]);
const near = ridge([[0, 53], [12, 50], [22, 55], [31, 59], [47, 60], [52, 55], [61, 51], [72, 55], [79, 52]]);
for (let x = 0; x < 80; x++) {
  // light comes from the sun in the middle: the slope facing it is the warm one
  const lit = x < 40 ? far(x + 1) > far(x) : far(x - 1) > far(x);
  for (let y = far(x); y < HORIZON; y++) put(land, x, y - TOP, lit && y - far(x) < 5 ? 'b' : 'a');
  // a continuous rim of light on the high crests: it also covers the step down to the next column
  if (lit && far(x) < 52) for (let y = far(x); y <= Math.max(far(x), far(x < 40 ? x - 1 : x + 1) - 1); y++) put(land, x, y - TOP, 'f');
  const nearLit = x < 40 ? near(x + 1) > near(x) : near(x - 1) > near(x);
  for (let y = near(x); y < HORIZON; y++) put(land, x, y - TOP, nearLit && y - near(x) < 3 ? 'd' : 'c');
}
for (const [x, h] of [[2, 7], [6, 10], [10, 6], [14, 8], [66, 6], [70, 9], [74, 12], [78, 8]]) {
  for (let j = 0; j < h; j++) {
    const w = Math.floor((j % 4 + Math.floor(j / 3)) / 2);
    for (let i = -w; i <= w; i++) put(land, x + i, HORIZON - 1 - h + j - TOP, 'e');
  }
}
for (let x = 0; x < 80; x++) put(land, x, HORIZON - 1 - TOP, 'e');

// ---------- moving things ----------
const BALLOON = { k: '#3a1830', r: '#e2483d', R: '#a82c3c', w: '#fff0cf', W: '#e8b98c', y: '#ffd24a', o: '#f08a3c', b: '#8a4a2c', B: '#5a2c22' };
function balloon(flame) {
  const g = grid(15, 22);
  const half = [3, 4, 5, 6, 7, 7, 7, 7, 6, 6, 5, 4, 3, 2];
  half.forEach((w, y) => {
    for (let x = -w; x <= w; x++) {
      const stripe = Math.abs(x) <= 1 || Math.abs(x) >= 5;
      const shade = x > w / 2;
      put(g, 7 + x, y, stripe ? (shade ? 'R' : 'r') : (shade ? 'W' : 'w'));
    }
    put(g, 7 - w, y, 'k'); put(g, 7 + w, y, 'k');
  });
  for (let x = 5; x <= 9; x++) put(g, x, 14, 'k');
  for (const x of [5, 9]) { put(g, x, 15, 'B'); put(g, x, 16, 'B'); put(g, x, 17, 'B'); }
  put(g, 7, 15, 'y'); if (flame > 0) put(g, 7, 16, 'y'); if (flame > 1) { put(g, 6, 15, 'y'); put(g, 8, 15, 'y'); }
  for (let y = 18; y < 22; y++) for (let x = 5; x <= 9; x++) put(g, x, y, y === 18 || x === 9 ? 'B' : 'b');
  return rows(g);
}
function smallBalloon() {
  const g = grid(7, 11);
  [1, 2, 3, 3, 3, 2, 1].forEach((w, y) => { for (let x = -w; x <= w; x++) put(g, 3 + x, y, x === 0 ? 'y' : x > 0 ? 'T' : 't'); });
  put(g, 2, 7, 'B'); put(g, 4, 7, 'B');
  for (const y of [9, 10]) for (let x = 2; x <= 4; x++) put(g, x, y, 'B');
  return rows(g);
}
function cloud() {
  const g = grid(24, 7);
  for (const [cx, cy, r] of [[6, 4, 3], [12, 3, 4], [18, 4, 3]]) {
    for (let y = -r; y <= r; y++) for (let x = -r - 2; x <= r + 2; x++) {
      if ((x * x) / ((r + 2) * (r + 2)) + (y * y) / (r * r) <= 1 && cy + y < 6) put(g, cx + x, cy + y, 'p');
    }
  }
  for (let x = 2; x < 23; x++) if (g[5][x] === 'p') put(g, x, 5, 'q');
  return rows(g);
}
// four poses with a held glide: up, level, down, level
const bird = [
  ['k.....k', '.k...k.', '..kkk..', '.......'],
  ['.......', 'kk...kk', '..kkk..', '.......'],
  ['.......', '.......', '..kkk..', '.k...k.'],
  ['.......', 'kk...kk', '..kkk..', '.......']
];
// a glint grows, drifts a pixel and fades
const glint = [['...gg...'], ['..gggg..'], ['.gg..gg.'], ['...gg...']];
const star = [['.s.', 'sSs', '.s.'], ['...', '.S.', '...'], ['...', '.s.', '...'], ['...', '.S.', '...']];
function boat(lamp) {
  const g = grid(16, 10);
  for (let y = 0; y < 8; y++) put(g, 7, y, 'B');
  for (let y = 1; y < 7; y++) for (let x = 8; x <= 8 + Math.floor(y * 0.9); x++) put(g, x, y, x > 11 ? 'W' : 'w');
  for (let x = 1; x < 15; x++) put(g, x, 8, 'b');
  for (let x = 3; x < 13; x++) put(g, x, 9, 'B');
  put(g, 3, 7, lamp ? 'y' : 'o'); put(g, 3, 6, 'B');
  return rows(g);
}

const sprite = (pal, frames, fps) => {
  const used = Object.fromEntries(Object.entries(pal).filter(([key]) => frames.some(f => f.some(row => row.includes(key)))));
  return frames.length > 1 ? { fps, pal: used, frames } : { pal: used, px: frames[0] };
};
const cut = x0 => [rows(land.map(r => r.slice(x0, x0 + (x0 < 64 ? 32 : 16))))];
const sprites = {
  land0: sprite(LAND, cut(0)),
  land1: sprite(LAND, cut(32)),
  land2: sprite(LAND, cut(64)),
  balloon: sprite(BALLOON, [balloon(0), balloon(1), balloon(2), balloon(1)], 3),
  small: sprite({ t: '#3fb3a6', T: '#24776f', y: '#ffd24a', B: '#5a2c22' }, [smallBalloon()]),
  cloud: sprite({ p: '#e98a86', q: '#b85f80' }, [cloud()]),
  bird: sprite({ k: '#2a1636' }, bird, 4),
  glintA: sprite({ g: '#ffd58a' }, glint, 2),
  glintB: sprite({ g: '#e9866c' }, glint, 3),
  star: sprite({ s: '#8d7bb8', S: '#fff0cf' }, star, 1),
  boat: sprite(BALLOON, [boat(true), boat(true), boat(false), boat(true)], 2)
};

// ---------- layers, back to front ----------
const rect = (x, y, w, h, color) => ({ type: 'rect', x, y, w, h, color });
const at = (name, x, y, size = S) => ({ type: 'sprite', sprite: name, x, y, size });
const path = (name, size, period, keys) => ({ type: 'sprite', sprite: name, size, motion: { period, keys: keys.map(([t, x, y]) => ({ t, x, y })) } });
const layers = [
  // sunset sky: dark where the time sits, warm toward the horizon
  ...[[0, '#1d1640'], [66, '#2a1b4c'], [84, '#3d2157'], [100, '#582860'], [114, '#7d3466'], [126, '#a84568'], [138, '#cf5f62'], [150, '#ea8257'], [162, '#f7a95c']]
    .map(([y, color], i, all) => rect(0, y, 240, (all[i + 1]?.[0] ?? HORIZON * S) - y, color)),
  { type: 'circle', x: 120, y: 168, r: 27, color: '#ffd47a' },
  { type: 'circle', x: 120, y: 168, r: 19, color: '#ffe8ac' },
  at('star', 21, 12), at('star', 207, 72),
  path('cloud', 2, 60000, [[0, -60, 88], [60000, 252, 88]]),
  path('cloud', 3, 48000, [[0, 150, 104], [18000, 252, 104], [18100, -80, 104], [48000, 150, 104]]),
  at('land0', 0, TOP * S), at('land1', 96, TOP * S), at('land2', 192, TOP * S),
  // lake: darker toward the viewer, then the broken reflection of the sun
  rect(0, 183, 240, 15, '#8a3f66'), rect(0, 198, 240, 18, '#5c2d5c'), rect(0, 216, 240, 24, '#38204c'),
  rect(99, 185, 42, 3, '#ffd47a'), rect(105, 192, 30, 3, '#f7a95c'), rect(93, 201, 21, 3, '#cf5f62'), rect(123, 210, 24, 3, '#a84568'),
  at('glintA', 108, 195), at('glintB', 81, 189), at('glintA', 150, 204), at('glintB', 24, 201),
  // the boat crosses slowly and waits off screen
  path('boat', 2, 55000, [[0, -40, 192], [40000, 250, 192], [55000, 250, 192]]),
  // the balloons bob while they drift; the last key repeats the first so the loop has no jump
  path('small', 2, 32000, [[0, 24, 112], [8000, 34, 106], [16000, 46, 112], [24000, 34, 118], [32000, 24, 112]]),
  path('balloon', 3, 26000, [[0, 164, 88], [6500, 170, 80], [13000, 166, 90], [19500, 158, 84], [26000, 164, 88]]),
  // birds: a rare event, off screen most of the minute
  path('bird', 2, 40000, [[0, -20, 98], [9000, 252, 74], [40000, 252, 74]]),
  path('bird', 2, 40000, [[0, -38, 108], [9000, 252, 86], [40000, 252, 86]]),
  // time over the sky, with a dark copy 2 px below as its shadow
  { type: 'text', x: 122, y: 18, font: 'outfit', size: 52, align: 'center', color: '#120c2c', overlay: true, text: '{HH}:{MM}' },
  { type: 'text', x: 120, y: 16, font: 'outfit', size: 52, align: 'center', color: '#fff0cf', overlay: true, text: '{HH}:{MM}' },
  { type: 'text', x: 120, y: 70, font: 'pixel', size: 2, align: 'center', color: '#f2a672', text: '{WD} {DD} {MON}' },
  { type: 'text', x: 226, y: 211, font: 'pixel', size: 2, align: 'right', color: '#f2a672', text: '{FOCOS}/{META}' }
];

const face = { format: 2, id: 'balloons', name: 'Baloes ao entardecer', author: 'pomo-desk-mcp', bg: '#1d1640', sprites, layers };
const json = '{\n' + Object.entries(face).map(([key, value]) => '  ' + JSON.stringify(key) + ': ' + (
  key === 'layers' ? '[\n' + value.map(l => '    ' + JSON.stringify(l)).join(',\n') + '\n  ]'
    : key === 'sprites' ? '{\n' + Object.entries(value).map(([n, s]) => '    ' + JSON.stringify(n) + ': ' + JSON.stringify(s)).join(',\n') + '\n  }'
      : JSON.stringify(value))).join(',\n') + '\n}\n';
module.exports = json;
if (require.main === module) {
  fs.writeFileSync(__dirname + '/balloons.json', json);
  console.log(json.length, 'bytes', layers.length, 'layers', Object.keys(sprites).length, 'sprites');
}
