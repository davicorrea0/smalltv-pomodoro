// Biblioteca de cenas em tela cheia para pacotes de mostrador (formato 2).
// A cena é desenhada numa grade lógica N x N (escala S: 80 x 3 = 240 px) com letras de uma paleta; o que é "liso"
// (céu em faixas, chão de uma cor) fica com retângulos e o resto é fatiado em sprites de até 32x32.
// Uso: node sim/cenas/<id>.cjs [saída.json]   (sem argumento, regrava faces/<id>.json; a prévia .png é à parte)
const fs = require('fs');
const caminho = require('path');
const { execFileSync } = require('child_process');

// O pacote de antes da renovação (commit 37e7226 do main), de onde as cenas tiram o protagonista original
// (sprites, posições e textos). ORIG=caminho.json usa outro arquivo.
const ANTES = '37e7226';
function original(id) {
  if (process.env.ORIG) return JSON.parse(fs.readFileSync(process.env.ORIG, 'utf8'));
  return JSON.parse(execFileSync('git', ['show', ANTES + ':faces/' + id + '.json'], { cwd: caminho.join(__dirname, '..', '..'), encoding: 'utf8', maxBuffer: 1 << 22 }));
}
// Saída: o primeiro argumento ou faces/<id>.json do repositório.
const saida = id => process.argv[2] || caminho.join(__dirname, '..', '..', 'faces', id + '.json');

function cena(opt = {}) {
  const N = opt.N || 80, S = opt.S || 3;
  const cv = Array.from({ length: N }, () => Array(N).fill(null));
  const c = {
    N, S, cv, PAL: opt.pal || {}, sprites: {}, layers: [], bands: [], ground: null,
    P(x, y, k) { x = Math.round(x); y = Math.round(y); if (x >= 0 && y >= 0 && x < N && y < N && k) cv[y][x] = k; },
    R(x, y, w, h, k) { for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) c.P(x + i, y + j, k); },
    H(x0, x1, y, k) { for (let x = Math.min(x0, x1); x <= Math.max(x0, x1); x++) c.P(x, y, k); },
    V(x, y0, y1, k) { for (let y = Math.min(y0, y1); y <= Math.max(y0, y1); y++) c.P(x, y, k); },
    get(x, y) { return y >= 0 && y < N && x >= 0 && x < N ? cv[y][x] : null; },
    disc(cx, cy, r, fn) { for (let y = Math.floor(cy - r - 1); y <= cy + r + 1; y++) for (let x = Math.floor(cx - r - 1); x <= cx + r + 1; x++) { const dx = x - cx, dy = y - cy, d = Math.sqrt(dx * dx + dy * dy); if (d <= r) { const k = typeof fn === 'function' ? fn(dx, dy, d, x, y) : fn; if (k) c.P(x, y, k); } } },
    // faixas de céu: [[linha, '#cor'], ...] (a primeira vira o bg do pacote)
    sky(rows) { c.bands = rows; },
    gradient(a, b, rows, gamma = 1.3) {
      const h = s => [1, 3, 5].map(i => parseInt(s.slice(i, i + 2), 16)), A = h(a), B = h(b);
      c.bands = rows.map((r, i) => { const t = Math.pow(i / (rows.length - 1), gamma); return [r, '#' + A.map((v, k) => Math.round(v + (B[k] - v) * t).toString(16).padStart(2, '0')).join('')]; });
    },
    // chão liso: a partir da linha top, cor da letra k (pixels iguais a k abaixo de top ficam transparentes)
    floor(top, k) { c.ground = { top, k }; c.R(0, top, N, N - top, k); },
    rng(seed) { let r = seed; return () => (r = (r * 1103515245 + 12345) & 0x7fffffff) / 0x7fffffff; },
  };
  return c;
}

function flatFn(c) { return (x, y) => c.cv[y][x] === null || (c.ground && y > c.ground.top && c.cv[y][x] === c.ground.k); }

// fatia a cena parada em sprites (prefixo nome) e devolve as camadas
function slice(c, name = 'cena') {
  const { N, S, cv } = c, flat = flatFn(c), tiles = [];
  let top = N; for (let y = 0; y < N && top === N; y++) for (let x = 0; x < N; x++) if (!flat(x, y)) { top = y; break; }
  const cols = []; for (let x = 0; x < N; x += 32) cols.push([x, Math.min(N, x + 32)]);
  let i = 0;
  for (let y0 = top; y0 < N; y0 += 32) for (const [x0, x1] of cols) {
    const y1 = Math.min(N, y0 + 32);
    let bx0 = 1e9, by0 = 1e9, bx1 = -1, by1 = -1;
    for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) if (!flat(x, y)) { bx0 = Math.min(bx0, x); by0 = Math.min(by0, y); bx1 = Math.max(bx1, x); by1 = Math.max(by1, y); }
    if (bx1 < 0) continue;
    const used = new Set(), px = [];
    for (let y = by0; y <= by1; y++) { let s = ''; for (let x = bx0; x <= bx1; x++) { const k = flat(x, y) ? '.' : cv[y][x]; if (k !== '.') used.add(k); s += k; } px.push(s); }
    if (used.size > 15) throw new Error(`${name}${i}: ${used.size} cores (máx. 15)`);
    const pal = {}; for (const k of [...used].sort()) { if (!c.PAL[k]) throw new Error('cor sem paleta: ' + k); pal[k] = c.PAL[k]; }
    const nm = name + i++;
    c.sprites[nm] = { pal, px };
    tiles.push({ type: 'sprite', sprite: nm, size: S, x: bx0 * S, y: by0 * S });
  }
  return tiles;
}

