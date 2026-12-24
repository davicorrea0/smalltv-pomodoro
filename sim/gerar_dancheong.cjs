// Gera faces/dancheong.json: tarde calma de inspiração coreana, desenhada do zero (formato 1, sem firmware novo).
// Faixa geométrica na paleta do dancheong (verde-azulado, vermelho, amarelo, azul, branco; só losangos e faixas, sem
// motivos religiosos), um grou que bate as asas, a hora em creme e uma janela de treliça (changsal) com papel que
// acende à noite. Sem texto fixo em coreano; {WD}/{MO}/{DD} saem no idioma do relógio (com o pacote coreano, "수").
// Uso: node sim/gerar_dancheong.cjs   (depois sh sim/build.sh para a prévia e o catálogo)
const fs = require('fs'), path = require('path');

const grid = (w, h) => Array.from({ length: h }, () => Array(w).fill('.'));
const rows = g => g.map(r => r.join(''));
const put = (g, x, y, c) => { if (y >= 0 && y < g.length && x >= 0 && x < g[0].length) g[y][x] = c; };

const BG = '#12211f';
// ---------- faixa (16 x 16), repetida 8 vezes: listras e losango em degraus de cor ----------
function faixa() {
  const g = grid(16, 16);
  for (let x = 0; x < 16; x++) {
    g[0][x] = 'k'; g[1][x] = 'G'; g[2][x] = 'G'; g[3][x] = 'w';
    g[12][x] = 'w'; g[13][x] = 'G'; g[14][x] = 'G'; g[15][x] = 'k';
  }
  for (let y = 4; y <= 11; y++) for (let x = 0; x < 16; x++) {
    const d = Math.abs(x - 7.5) + Math.abs(y - 7.5);  // losango centrado no ladrilho
    g[y][x] = d <= 1.5 ? 'w' : d <= 2.5 ? 'y' : d <= 3.5 ? 'r' : d <= 4.5 ? 'k' : 'b';
  }
  return rows(g);
}

// ---------- grou em voo (28 x 16), visto de lado indo para a esquerda: asa em cima, no meio e embaixo ----------
function grou(tipX, tipY) {
  const g = grid(28, 16);
  for (let x = 9; x <= 20; x++) for (let y = 7; y <= 11; y++)  // corpo
    if (((x - 14.5) / 6) ** 2 + ((y - 9) / 2.3) ** 2 <= 1) put(g, x, y, y >= 10 ? 'g' : 'w');
  for (let x = 4; x <= 9; x++) put(g, x, 8, 'n'), put(g, x, 7 + (x < 6 ? 0 : 1), 'n');  // pescoço preto esticado
  put(g, 2, 7, 'n'); put(g, 3, 7, 'n'); put(g, 2, 8, 'n'); put(g, 3, 8, 'n'); put(g, 3, 6, 'R'); put(g, 2, 6, 'R');  // cabeça e coroa
  put(g, 0, 8, 'y'); put(g, 1, 8, 'y');  // bico
  for (let x = 20; x <= 27; x++) put(g, x, 10, 'k');  // pernas para trás
  put(g, 21, 9, 'n'); put(g, 22, 9, 'n');  // cauda escura
  // asa larga: quadrilátero da raiz (x 10..19 na linha 8) até a ponta (tipX-2..tipX+7 na linha tipY); ponta preta
  const A = [10, 8], B = [19, 8], C = [tipX + 7, tipY], D = [tipX - 2, tipY];
  const dentro = (px, py) => {
    const q = [A, B, C, D];
    let s = 0;
    for (let k = 0; k < 4; k++) {
      const [x1, y1] = q[k], [x2, y2] = q[(k + 1) % 4];
      const c = (x2 - x1) * (py - y1) - (y2 - y1) * (px - x1);
      if (c !== 0) { if (s && Math.sign(c) !== s) return false; s = Math.sign(c); }
    }
    return true;
  };
  for (let y = 0; y < 16; y++) for (let x = 0; x < 28; x++) if (dentro(x, y)) {
    const t = Math.abs(y - 8) / Math.max(1, Math.abs(tipY - 8));
    put(g, x, y, t > 0.7 ? 'n' : t > 0.55 ? 'g' : 'w');
  }
  return rows(g);
}
const ASAS = [[16, 0], [18, 3], [19, 6], [18, 11], [17, 14], [19, 10]];

