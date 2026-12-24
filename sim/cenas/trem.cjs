// Trem ao entardecer: a locomotiva cruza um viaduto de pedra entre montanhas; o gato assiste do morro.
const { cena, backLayers, anim, clock, text, write, saida, DATE, FOCOS } = require('./cena.cjs');
const { NEVE, obj, cola, fatias, disco, pinho, PGATO, rabo, gatoCores } = require('./pecas.cjs');
const c = cena({ pal: { ...NEVE, m: '#7a4a78', M: '#b56a84', q: '#4c3365', Q: '#6b4478', f: '#33264f', p: '#8f7590', P: '#c39aa0', z: '#5f4a70', Z: '#43345a', a: '#3b3468', A: '#d98a7c', g: '#1d2f3c', G: '#29504a', l: '#3f7657', L: '#c8a45c', O: '#f08a3c', u: '#ffb56a', d: '#c25a2a', D: '#a8452a' } });
const { P, R, H } = c, rnd = c.rng(8);
c.sky([[0, '#15143a'], [9, '#1d1846'], [17, '#2a1d55'], [25, '#3f2563'], [31, '#5f2f6c'], [36, '#8a406e'], [41, '#b85868'], [45, '#dd7a5e'], [49, '#f2a05e']]);
const SX = 24;
const serra = (pts, y1, base, luz, somb, n) => { for (let x = 0; x < 80; x++) { let i = 0; while (pts[i + 1][0] <= x) i++; const [xa, ya] = pts[i], [xb, yb] = pts[i + 1], t = Math.round(ya + (yb - ya) * (x - xa) / (xb - xa)), l = (x < SX) === (yb > ya); for (let y = t; y < y1; y++) P(x, y, l && y - t < n + (x * 5) % 3 ? luz : y - t < 9 ? base : somb); } };
serra([[-4, 50], [8, 43], [17, 51], [30, 53], [44, 41], [52, 47], [62, 38], [74, 48], [90, 42]], 66, 'm', 'M', 'm', 1);
serra([[-4, 56], [10, 52], [22, 58], [36, 54], [50, 59], [66, 53], [90, 58]], 72, 'q', 'Q', 'q', 1);
for (let x = -1; x < 82; x += 2 + (rnd() * 2 | 0)) { const h = 3 + (rnd() * 4 | 0); for (let j = 0; j < h; j++) H(x - (j >> 1), x + (j >> 1), 66 - h + j, 'f'); }
R(0, 66, 80, 1, 'f'); R(0, 67, 80, 6, 'a');
for (const [x, y, w] of [[18, 67, 12], [21, 69, 8], [16, 70, 6], [38, 68, 5], [54, 69, 6], [23, 71, 7]]) H(x, x + w, y, 'A');
// viaduto: pilares com base, arcos vazados e tabuleiro
const arco = (x, y) => { const u = ((x - 8) % 16 + 16) % 16 - 8; return Math.abs(u) < 6 && y > 60 - Math.sqrt(Math.max(0, 36 - u * u)) * .75 + 1; };
obj(c, o => { for (let x = -1; x <= 80; x++) for (let y = 54; y <= 70; y++) { if (y > 56 && arco(x, y)) continue; const u = ((x - 8) % 16 + 16) % 16, face = y < 57 ? 0 : u; o.P(x, y, y === 54 ? 'P' : y === 55 ? 'p' : y === 56 ? 'Z' : (y % 3 === 0 && (x + y) % 4 < 3) ? 'z' : face === 6 || face === 14 ? 'P' : (x + y * 3) % 7 === 0 ? 'z' : 'p'); if (y > 56 && (u === 1 || u === 2 || u === 10) && !arco(x, y)) o.P(x, y, 'Z'); } });
H(0, 79, 53, 'k'); for (let x = 1; x < 80; x += 3) P(x, 53, 'b');
// primeiro plano
c.floor(74, 'g');
for (let x = 0; x < 80; x++) { const t = Math.round(x > 44 ? 72 - 4 * Math.sin(Math.min(1, (x - 44) / 26) * Math.PI / 2) : 72 - 2 * Math.max(0, 1 - x / 16)); for (let y = t; y <= 74; y++) P(x, y, y === t ? (x % 6 < 4 ? 'L' : 'l') : y === t + 1 ? 'l' : y === t + 2 ? 'G' : 'g'); }
for (let i = 0; i < 14; i++) { const x = rnd() * 78 | 0, y = 76 + (rnd() * 4 | 0); if (x > 20 && x < 60) continue; P(x, y, 'G'); P(x + 1, y - 1, 'l'); P(x + 2, y, 'G'); }
for (const [x, y, k] of [[52, 72, 'w'], [74, 73, 'w'], [8, 74, 'y'], [13, 75, 'w']]) { P(x, y, k); P(x, y + 1, 'l'); }
pinho(c, 76, 69, 15, -1, ['g', 'G', 'L']); pinho(c, 3, 71, 17, 1, ['g', 'G', 'L']);
obj(c, o => cola(o.P, 58, 58, gatoCores));
const fundo = fatias(c, [[37, 53], [53, 80]]);
// locomotiva e vagão (a luz do sol vem da esquerda e de trás)
const des = (w, h, fn) => { const t = cena({ N: 40 }); obj(t, o => fn(o)); const px = t.cv.slice(0, h).map(r => r.slice(0, w).map(q => q || '.').join('')); const pal = {}; px.join('').replace(/\./g, '').split('').forEach(q => pal[q] = q === 'j' ? '#1f5a50' : q === 'J' ? '#3f8f72' : q === 'i' ? '#143a3c' : c.PAL[q]); return { pal, px }; };
c.sprites.loco = des(26, 14, o => {
  o.R(3, 4, 14, 5, 'j'); o.H(3, 16, 4, 'J'); o.H(3, 16, 8, 'i'); o.R(2, 5, 1, 3, 'i'); for (const x of [7, 12]) for (let y = 4; y < 9; y++) o.P(x, y, 'y');
  o.R(5, 1, 2, 3, 'k'); o.H(4, 7, 1, 'r'); o.R(10, 3, 3, 1, 'y'); o.P(11, 2, 'o'); o.P(1, 5, 'y'); o.P(1, 6, 'w');
  o.R(17, 2, 7, 8, 'j'); o.H(16, 24, 1, 'r'); o.H(17, 23, 2, 'R'); o.R(19, 4, 3, 3, 'y'); o.P(19, 4, 'w'); o.R(23, 3, 1, 7, 'i');
  o.H(2, 24, 9, 'r'); o.H(2, 24, 10, 'R'); for (const x of [4, 9, 14, 20]) { o.R(x, 10, 3, 3, 's'); o.P(x + 1, 11, 'k'); o.P(x, 12, 'h'); o.P(x + 2, 12, 'h'); } o.P(1, 11, 'r'); o.P(0 + 1, 12, 'R'); });
