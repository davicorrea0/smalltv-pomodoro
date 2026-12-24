// Peças comuns das cenas em tela cheia: contorno automático, fatias alinhadas e o gato.
const NEVE = { k: '#0a0f24', w: '#eef3ff', n: '#c4d2ee', s: '#8da0cf', h: '#5168a3', H: '#34497f', y: '#ffd36b', o: '#f08a3c', r: '#b8383c', R: '#7a2433', b: '#4a2a21', B: '#7b4a30', e: '#a96c42' };
// desenha um objeto à parte, contorna com a cor k e cola na cena
function obj(c, fn, k = 'k', abaixo = true) {
  const m = new Map(), key = (x, y) => x + ',' + y;
  const P = (x, y, q) => { x = Math.round(x); y = Math.round(y); if (q) m.set(key(x, y), [x, y, q]); else m.delete(key(x, y)); };
  const R = (x, y, w, h, q) => { for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) P(x + i, y + j, q); };
  const H = (a, b, y, q) => { for (let x = a; x <= b; x++) P(x, y, q); };
  fn({ P, R, H, tem: (x, y) => m.has(key(x, y)) });
  if (k) for (const [x, y] of [...m.values()]) for (const [i, j] of [[1, 0], [-1, 0], [0, -1], ...(abaixo ? [[0, 1]] : [])]) if (!m.has(key(x + i, y + j))) c.P(x + i, y + j, k);
  for (const [x, y, q] of m.values()) c.P(x, y, q);
}
// letras de um desenho em linhas
const cola = (P, x, y, linhas) => linhas.forEach((l, j) => [...l].forEach((q, i) => q !== '.' && P(x + i, y + j, q)));
// fatia em faixas de linhas fixas x colunas de 32
function fatias(c, faixas, fixas = '', nome = 'c') { // fixas = letras que nunca são fundidas
  const L = []; let n = 0;
  const liso = (x, y) => c.cv[y][x] === null || (c.ground && y > c.ground.top && c.cv[y][x] === c.ground.k);
  for (const [ya, yb] of faixas) for (const [xa, xb] of [[0, 32], [32, 64], [64, 80]]) {
    let x0 = 99, y0 = 99, x1 = -1, y1 = -1;
    for (let y = ya; y < yb; y++) for (let x = xa; x < xb; x++) if (!liso(x, y)) { x0 = Math.min(x0, x); x1 = Math.max(x1, x); y0 = Math.min(y0, y); y1 = Math.max(y1, y); }
    if (x1 < 0) continue;
    const pal = {}, px = [];
    for (let y = y0; y <= y1; y++) { let s = ''; for (let x = x0; x <= x1; x++) { const q = liso(x, y) ? '.' : c.cv[y][x]; if (q !== '.') { if (!c.PAL[q]) throw Error('sem cor ' + q); pal[q] = c.PAL[q]; } s += q; } px.push(s); }
    // acima de 15 cores, junta o tom menos usado com o vizinho mais parecido (pouca área x pouca diferença)
    const rgb = h => [1, 3, 5].map(i => parseInt(h.slice(i, i + 2), 16));
    while (Object.keys(pal).length > 15) {
      const n1 = {}; for (const q of px.join('')) n1[q] = (n1[q] || 0) + 1;
      let m = [1e9];
      for (const i in pal) for (const j in pal) if (i !== j && !fixas.includes(i)) { const u = rgb(pal[i]), v = rgb(pal[j]), d = Math.hypot((u[0] - v[0]) * .8, u[1] - v[1], (u[2] - v[2]) * .6) ** 2 * n1[i]; if (d < m[0]) m = [d, i, j]; }
      px.forEach((l, i) => px[i] = l.split(m[1]).join(m[2])); delete pal[m[1]];
    }
    c.sprites[nome + n] = { pal, px }; L.push({ type: 'sprite', sprite: nome + n++, size: 3, x: x0 * 3, y: y0 * 3 });
  }
  return L;
}
// disco em retângulos sobre a grade (não gasta sprite)
function disco(cx, cy, r, color, when) {
  const w = []; for (let y = -Math.floor(r); y <= r; y++) w.push([y, Math.floor(Math.sqrt(r * r - y * y))]);
  const L = [], vistos = new Set();
  for (const [y, q] of w) if (y <= 0 && !vistos.has(q)) { vistos.add(q); L.push({ type: 'rect', x: (cx - q) * 3, y: (cy + y) * 3, w: (2 * q + 1) * 3, h: (-2 * y + 1) * 3, color, ...(when ? { when } : {}) }); }
  return L;
}
const GATO = ['.o.....o.', '.oo...oo.', '.ooooooo.', '.ohodoDo.', '.ohododD.', '.ooooooD.', '..ooooD..', '..oooooD.', '.ohodooD.', '.ohooodDD', 'ohoddooDD', 'ohoooooDD', 'oooooooDD'];
const PGATO = { o: '#f08a3c', h: '#ffb56a', d: '#c25a2a', D: '#a8452a', k: '#0a0f24' };
function rabo(P, f) { // quatro poses: a base fica, a ponta atrasa
  const pt = [[[0, 5], [1, 5], [2, 5], [3, 4], [4, 3], [4, 2]], [[0, 5], [1, 5], [2, 5], [3, 5], [4, 4], [5, 3]], [[0, 5], [1, 5], [2, 5], [3, 5], [4, 5], [5, 4]], [[0, 5], [1, 5], [2, 5], [3, 5], [4, 4], [4, 3]]][f];
  for (const [x, y] of pt) for (const [i, j] of [[0, -1], [0, 1], [1, 0], [0, 0]]) P(x + i, y + j, 'k');
  pt.forEach(([x, y], i) => P(x, y, i > 4 ? 'h' : i > 2 ? 'o' : 'D'));
}
// pinheiro em camadas, luz do lado indicado (1 = direita)
function pinho(c, cx, base, h, luz, q = ['G', 'l', 'L']) {
  obj(c, o => { for (let t = 0; t < 4; t++) { const th = Math.ceil(h / 4) + 2, top = base - h + t * (th - 3), mw = 2 + t * 1.5; for (let j = 0; j < th; j++) { const w = Math.round(j / (th - 1) * mw); for (let i = -w; i <= w; i++) o.P(cx + i, top + j, i * luz > 0 ? (j === th - 1 ? q[2] : q[1]) : q[0]); } } });
  c.R(cx - 1, base + 1, 2, 2, 'k');
}
const gatoCores = GATO.map(l => l.replace(/h/g, 'u').replace(/o/g, 'O'));
module.exports = { pinho, gatoCores, NEVE, obj, cola, fatias, disco, GATO, PGATO, rabo };