// camadas de fundo: faixas do céu e chão
function backLayers(c) {
  const L = [], S = c.S, end = c.ground ? c.ground.top : c.N;
  for (let i = 1; i < c.bands.length; i++) {
    const yA = c.bands[i][0] * S, yB = (i + 1 < c.bands.length ? c.bands[i + 1][0] : end) * S;
    if (yB > yA) L.push({ type: 'rect', x: 0, y: yA, w: 240, h: yB - yA, color: c.bands[i][1] });
  }
  if (c.ground) L.push({ type: 'rect', x: 0, y: c.ground.top * S, w: 240, h: 240 - c.ground.top * S, color: c.PAL[c.ground.k] });
  return L;
}

// sprite animado a partir de uma função que desenha cada quadro numa grade w x h
function anim(c, name, w, h, nf, fps, pal, draw) {
  const frames = [];
  for (let f = 0; f < nf; f++) {
    const g = Array.from({ length: h }, () => Array(w).fill('.'));
    const P = (x, y, k) => { x = Math.round(x); y = Math.round(y); if (x >= 0 && y >= 0 && x < w && y < h && k) g[y][x] = k; };
    draw(P, f, g);
    frames.push(g.map(r => r.join('')));
  }
  c.sprites[name] = nf > 1 ? { fps, pal, frames } : { pal, px: frames[0] };
}

// caminho de motion que entra e sai pela tela, com fase inicial (0..1) e um balanço lateral
function path(x0, y0, x1, y1, period, phase = 0, sway = 0, swayAxis = 'x') {
  const at = t => { const u = t / period; return [x0 + (x1 - x0) * u, y0 + (y1 - y0) * u]; };
  const ta = Math.round(period * (1 - phase));
  const pos = (u, t) => { const s = sway * Math.sin(t / period * Math.PI * 2); return swayAxis === 'x' ? [Math.round(x0 + (x1 - x0) * u + s), Math.round(y0 + (y1 - y0) * u)] : [Math.round(x0 + (x1 - x0) * u), Math.round(y0 + (y1 - y0) * u + s)]; };
  const k = (t, u) => { const [x, y] = pos(u, t); return { t, x, y }; };
  if (phase === 0) return { period, keys: [k(0, 0), k(period, 1)] };
  return { period, keys: [k(0, phase), k(ta, 1), k(ta + 1, 0), k(period, phase)] };
}
// caminho fechado (ida e volta suave) por pontos [[x,y],...] com tempos iguais
function loop(points, period) {
  const n = points.length, keys = points.map(([x, y], i) => ({ t: Math.round(period * i / n), x, y }));
  keys.push({ t: period, x: points[0][0], y: points[0][1] });
  return { period, keys };
}

function clock(o) {
  const L = [], size = o.size || 52, font = o.font || 'outfit';
  if (o.shadow) L.push({ type: 'text', x: o.x + 2, y: o.y + 2, font, size, align: o.align || 'center', color: o.shadow, overlay: true, text: '{HH}:{MM}' });
  L.push({ type: 'text', x: o.x, y: o.y, font, size, align: o.align || 'center', color: o.color, overlay: true, text: '{HH}:{MM}' });
  return L;
}
const DATE = '{WD} {DD} {MON}  {TEMP}°';
const FOCOS = { pt: '{FOCOS}/{META} focos', en: '{FOCOS}/{META} done', es: '{FOCOS}/{META} focos' };
function text(x, y, color, t, align = 'center', size = 2) { return { type: 'text', x, y, font: 'pixel', size, align, color, text: t }; }

function write(c, meta, layers, out) {
  const pack = { format: 2, ...meta, sprites: c.sprites, layers };
  let raw = 0;
  for (const k in c.sprites) { const s = c.sprites[k], fr = s.frames || [s.px]; raw += 34 + fr.length * Math.ceil(fr[0].length * fr[0][0].length / 2); if (Object.keys(s.pal).length > 15) throw new Error('paleta > 15: ' + k); if (fr[0].length > 32 || fr[0][0].length > 32) throw new Error('sprite > 32: ' + k); }
  const txt = JSON.stringify(pack);
  fs.writeFileSync(out, txt);
  const mot = layers.filter(l => l.motion).length, maxf = Math.max(...Object.values(c.sprites).map(s => (s.frames || [1]).length));
  const r = { camadas: layers.length, sprites: Object.keys(c.sprites).length, raw, motion: mot, quadros: maxf, bytes: Buffer.byteLength(txt) };
  const bad = r.camadas > 48 || r.sprites > 12 || raw > 8192 || mot > 12 || maxf > 16 || r.bytes > 24576;
  console.log(meta.id, JSON.stringify(r), bad ? 'ESTOURA' : 'ok');
  if (bad) process.exitCode = 1;
  return r;
}

module.exports = { original, saida, cena, slice, backLayers, anim, path, loop, clock, text, write, DATE, FOCOS };
