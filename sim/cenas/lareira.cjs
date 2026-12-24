// Lareira de Natal: fogo, meias, árvore com luzes, presentes e o gato dormindo no tapete.
const { cena, anim, clock, text, write, saida, DATE, FOCOS } = require('./cena.cjs');
const { NEVE, obj, cola, fatias } = require('./pecas.cjs');
const c = cena({ pal: { ...NEVE, q: '#96463a', Q: '#bd6a4c', v: '#5d2630', g: '#1d5546', G: '#2e7d5b', L: '#58ab74', d: '#12302f', O: '#f08a3c', u: '#ffb56a', D: '#a8452a', m: '#c25a2a', p: '#224a50', P: '#2d5d60', c: '#96583a' } });
const { P, R, H } = c;
c.floor(66, 'B');
// rodapé e lambri discreto na parede
for (let x = 0; x < 80; x++) { P(x, 62, 'P'); P(x, 63, 'p'); P(x, 64, 'p'); P(x, 65, 'k'); }
// tábuas do chão e o calor do fogo nele
for (let x = 0; x < 80; x++) P(x, 66, 'e');
for (const [y, a, b] of [[67, 8, 36], [68, 6, 38], [69, 9, 35], [70, 13, 30]]) H(a, b, y, 'c');
for (const [x, y, w] of [[0, 69, 5], [66, 73, 12], [1, 75, 14], [62, 78, 12], [4, 79, 9], [52, 70, 8]]) H(x, x + w, y, 'b');
// guirlanda redonda
obj(c, o => { for (let y = -4; y <= 4; y++) for (let x = -4; x <= 4; x++) { const d = Math.hypot(x, y); if (d <= 3.7 && d > 1.3) o.P(21 + x, 35 + y, x + y < -1 ? 'L' : x + y < 3 ? 'G' : 'g'); } for (const [x, y] of [[18, 34], [21, 32], [24, 36]]) o.P(x, y, 'r'); o.P(19, 37, 'y'); o.P(23, 33, 'y'); o.H(19, 23, 38, 'r'); o.P(21, 38, 'R'); });
// corpo da lareira em tijolo
obj(c, o => {
  for (let y = 43; y <= 65; y++) for (let x = 6; x <= 36; x++) { const f = Math.floor((y - 43) / 3), junta = (y - 43) % 3 === 2 || (x + (f % 2) * 3) % 6 === 0; o.P(x, y, junta ? 'v' : (x * 5 + f * 7) % 11 < 3 ? 'Q' : 'q'); if (x > 33 && !junta) o.P(x, y, 'v'); }
  for (let y = 50; y <= 65; y++) for (let x = 13; x <= 29; x++) if (y > 52 || Math.abs(x - 21) < 7.5 - (52 - y) * 1.2) o.P(x, y, 'k');
  for (let x = 12; x <= 30; x++) { const y = 49 + (Math.abs(x - 21) > 7 ? 2 : Math.abs(x - 21) > 5 ? 1 : 0); o.P(x, y, x % 3 ? 'Q' : 'v'); o.P(x, y - 1, x % 3 ? 'Q' : 'v'); }
});
obj(c, o => { o.R(3, 40, 37, 3, 'e'); o.H(3, 39, 40, 'y'); o.H(3, 39, 42, 'B'); });
obj(c, o => { o.R(3, 66, 37, 2, 's'); o.H(3, 39, 66, 'n'); for (const x of [10, 18, 26, 33]) { o.P(x, 66, 'h'); o.P(x, 67, 'h'); } });
// brasas e lenha (o fogo é sprite)
R(14, 63, 15, 1, 'v'); R(15, 64, 13, 2, 'B'); H(15, 27, 64, 'e'); R(27, 64, 2, 2, 'u'); P(28, 65, 'c'); R(14, 64, 2, 2, 'u'); P(14, 65, 'c');
// festão com bolinhas e meias
for (let x = 4; x <= 38; x++) { const y = 42 + Math.round(Math.abs(Math.sin((x - 4) / 34 * Math.PI * 3)) * 2); P(x, y, x % 2 ? 'G' : 'L'); P(x, y + 1, 'g'); if (x % 5 === 1) P(x, y + 1, x % 2 ? 'y' : 'r'); }
const meia = (x, y, a, b) => obj(c, o => { o.R(x, y, 4, 2, 'w'); o.P(x + 3, y + 1, 'n'); o.R(x, y + 2, 4, 3, a); o.R(x, y + 5, 6, 2, a); o.P(x + 3, y + 2, b); o.P(x + 3, y + 3, b); o.H(x, x + 5, y + 6, b); o.P(x + 5, y + 5, 'w'); o.P(x + 1, y + 3, 'y'); });
meia(7, 45, 'r', 'R'); meia(30, 45, 'G', 'g');
// velas no consolo
for (const x of [7, 34]) obj(c, o => { o.R(x, 35, 2, 5, 'w'); o.P(x + 1, 36, 's'); o.P(x + 1, 37, 's'); o.P(x + 1, 38, 's'); o.R(x - 1, 39, 4, 1, 'y'); });
// árvore
const luzes = [], cx = 60, base = 63, alt = 30;
obj(c, o => { for (let t = 0; t < 4; t++) { const th = 10, top = base - alt + t * 7, mw = 5 + t * 3; for (let j = 0; j < th; j++) { const w = Math.round(j / (th - 1) * mw + (j % 3 === 2 ? 1 : 0)); for (let i = -w; i <= w; i++) o.P(cx + i, top + j, i > w * .45 ? 'd' : i < -w * .4 ? 'L' : (i + j) % 5 === 0 ? 'g' : 'G'); if (t < 3 && j === th - 1) for (let i = -w; i <= w; i++) o.P(cx + i, top + j, 'd'); }
  for (let i = -mw + 1; i <= mw - 1; i++) { const y = top + 6 + Math.round((i + mw) / mw * 1.2); if (Math.abs(i) <= y - top && i % 2) o.P(cx + i, y, 'y'); }
  luzes.push([cx - Math.round(mw * .7), top + 8], [cx + Math.round(mw * .55), top + 7], [cx - 1 + t % 2 * 2, top + 4]); } });
