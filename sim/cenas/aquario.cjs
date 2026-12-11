// Aquário: fundo do mar em tela cheia, raios de luz, corais, algas, peixes cruzando devagar e bolhas.
const { cena, slice, backLayers, anim, path, loop, clock, text, write, DATE, FOCOS, original, saida } = require('./cena.cjs');
const c = cena({
  pal: {
    l: '#2d7fb8', L: '#3f96cc', // luz
    a: '#e8cf94', A: '#c9a86a', z: '#a38450', // areia
    k: '#0b2238', // contorno
    g: '#2a7a4a', G: '#5cc47a', d: '#123c30', // algas
    c: '#f07a6a', C: '#ff9e86', o: '#b84a5a', // coral
    p: '#7a5aa8', P: '#a684d4', // coral roxo
    r: '#5a6a7a', R: '#7d8e9e', // pedras
  },
});
c.gradient('#2a78b4', '#0c2f5c', [0, 10, 20, 30, 40, 50, 60]);
const { P, H, disc } = c;
const rnd = c.rng(3);
// raios largos que somem para baixo (pontilhado cada vez mais ralo); começam abaixo da data
for (const [x0, w] of [[6, 9], [34, 6], [56, 10]]) for (let y = 34; y < 62; y++) for (let i = 0; i < w; i++) {
  const x = x0 + i + Math.round((y - 34) * 0.5), dens = 1 - (y - 34) / 30, edge = Math.min(i, w - 1 - i);
  if ((x * 7 + y * 13) % 10 < dens * (edge > 1 ? 7 : 3)) P(x, y, y < 44 ? 'L' : 'l');
}
// areia com ondulações
c.floor(67, 'a');
for (let x = 0; x < 80; x++) { const t = 65 + Math.round(Math.sin(x * 0.18) * 1.2 + Math.sin(x * 0.07) * 1.0); for (let y = t; y < 67; y++) P(x, y, 'a'); P(x, t, 'A'); }
for (let i = 0; i < 30; i++) { const x = rnd() * 76 | 0, y = 69 + (rnd() * 10 | 0); H(x, x + 2, y, 'A'); P(x + 1, y + 1, 'z'); }
// pedra com contorno e musgo
const rock = (cx, cy, rx, ry) => { for (let y = -ry - 1; y <= ry; y++) for (let x = -rx - 1; x <= rx + 1; x++) { const d = (x / rx) ** 2 + (y / ry) ** 2; if (d <= 1) P(cx + x, cy + y, y < -ry * 0.3 && x < rx * 0.3 ? 'R' : 'r'); else if (d <= 1.35 && y <= 0) P(cx + x, cy + y, 'k'); } };
rock(64, 66, 7, 5); rock(73, 67, 4, 3);
for (const [x, y] of [[61, 61], [62, 61], [66, 62], [72, 64]]) P(x, y, 'G');
// coral-árvore vermelho
const coral = (x0, y0, len, ang, depth) => { if (depth === 0 || len < 1.5) return; let x = x0, y = y0; for (let i = 0; i < len; i++) { x += Math.cos(ang); y -= Math.sin(ang); P(x, y, 'c'); P(x + 1, y, depth > 2 ? 'o' : 'c'); } P(x, y - 1, 'C'); coral(x, y, len * 0.7, ang + 0.5, depth - 1); coral(x, y, len * 0.65, ang - 0.55, depth - 1); };
coral(15, 67, 5, Math.PI / 2, 4); coral(22, 67, 3.5, Math.PI / 2 + 0.2, 3);
// coral-cérebro roxo
for (let y = -5; y <= 0; y++) for (let x = -6; x <= 6; x++) { const d = (x / 6) ** 2 + (y / 5) ** 2; if (d <= 1) P(46 + x, 67 + y, Math.sin(x * 1.3 + Math.abs(y) * 0.9) > 0.3 ? 'P' : 'p'); else if (d <= 1.3) P(46 + x, 67 + y, 'k'); }
// estrela-do-mar e concha
for (const [dx, dy] of [[0, -2], [-2, -1], [2, -1], [-1, 1], [1, 1], [0, 0], [0, -1], [-1, 0], [1, 0]]) P(70 + dx, 75 + dy, dx === 0 && dy <= 0 ? 'C' : 'c');
H(9, 11, 75, 'C'); H(8, 12, 76, 'c');
// algas: as altas balançam (sprite de 4 quadros), as baixas ficam na cena parada
const kelp = (Pp, x, base, h, ph, sway) => { for (let j = 0; j < h; j++) { const xx = x + Math.round(Math.sin(j * 0.35 + ph) * 1.3 + sway * (j / h) ** 1.5); Pp(xx, base - j, j % 4 === 0 ? 'G' : 'g'); Pp(xx + 1, base - j, 'd'); if (j % 4 === 2) { Pp(xx - 1, base - j, 'G'); Pp(xx - 2, base - j - 1, 'G'); } if (j % 4 === 0 && j > 2) { Pp(xx + 2, base - j, 'd'); Pp(xx + 3, base - j - 1, 'g'); } } };
kelp(P, 28, 66, 12, 0.7, 0); kelp(P, 71, 66, 12, 0.3, 0);
const tiles = slice(c);