c.sprites.vagao = des(27, 12, o => { o.H(2, 24, 1, 'n'); o.H(1, 25, 2, 's'); o.R(1, 3, 25, 6, 'r'); o.H(1, 25, 3, 'O'); o.H(1, 25, 8, 'R'); for (const x of [3, 8, 13, 18]) { o.R(x, 4, 4, 3, 'y'); o.H(x, x + 3, 6, 'o'); } o.R(23, 4, 2, 5, 'R'); for (const x of [4, 19]) { o.R(x, 9, 3, 2, 's'); o.P(x + 1, 9, 'k'); } o.H(8, 17, 9, 'k'); });
anim(c, 'fumaca', 22, 7, 6, 3, { a: '#f6d9c8', b: '#c99aa4', c: '#8a6688' }, (Pp, f) => { for (let k = 0; k < 6; k++) { const i = (k * 2 + f) % 12 / 2, x = 1.5 + i * 3.3, y = 5 - i * .75 + Math.sin(k * 2 + i) * .5, r = .8 + i * .22; for (let dy = -2; dy <= 2; dy++) for (let dx = -2; dx <= 2; dx++) if (Math.hypot(dx, dy) <= r && (i < 4.6 || (dx + dy + k) % 2)) Pp(x + dx, y + dy, i > 3.8 ? 'c' : dy < 0 && i < 3 ? 'a' : 'b'); } });
anim(c, 'rabo', 7, 7, 4, 2, PGATO, rabo);
const T = 24000, anda = (sprite, dx, y) => ({ type: 'sprite', sprite, size: 3, x: 0, y: 0, motion: { period: T, keys: [{ t: 0, x: 50 + dx, y }, { t: 14000, x: -330 + dx, y }, { t: 14001, x: 240 + dx, y }, { t: 17000, x: 240 + dx, y }, { t: T, x: 50 + dx, y }] } });
const L = [...backLayers(c), ...disco(SX, 47, 5.6, '#ffd98a').slice(1), ...fundo.slice(0, 3), anda('vagao', 156, 126), anda('vagao', 78, 126), anda('loco', 0, 120), anda('fumaca', 12, 104), ...fundo.slice(3), { type: 'sprite', sprite: 'rabo', size: 3, x: 67 * 3, y: 65 * 3 },
  ...clock({ x: 120, y: 14, color: '#fff0dc', shadow: '#0c0a24' }), text(120, 74, '#e3bccb', DATE), text(120, 224, '#a9c49a', FOCOS)];
write(c, { id: 'trem', name: 'Trem ao entardecer', name_en: 'Evening train', name_es: 'Tren al atardecer', author: 'davicorrea0', desc: 'Uma locomotiva a vapor cruza o viaduto ao pôr do sol, e o gato assiste do morro', desc_en: 'A steam train crosses the viaduct at sunset while the cat watches from the hill', desc_es: 'Una locomotora de vapor cruza el viaducto al atardecer y el gato la mira desde la colina', bg: c.bands[0][1] }, L, saida('trem'));
