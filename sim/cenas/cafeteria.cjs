// Cafeteria na chuva: vitrine acesa, toldo listrado, poste, calçada molhada e o gato na janela.
const { cena, backLayers, anim, clock, text, write, saida, DATE, FOCOS } = require('./cena.cjs');
const { NEVE, obj, cola, fatias, gatoCores } = require('./pecas.cjs');
const c = cena({ pal: { ...NEVE, q: '#1a2748', Q: '#24365f', t: '#1f4d52', T: '#2f6d6c', U: '#4b958a', c: '#2c4066', C: '#435c88', O: '#f08a3c', u: '#ffb56a', d: '#c25a2a', D: '#a8452a', a: '#1c2a4c', g: '#2e7d5b', G: '#5fb37a', x: '#8a5a34', E: '#ffdf9e' } });
const { P, R, H } = c, rnd = c.rng(12);
c.gradient('#0c142e', '#2f4672', [0, 9, 18, 26, 33, 40, 47], 1.2);
// prédios ao fundo
for (const [x, y, w, k] of [[-2, 44, 9, 'q'], [57, 41, 10, 'q'], [66, 46, 9, 'Q'], [74, 38, 8, 'q']]) { R(x, y, w, 70 - y, k); H(x, x + w - 1, y, k === 'q' ? 'Q' : 'C'); for (let j = y + 3; j < 64; j += 4) for (let i = x + 2; i < x + w - 1; i += 3) if (rnd() < .5) P(i, j, rnd() < .5 ? 'o' : 'C'); }
c.floor(74, 'a');
// calçada, guia e reflexos quentes no asfalto
R(0, 68, 80, 4, 'c'); H(0, 79, 68, 'C'); for (let x = 3; x < 80; x += 9) { P(x, 69, 'q'); P(x - 1, 70, 'q'); P(x - 2, 71, 'q'); } H(0, 79, 72, 'C'); H(0, 79, 73, 'k');
for (const [x, w] of [[13, 5], [20, 7], [30, 4], [43, 5], [67, 5]]) { H(x, x + w, 69, 'x'); H(x + 1, x + w - 1, 70, 'O'); H(x + 1, x + w - 2, 71, 'x'); }
// fachada
obj(c, o => {
  o.R(7, 34, 48, 34, 'T'); o.R(51, 34, 4, 34, 't'); o.R(7, 34, 2, 34, 'U');
  o.R(6, 32, 50, 2, 'U'); o.H(6, 55, 33, 't'); // cornija
  for (let y = 36; y < 40; y += 3) for (let x = 11 + (y % 2) * 2; x < 50; x += 6) o.H(x, x + 2, y, 't');
  o.R(9, 62, 28, 6, 't'); for (let x = 11; x < 36; x += 6) { o.R(x, 63, 4, 4, 'T'); o.H(x, x + 3, 63, 'U'); }
  o.H(7, 54, 67, 'k');
});
// vitrine: interior quente com luminárias, prateleira, balcão e barista
R(10, 46, 26, 16, 'k'); R(11, 47, 24, 14, 'E'); R(11, 47, 24, 3, 'u'); H(11, 34, 52, 'x');
for (const [x, k] of [[13, 'r'], [15, 'w'], [17, 'g'], [19, 'w'], [21, 'r']]) { R(x, 50, 1, 2, k); }
for (const x of [16, 24, 31]) { P(x, 46, 'k'); P(x, 47, 'b'); H(x - 1, x + 1, 48, 'b'); H(x - 1, x + 1, 49, 'y'); }
R(11, 58, 12, 3, 'B'); H(11, 22, 57, 'e'); R(13, 54, 4, 3, 's'); H(13, 16, 54, 'n'); P(14, 56, 'k'); // máquina
R(19, 53, 3, 3, 'e'); H(19, 21, 52, 'b'); P(19, 53, 'b'); R(18, 55, 5, 2, 'g'); R(19, 55, 3, 2, 'w'); // barista
for (let y = 47; y < 61; y++) P(23, y, 'k'); for (const [x, y] of [[13, 53], [12, 54], [27, 48], [26, 49], [25, 50]]) P(x, y, 'y');
obj(c, o => cola(o.P, 25, 50, gatoCores.slice(0, 11)));
R(9, 61, 28, 1, 'U'); H(9, 36, 62, 'k');
// porta
obj(c, o => { o.R(40, 47, 11, 21, 'b'); o.R(41, 48, 9, 20, 'B'); o.R(43, 50, 5, 9, 'k'); o.R(43, 50, 5, 9, 'O'); o.R(43, 50, 5, 3, 'u'); o.R(43, 55, 5, 1, 'B'); o.R(43, 61, 5, 5, 'b'); o.P(49, 60, 'y'); o.P(49, 61, 'y'); });
obj(c, o => { o.R(44, 52, 3, 2, 'w'); });
// toldo listrado com babado
obj(c, o => { for (let y = 41; y <= 46; y++) for (let x = 8 - (y - 41 >> 1); x <= 53 + (y - 41 >> 1); x++) { const s = Math.floor((x - 6) / 4) % 2; if (y === 46 && (x - 6) % 4 === 3) continue; o.P(x, y, s ? (y > 44 ? 'n' : 'w') : (y > 44 ? 'R' : 'r')); } });
H(8, 53, 47, 'k');
// placa com xícara
obj(c, o => { o.R(22, 34, 18, 7, 'b'); o.H(22, 39, 34, 'B'); o.R(25, 36, 5, 4, 'w'); o.P(30, 37, 'w'); o.P(30, 38, 'w'); o.H(26, 28, 36, 'B'); o.P(29, 39, 's'); o.H(32, 37, 36, 'y'); o.H(32, 36, 38, 'o'); });
// cavalete, vasos e poste
H(56, 64, 69, 'q');
obj(c, o => { o.R(58, 59, 6, 8, 'e'); o.R(59, 60, 4, 6, 'k'); o.H(59, 61, 61, 'w'); o.H(59, 62, 63, 'y'); o.H(59, 60, 65, 'r'); o.P(58, 67, 'B'); o.P(63, 67, 'B'); });
obj(c, o => { for (const [x, y] of [[4, 57], [2, 58], [5, 58], [3, 59], [1, 60], [4, 60], [5, 61], [2, 61], [3, 62]]) { o.P(x, y, 'G'); o.P(x + 1, y, 'g'); o.P(x, y + 1, 'g'); } o.R(1, 63, 5, 5, 'd'); o.H(1, 5, 63, 'O'); o.R(5, 64, 1, 4, 'D'); });
obj(c, o => { o.R(70, 43, 2, 25, 'H'); o.R(70, 43, 1, 25, 'h'); o.R(69, 65, 4, 3, 'H'); o.R(68, 36, 6, 6, 'y'); o.R(69, 37, 3, 4, 'w'); o.R(73, 37, 1, 5, 'o'); o.R(67, 35, 8, 1, 'h'); o.R(69, 33, 4, 2, 'H'); o.H(68, 73, 42, 'h'); });
const tiles = fatias(c, [[31, 61], [61, 80]], 'rRwnEOy');
anim(c, 'chuva', 11, 12, 4, 6, { a: '#c5dcff', b: '#7f9fd4' }, (Pp, f) => { for (const [x, y, l] of [[1, 0, 2], [7, 4, 1], [4, 8, 2], [10, 7, 1]]) { Pp(x, (y + f * 3) % 12, 'b'); Pp(x, (y + f * 3 + 1) % 12, l > 1 ? 'a' : 'b'); } });
anim(c, 'pingo', 7, 2, 5, 4, { a: '#a9c4ee', b: '#5f7fb8' }, (Pp, f) => { if (f === 0) Pp(3, 0, 'a'); if (f === 1) { Pp(2, 1, 'a'); Pp(4, 1, 'a'); Pp(3, 1, 'b'); } if (f === 2) { Pp(1, 1, 'b'); Pp(5, 1, 'b'); } if (f === 3) { Pp(0, 1, 'b'); Pp(6, 1, 'b'); } });
anim(c, 'vapor', 6, 7, 6, 3, { a: '#c4d2ee', b: '#6f86b4' }, (Pp, f) => { for (let k = 0; k < 3; k++) { const i = (f + k * 2) % 6, y = 6 - i * 1.1, x = 2.5 + Math.sin(i * 1.1 + k) * 1.4; Pp(x, y, i > 3 ? 'b' : 'a'); if (i > 1) Pp(x + 1, y, 'b'); } });
const sp = (sprite, x, y) => ({ type: 'sprite', sprite, size: 3, x: x * 3, y: y * 3 });
const L = [...backLayers(c), ...tiles, sp('chuva', 0, 31), sp('chuva', 57, 32), sp('chuva', 2, 46), sp('chuva', 57, 47), sp('chuva', 69, 52), sp('chuva', 37, 50), sp('chuva', 14, 55), sp('pingo', 33, 70), sp('pingo', 4, 70), sp('pingo', 59, 71),
  ...clock({ x: 120, y: 14, color: '#fbeedb', shadow: '#060a1a' }), text(120, 74, '#a9bfe6', DATE), text(120, 223, '#f0b878', FOCOS)];
delete c.sprites.vapor;
write(c, { id: 'cafeteria', name: 'Cafeteria na chuva', name_en: 'Rainy café', name_es: 'Cafetería bajo la lluvia', author: 'davicorrea0', desc: 'Uma cafeteria acesa numa noite de chuva, com o gato olhando pela vitrine', desc_en: 'A glowing café on a rainy night, with the cat looking out of the window', desc_es: 'Una cafetería encendida en una noche de lluvia, con el gato mirando por la vitrina', bg: c.bands[0][1] }, L, saida('cafeteria'));