// alga alta: 4 quadros a 2 fps, a ponta vai e volta (a base fica parada)
anim(c, 'alga', 9, 27, 4, 2, { g: '#2a7a4a', G: '#5cc47a', d: '#123c30' }, (Pp, f) => kelp(Pp, 4, 26, 26, 0, [0, 1.2, 0, -1.2][f]));

// peixes com cauda que bate (4 quadros) e barbatana; desenhados com a cabeça para a direita
function peixe(W, H, pal, body, f, flip) {
  const g = Array.from({ length: H }, () => Array(W).fill(null)), p = (x, y, k) => { x = Math.round(x); y = Math.round(y); if (x >= 0 && y >= 0 && x < W && y < H) g[y][x] = k; };
  const cy = (H - 1) / 2, tail = [0, 1, 0, -1][f];
  // cauda em leque, presa ao corpo, que balança para cima e para baixo
  for (let i = 0; i < 4; i++) for (let j = -1 - i * 0.6; j <= 1 + i * 0.6; j++) p(3 - i, cy + j + tail * (i / 3), body.t);
  // corpo
  for (let y = 0; y < H; y++) for (let x = 3; x < W; x++) { const dx = (x - (W + 2) / 2) / ((W - 3) / 2), dy = (y - cy) / (H / 2 - 0.3); if (dx * dx + dy * dy <= 1) p(x, y, body.c(x, y, dx, dy)); }
  // barbatana de cima e peitoral (a peitoral abre e fecha)
  p(W / 2, 0, body.t); p(W / 2 + 1, 0, body.t); p(W / 2 - 1, 1, body.t);
  if (f % 2 === 0) p(W / 2 + 1, cy + 1.5, body.t);
  // olho
  p(W - 3, cy - 1, 'e'); 
  const out = g.map(r => r.slice());
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) if (!g[y][x] && [[1, 0], [-1, 0], [0, 1], [0, -1]].some(([a, b]) => g[y + b]?.[x + a])) out[y][x] = 'k';
  return flip ? out.map(r => r.reverse()) : out;
}
const fishAnim = (name, W, H, pal, body, flip = false) => anim(c, name, W, H, 4, 4, pal, (Pp, f) => peixe(W, H, pal, body, f, flip).forEach((r, y) => r.forEach((k, x) => k && Pp(x, y, k))));
const PALHACO = { k: '#0b2238', o: '#ff8a2a', O: '#d0601a', w: '#ffffff', e: '#0b2238' };
const palhacoBody = { t: 'O', c: (x, y, dx) => (Math.abs(dx - 0.45) < 0.13 || Math.abs(dx + 0.15) < 0.13) ? 'w' : 'o' };
fishAnim('palhaco', 14, 8, PALHACO, palhacoBody);
const AZUL = { k: '#0b2238', b: '#2f6ae0', B: '#6aa0ff', n: '#13286a', y: '#ffd23a', e: '#0b2238' };
const azulBody = { t: 'y', c: (x, y, dx, dy) => dy < -0.4 ? 'B' : (dx > -0.5 && dx < 0.4 && Math.abs(dy - 0.1) < 0.28 + dx * 0.2) ? 'n' : 'b' };
fishAnim('azul', 16, 9, AZUL, azulBody);
// cardume de 6 peixinhos nadando para a esquerda, cada um com a cauda defasada, num sprite só (4 quadros a 5 fps)
{
  const W = 30, H = 15, pos = [[2, 1], [11, 3], [20, 0], [6, 7], [16, 9], [25, 6], [10, 12]];
  anim(c, 'cardume', W, H, 4, 5, { k: '#0b2238', s: '#9fd8ff', S: '#5fa8e8', e: '#0b2238' }, (Pp, f) => pos.forEach(([x, y], i) => {
    const tail = [0, 1, 0, -1][(f + i) % 4];
    // corpo 5x3 com cabeça à esquerda; cauda de 2 pontos à direita que bate
    for (let j = 0; j < 3; j++) for (let i2 = 0; i2 < 5; i2++) Pp(x + i2, y + j, j === 0 ? 'S' : 's');
    Pp(x, y, null); Pp(x, y + 2, null); Pp(x + 4, y, null); Pp(x + 4, y + 2, null);
    Pp(x + 5, y + 1 + tail, 'S'); Pp(x + 6, y + 1 + tail * 2, 'S'); Pp(x + 6, y + 1, 'S');
    Pp(x + 1, y + 1, 'k');
  }));
}
fishAnim('dourado', 14, 8, { k: '#3a2a08', y: '#ffd23a', Y: '#fff2a0', o: '#e0a020', e: '#3a2a08' }, { t: 'o', c: (x, y, dx, dy) => dy < -0.3 ? 'Y' : 'y' });
anim(c, 'bolhas', 5, 14, 4, 3, { w: '#cfefff', b: '#7fc4ee' }, (P, f) => { const sw = [0, 1, 0, -1][f]; P(2 + sw, 0, 'w'); P(2 - sw, 4, 'b'); P(1 + sw, 7, 'w'); P(2 - sw, 10, 'b'); P(1 + sw, 13, 'w'); P(3 - sw, 2, 'b'); });

