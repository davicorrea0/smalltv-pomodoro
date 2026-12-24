// Virada: fogos sobre a baía, morros, veleiro, coqueiro e dois gatos na areia.
const { cena, backLayers, anim, clock, text, write, saida, DATE, FOCOS } = require('./cena.cjs');
const { NEVE, obj, cola, fatias, PGATO, rabo, gatoCores } = require('./pecas.cjs');
const c = cena({ pal: { ...NEVE, m: '#33235c', M: '#5c3f86', q: '#251a48', a: '#2a2560', A: '#54458f', i: '#c86a86', j: '#7b5a78', J: '#a07f8c', t: '#5c4263', g: '#1f5a50', G: '#3a8a62', L: '#86c878', O: '#f08a3c', u: '#ffb56a', d: '#c25a2a', D: '#a8452a' } });
const { P, R, H } = c, rnd = c.rng(3);
c.gradient('#0d0b2c', '#8a4676', [0, 9, 18, 26, 33, 39, 44, 49, 53], 1.7);
// morros: um pão de açúcar alto e serras baixas; filete claro à esquerda
const alt = x => Math.max(6 * Math.exp(-(((x - 46) / 7) ** 2)) + (Math.abs(x - 64) < 11 ? 15 * Math.pow(Math.max(0, 1 - ((x - 64) / 10.5) ** 2), .62) : 0), 3 + 2 * Math.sin(x * .16 + 1) + 1.2 * Math.sin(x * .39));
for (let x = 0; x < 80; x++) { const t = Math.round(57 - alt(x)), sobe = alt(x + 1) > alt(x) + .05; for (let y = t; y < 58; y++) P(x, y, y === t ? 'M' : sobe && y - t < 4 ? 'M' : y - t < 7 ? 'm' : 'q'); }
// cidade na orla
for (let x = 0; x < 54; x += 2 + (rnd() * 2 | 0)) { const h = 2 + (rnd() * 4 | 0); R(x, 58 - h, 2, h, 'k'); if (rnd() < .8) P(x, 57 - (rnd() * (h - 1) | 0), rnd() < .6 ? 'y' : 'o'); }
for (let x = 1; x < 80; x += 3) P(x, 57, x % 2 ? 'y' : 'o');
H(0, 79, 58, 'k');
R(0, 59, 80, 11, 'a');
for (let x = 1; x < 80; x += 3) { P(x, 59, 'i'); if (x % 2) P(x, 60, 'A'); }
for (const [x, y, w, k] of [[20, 61, 7, 'A'], [34, 62, 9, 'i'], [30, 64, 13, 'A'], [60, 61, 8, 'A'], [52, 64, 8, 'i'], [35, 66, 7, 'i'], [18, 66, 9, 'A'], [58, 67, 9, 'A']]) H(x, x + w, y, k);
// veleiro
obj(c, o => { for (let j = 0; j < 9; j++) { o.H(48, 48 + (j >> 1) + 1, 50 + j, j % 4 === 3 ? 'n' : 'w'); if (j > 2) o.H(46 - ((j - 2) >> 1), 46, 50 + j, 's'); } o.R(47, 49, 1, 11, 'b'); o.H(42, 54, 60, 'r'); o.H(43, 53, 61, 'R'); o.P(43, 60, 'y'); o.P(53, 60, 'y'); });
H(44, 52, 63, 'n'); H(46, 50, 65, 's');
// areia
c.floor(72, 'j');
for (let x = 0; x < 80; x++) { const t = Math.round(69.6 + 1.3 * Math.sin(x * .1 + .6)); for (let y = t; y <= 72; y++) P(x, y, y === t ? 'n' : y === t + 1 ? 'J' : 'j'); }
for (let i = 0; i < 18; i++) { const x = rnd() * 78 | 0, y = 74 + (rnd() * 6 | 0); if (x > 19 && x < 60) continue; H(x, x + 1, y, i % 2 ? 'J' : 't'); }
// coqueiro
H(2, 15, 74, 't'); H(4, 12, 75, 't');
obj(c, o => { for (let y = 0; y < 34; y++) { const x = 6 + Math.round(7 * Math.pow(y / 34, 1.6)); o.R(x, 73 - y, 3, 1, y % 4 === 3 ? 'b' : 'B'); o.P(x + 2, 73 - y, y % 4 === 3 ? 'B' : 'e'); } });
const folha = (dx, dy, k) => obj(c, o => { for (let i = 0; i <= 12; i++) { const u = i / 12, x = 14 + dx * u, y = 39 + dy * u + 7 * u * u - 5 * u; o.P(x, y, 'L'); o.P(x, y + 1, i % 3 === 2 ? 'g' : k); if (i > 2 && i < 12) { o.P(x, y + 2, i % 2 ? 'g' : k); } } });
folha(-15, 4, 'g'); folha(14, 5, 'G'); folha(-13, -3, 'G'); folha(13, -3, 'G'); folha(-6, 9, 'g'); folha(7, 9, 'g');
obj(c, o => { o.R(12, 40, 2, 2, 'e'); o.R(15, 41, 2, 2, 'B'); });
// manta, garrafa e os dois gatos
H(56, 77, 77, 't');
obj(c, o => { o.R(57, 74, 20, 2, 'r'); for (let x = 58; x < 77; x += 4) o.R(x, 74, 2, 2, 'w'); o.H(57, 76, 76, 'R'); });
obj(c, o => cola(o.P, 57, 62, gatoCores.map(l => l.replace(/d/g, 'D'))));
const cinza = gatoCores.map(l => l.replace(/O/g, 'n').replace(/u/g, 'w').replace(/d/g, 's').replace(/D/g, 'h'));
obj(c, o => cola(o.P, 67, 62, cinza));
obj(c, o => { o.R(50, 70, 4, 7, 'G'); o.R(51, 66, 2, 4, 'G'); o.R(51, 65, 2, 2, 'y'); o.R(50, 72, 4, 2, 'w'); o.R(53, 70, 1, 7, 'g'); });
const tiles = fatias(c, [[16, 48], [48, 80]]);
// fogos: sobe, abre, cai e some; cada um com ciclo próprio
// ini: em que ponto do ciclo cada um começa (o primeiro quadro é o da prévia: já com fogos abertos)
const fogo = (n, R0, nf, fps, pal, raios, ini) => anim(c, n, 2 * R0 + 1, 2 * R0 + 1, nf, fps, pal, (Pp, q) => {
  const f = (q + ini) % nf;
  if (f === 0) { Pp(R0, R0 + 5, 'c'); Pp(R0, R0 + 4, 'b'); return; } if (f === 1) { for (const [i, j] of [[0, 0], [1, 0], [-1, 0], [0, 1], [0, -1]]) Pp(R0 + i, R0 + j, 'a'); return; }
  const g = f - 1, r = R0 * (1 - Math.pow(.52, g)); if (g > 7) return;
  for (let k = 0; k < raios; k++) { const a = k / raios * Math.PI * 2 + .2, m = k % 2 ? .66 : 1; for (let s = 0; s < (g < 5 ? 3 : 2); s++) { const q = r * m - s * 1.25; if (q < 1 || (g > 5 && (k + g + s) % 3 === 0)) continue; Pp(R0 + q * Math.cos(a), R0 + q * Math.sin(a) + g * g * .05, g > 5 ? 'c' : s === 0 ? (g < 4 ? 'a' : 'b') : s === 1 ? 'b' : 'c'); } } });
