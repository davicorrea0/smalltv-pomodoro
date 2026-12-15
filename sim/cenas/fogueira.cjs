// Fogueira: a chama, a lenha, as fagulhas e a hora em matriz de pontos do pacote de antes, nos mesmos lugares;
// em volta, céu em degradê, morros e pinheiros na mesma escala da chama (grade 48x48, ponto de 5 px), chão de grama
// com o brilho quente do fogo e pedras em pixel art no lugar dos círculos.
const { cena, slice, backLayers, anim, loop, path, text, write, FOCOS, original, saida } = require('./cena.cjs');
const ORIG = original('fogueira');
const c = cena({
  N: 48, S: 5,
  pal: {
    m: '#1a2242', M: '#222c52', // morros
    k: '#0a0e1c', K: '#121a2a', // pinheiros (o de trás um pouco mais claro)
    g: '#1d2a1f', G: '#26362a', // grama (o tom do pacote antigo)
    w: '#2e2e22', W: '#46392a', // brilho do fogo no chão
    s: '#3a3a46', S: '#6c7886', h: '#b08a6a', // pedras (h = lado que o fogo ilumina)
  },
});
c.sky([[0, '#0f1426'], [18, '#121a30'], [22, '#151d36'], [26, '#18213c']]);
const { P, H, V, R } = c;
const rnd = c.rng(4);
// morros ao fundo
for (let x = 0; x < 48; x++) { const t = Math.round(27 - 2.2 * Math.sin(x * 0.17 + 0.8) - 1.2 * Math.sin(x * 0.41)); for (let y = t; y < 36; y++) P(x, y, y === t ? 'M' : 'm'); }
// pinheiros em silhueta, mais altos nas bordas
const pine = (cx, base, h, k) => { for (let j = 0; j < h; j++) { const w = Math.round((j % 4) * 0.5 + j * 0.2); H(cx - w, cx + w, base - h + j, k); } };
for (const [x, h] of [[2, 16], [7, 11], [11, 8], [37, 8], [41, 11], [46, 15]]) pine(x, 36, h, 'k');
for (const [x, h] of [[15, 6], [19, 5], [29, 5], [33, 6]]) pine(x, 36, h, 'K');
// chão: grama com tufos e o brilho do fogo
c.floor(36, 'g');
for (let i = 0; i < 40; i++) { const x = rnd() * 48 | 0, y = 37 + (rnd() * 11 | 0); P(x, y, 'G'); }
// pedras no lugar dos círculos do pacote antigo (62,198 r6; 178,198 r6; 76,205 r5; 164,205 r5)
const stone = (x, y, w, h, lit) => { R(x, y, w, h, 'S'); H(x, x + w - 1, y + h - 1, 's'); for (let j = 0; j < h - 1; j++) P(lit > 0 ? x + w - 1 : x, y + j, 'h'); P(lit > 0 ? x : x + w - 1, y + h - 1, 'k'); };
stone(9, 38, 3, 3, 1); stone(35, 38, 3, 3, -1); stone(12, 40, 3, 2, 1); stone(32, 40, 3, 2, -1);
const tiles = slice(c);
// brilho do fogo no chão: respira em 4 quadros a 3 fps (a borda avança e recua meio ponto)
anim(c, 'luz', 31, 11, 4, 3, { w: '#2e2e22', W: '#46392a' }, (Pp, f) => {
  const k = [0, 0.07, 0.12, 0.05][f];
  for (let y = 0; y < 11; y++) for (let x = 0; x < 31; x++) { const d = ((x - 15) / (15 + k * 8)) ** 2 + ((y + 36 - 39.5) / (5 + k * 4)) ** 2; if (d < 0.45 + k) Pp(x, y, 'W'); else if (d < 1 + k) Pp(x, y, 'w'); }
});
// vaga-lume: pisca devagar (4 quadros a 2 fps), nunca apaga de uma vez
anim(c, 'vagalume', 3, 3, 4, 2, { a: '#5a6a2a', b: '#a8c040', c: '#f2ff8a' }, (Pp, f) => { const t = [0, 1, 2, 1][f]; Pp(1, 1, ['a', 'b', 'c'][t]); if (t === 2) { Pp(1, 0, 'a'); Pp(0, 1, 'a'); Pp(2, 1, 'a'); Pp(1, 2, 'a'); } });


// chama, lenha e fagulhas do pacote antigo, sem mudança
for (const k of ['chama', 'lenha', 'fagulhas']) c.sprites[k] = ORIG.sprites[k];
const L = [...backLayers(c)];
// estrelas do pacote antigo (círculos de raio 1)
L.push(...ORIG.layers.filter(l => l.type === 'circle' && l.r === 1));
L.push({ type: 'sprite', sprite: 'luz', size: 5, x: 45, y: 180 });  // antes do chão: pedras e grama ficam por cima
L.push(...tiles);
L.push(...ORIG.layers.filter(l => l.type === 'sprite'));
// vaga-lumes passeando devagar pelas laterais (períodos diferentes, nunca juntos)
L.push({ type: 'sprite', sprite: 'vagalume', size: 5, x: 0, y: 0, motion: loop([[24, 150], [40, 136], [30, 124], [18, 138]], 17000) });
L.push({ type: 'sprite', sprite: 'vagalume', size: 5, x: 0, y: 0, motion: loop([[200, 140], [212, 128], [222, 144], [208, 156]], 23000) });
L.push({ type: 'sprite', sprite: 'vagalume', size: 5, x: 0, y: 0, motion: loop([[180, 168], [190, 158], [170, 150]], 29000) });
const hora = ORIG.layers.find(l => l.text === '{HH}:{MM}');
L.push({ ...hora, off: '#151c38' });
L.push(text(120, 66, '#8f9ad6', '{WD} {DD} {MON}  {TEMP}°'));
L.push(text(120, 222, '#c9b48a', FOCOS));
write(c, { id: 'fogueira', name: 'Fogueira', name_en: 'Campfire', author: 'davicorrea0',
  desc: 'Uma fogueira acesa sob o céu estrelado, entre morros e pinheiros, com fagulhas subindo',
  desc_en: 'A crackling campfire under a starry sky, among hills and pines, with sparks drifting up',
  bg: c.bands[0][1] }, L, saida('fogueira'));