const L = [...backLayers(c), ...tiles];
for (const [x, y] of [[0, 120], [214, 126]]) L.push({ type: 'sprite', sprite: 'alga', size: 3, x, y });
// peixes nadam como peixes: entram, aceleram, param um pouco (cauda ainda batendo), sobem ou descem e seguem.
// Cada um espera fora da tela e volta ao começo por fora dela (o salto no fim do ciclo é invisível); nunca há mais
// de dois na água ao mesmo tempo.
const swim = (sprite, period, pts) => ({ type: 'sprite', sprite, size: 3, x: 0, y: 0, motion: { period, keys: pts.map(([t, x, y]) => ({ t, x, y })) } });
L.push(swim('azul', 32000, [[0, -50, 118], [5000, 60, 110], [8500, 84, 114], [13000, 170, 104], [17000, 260, 108], [32000, 260, 108]]));
L.push(swim('palhaco', 28000, [[0, -44, 152], [4000, 40, 146], [7500, 58, 150], [13000, 260, 140], [28000, 260, 140]]));
L.push(swim('cardume', 36000, [[0, 260, 96], [14000, 260, 96], [20000, 170, 104], [26000, 90, 98], [32000, -100, 106], [36000, -100, 106]]));
L.push({ type: 'sprite', sprite: 'dourado', size: 3, x: 0, y: 0, when: 'goal', motion: loop([[96, 128], [110, 124], [124, 128], [110, 132]], 9000) });
// três fios de bolhas, de tamanhos e velocidades diferentes
L.push({ type: 'sprite', sprite: 'bolhas', size: 3, x: 0, y: 0, motion: path(186, 180, 192, 80, 7000, 0.3, 3) });
L.push({ type: 'sprite', sprite: 'bolhas', size: 2, x: 0, y: 0, motion: path(42, 188, 38, 110, 9000, 0.7, 2) });
L.push(...clock({ x: 120, y: 14, color: '#f2f8ff', shadow: '#0a2340' }));
L.push(text(120, 76, '#d6ecff', DATE));
L.push(text(120, 222, '#5a4420', FOCOS));
write(c, { id: 'aquario', name: 'Aquário', name_en: 'Aquarium', author: 'davicorrea0',
  desc: 'Fundo do mar em pixel art com corais, algas e peixes passando; bata a meta do dia e aparece o peixe dourado',
  desc_en: 'A pixel art seabed with corals, seaweed and fish swimming by; hit your daily goal and the golden fish shows up',
  bg: c.bands[0][1] }, L, saida('aquario'));