fogo('f1', 10, 12, 5, { a: '#fff6d8', b: '#ffd36b', c: '#d9813c' }, 16, 5);
fogo('f2', 8, 14, 4, { a: '#ffe3ef', b: '#ff86b0', c: '#b04a8a' }, 14, 4);
fogo('f3', 7, 11, 4, { a: '#e6ffff', b: '#7fe0e8', c: '#3f8fb8' }, 12, 3);
anim(c, 'rabo', 7, 7, 4, 2, PGATO, rabo);
const sp = (sprite, x, y) => ({ type: 'sprite', sprite, size: 3, x: x * 3, y: y * 3 });
const L = [...backLayers(c), sp('f1', 26, 31), sp('f2', 56, 31), sp('f3', 43, 36), ...tiles,
  ...clock({ x: 120, y: 14, color: '#fff3e0', shadow: '#070516' }), text(120, 74, '#cdb9ea', DATE), text(87, 222, '#efd0c4', FOCOS)];
write(c, { id: 'virada', name: 'Virada na praia', name_en: "New Year's Eve", name_es: 'Nochevieja en la playa', author: 'davicorrea0', desc: 'Fogos sobre a baía, com veleiro, coqueiro e dois gatos na areia', desc_en: 'Fireworks over the bay, with a sailboat, a palm tree and two cats on the sand', desc_es: 'Fuegos sobre la bahía, con velero, palmera y dos gatos en la arena', bg: c.bands[0][1] }, L, saida('virada'));