const pack = {
  format: 1,
  id: 'dancheong',
  name: 'Dancheong',
  name_en: 'Dancheong',
  name_es: 'Dancheong',
  desc: 'Tarde calma: faixa nas cores do dancheong, grou e janela que acende à noite',
  desc_en: 'Calm afternoon: dancheong-colored band, a crane and a window that lights up at night',
  desc_es: 'Tarde tranquila: franja en colores dancheong, una grulla y una ventana que se enciende de noche',
  author: 'davicorrea0',
  bg: BG,
  sprites: {
    faixa: { pal: { k: '#1d2b2a', G: '#2f8f83', w: '#efe6d2', y: '#e8b84a', r: '#c8402c', b: '#2b5c8a' }, px: faixa() },
    grou: { fps: 3, pal: { w: '#efe6d2', g: '#b9b3a3', n: '#22262a', k: '#4a4a46', R: '#d8352a', y: '#c9a46a' }, frames: ASAS.map(([x, y]) => grou(x, y)) },
  },
  layers: [
    ...[0, 1, 2, 3, 4, 5, 6, 7].map(i => ({ type: 'sprite', sprite: 'faixa', x: i * 32 - 4, y: 0, size: 2 })),
    { type: 'rect', x: 0, y: 32, w: 240, h: 2, color: '#c8402c' },
    { type: 'text', x: 20, y: 46, font: 'pixel', size: 2, color: '#e8b84a', text: '{WD}' },
    { type: 'text', x: 220, y: 46, font: 'pixel', size: 2, align: 'right', color: '#efe6d2', text: '{MO}.{DD}' },
    { type: 'sprite', sprite: 'grou', x: 92, y: 38, size: 2 },
    { type: 'text', x: 120, y: 76, font: 'outfit', size: 60, align: 'center', color: '#efe6d2', text: '{HH}:{MM}' },
    { type: 'rect', x: 20, y: 148, w: 200, h: 2, color: '#2f8f83' },
    { type: 'mascot', x: 20, y: 160, size: 2, mood: 'auto' },
    { type: 'text', x: 58, y: 166, font: 'pixel', size: 3, color: '#efe6d2', text: '{FOCOS}' },
    { type: 'weather', x: 34, y: 212, size: 5, when: 'weather' },
    { type: 'text', x: 54, y: 205, font: 'pixel', size: 2, color: '#c9d6cf', text: '{TEMP}°', when: 'weather' },
    // janela changsal: moldura de madeira, papel claro de dia e aceso à noite, treliça por cima
    { type: 'rect', x: 140, y: 158, w: 82, h: 68, r: 2, color: '#6b4226' },
    { type: 'rect', x: 144, y: 162, w: 74, h: 60, color: '#d9ceb4', when: 'day' },
    { type: 'rect', x: 144, y: 162, w: 74, h: 60, color: '#f0bd62', when: 'night' },
    ...[162, 180, 199].map(x => ({ type: 'line', x: x, y: 162, x2: x, y2: 221, size: 2, color: '#6b4226' })),
    ...[181, 201].map(y => ({ type: 'line', x: 144, y: y, x2: 217, y2: y, size: 2, color: '#6b4226' })),
  ],
};
const out = path.join(__dirname, '..', 'faces', 'dancheong.json');
fs.writeFileSync(out, JSON.stringify(pack) + '\n');
console.log(out, fs.statSync(out).size, 'bytes');