R(cx - 2, 65, 4, 2, 'b');
obj(c, o => { o.R(cx - 4, 67, 9, 3, 'r'); o.H(cx - 4, cx + 4, 67, 'O'); o.R(cx + 3, 68, 2, 2, 'R'); });
// presentes
const pres = (x, y, w, h, a, b, f) => { H(x - 2, x + w - 1, y + h, 'b'); obj(c, o => { o.R(x, y, w, h, a); o.R(x + w - 2, y, 2, h, b); const m = x + (w >> 1); o.R(m, y, 1, h, f); o.H(x, x + w - 1, y + (h >> 1), f); o.P(m - 1, y - 1, f); o.P(m + 1, y - 1, f); o.P(m - 2, y - 2, f); o.P(m + 2, y - 2, f); }); };
pres(47, 65, 7, 6, 'h', 'H', 'y'); pres(68, 65, 8, 6, 'O', 'D', 'w'); pres(64, 69, 5, 4, 'G', 'g', 'r');
// tapete e gato enrolado
for (let y = -3; y <= 3; y++) for (let x = -17; x <= 17; x++) { const d = (x / 16.5) ** 2 + (y / 3.2) ** 2; if (d <= 1) P(28 + x, 70 + y, d > .72 ? 'w' : d > .5 ? 'R' : 'r'); }
obj(c, o => cola(o.P, 22, 64, ['....uuuuu.O...O', '..uuOOmOOmOO.OO', '.uOOmOOmOOOOOOO', '.OOmOOmOOOkOOkO', 'OOOOOOOOmOOuuOO', 'OuuOOOOOODOwwwO', 'Owuummmm DDOOO.'.replace(' ', 'O')]));
const tiles = fatias(c, [[29, 61], [61, 80]]);

anim(c, 'fogo', 13, 13, 6, 5, { a: '#fff3b8', b: '#ffd36b', c: '#f08a3c', d: '#b8383c' }, (Pp, f) => { const a = f / 6 * Math.PI * 2; for (let x = 0; x < 13; x++) { const u = (x - 6) / 6, h = (1 - u * u) * (8.4 + 1.8 * Math.sin(a + x * 1.3) + 1.2 * Math.sin(2 * a - x * .9)) + 1; for (let y = 0; y < h; y++) { const t = y / h, q = t < .34 && Math.abs(u) < .55 ? 'a' : t < .6 && Math.abs(u) < .8 ? 'b' : t < .88 ? 'c' : 'd'; Pp(x, 12 - y, q); } } if (f % 3 === 0) Pp(3 + f, 1, 'c'); });
const x0 = Math.min(...luzes.map(l => l[0])), x1 = Math.max(...luzes.map(l => l[0])), y0 = 31, y1 = Math.max(...luzes.map(l => l[1]));
const cor = [['A', 'a'], ['B', 'b'], ['C', 'c'], ['E', 'a']];
anim(c, 'luzes', x1 - x0 + 1, y1 - y0 + 1, 4, 1, { A: '#ffe08a', a: '#c98f3a', B: '#ff7a68', b: '#a83a3c', C: '#a8ecff', c: '#4f8fb0', E: '#fff6d8' }, (Pp, f) => { luzes.forEach(([x, y], i) => Pp(x - x0, y - y0, cor[i % 4][(i * 3 + f) % 4 === 0 ? 1 : 0])); const s = cx - x0; for (const [i, j] of [[0, -0], [-2, 1], [-1, 1], [0, 1], [1, 1], [2, 1], [-1, 2], [0, 2], [1, 2], [-1, 3], [1, 3]]) Pp(s + i, j, 'A'); Pp(s, 1, 'E'); });
anim(c, 'vela', 2, 3, 3, 3, { a: '#fff3b8', b: '#f08a3c' }, (Pp, f) => { Pp(f === 1 ? 1 : 0, 0, 'b'); Pp(0, 1, 'a'); Pp(1, 1, 'b'); Pp(0, 2, 'b'); });
const sp = (sprite, x, y) => ({ type: 'sprite', sprite, size: 3, x: x * 3, y: y * 3 });
const L = [{ type: 'rect', x: 0, y: 198, w: 240, h: 42, color: c.PAL.B }, ...tiles, sp('fogo', 15, 51), sp('luzes', x0, y0), sp('vela', 7, 32), sp('vela', 34, 32),
  ...clock({ x: 120, y: 14, color: '#fdf0d8', shadow: '#071518' }), text(120, 74, '#9fcab4', DATE), text(120, 222, '#f0c896', FOCOS)];
write(c, { id: 'lareira', name: 'Lareira de Natal', name_en: 'Christmas fireplace', name_es: 'Chimenea de Navidad', author: 'davicorrea0', desc: 'A noite de Natal dentro de casa: lareira acesa, meias, árvore com luzes e o gato dormindo no tapete', desc_en: 'Christmas Eve indoors: a lit fireplace, stockings, a glowing tree and the cat asleep on the rug', desc_es: 'La Nochebuena en casa: chimenea encendida, calcetines, árbol con luces y el gato dormido en la alfombra', bg: '#173a40' }, L, saida('lareira'));
