// Soneca: o gato original (sprite, tamanho 5 e posição do pacote de antes) num quarto à noite simples, na mesma
// escala (grade 48x48, cada ponto = 5x5 px): parede com a luz do abajur, chão e almofada.
const { cena, slice, backLayers, clock, text, write, DATE, FOCOS, original, saida } = require('./cena.cjs');
const ORIG = original('gato-soneca');
const c = cena({
  N: 48, S: 5,
  pal: {
    k: '#1a1424', // contorno
    s: '#17204a', S: '#243372', m: '#f4e6b8', t: '#c8d0f0', // janela: céu, lua, estrelas
    w: '#5a3a2a', W: '#7a5236', // madeira
    c: '#8a3e50', C: '#b45a68', // cortina
    l: '#3a2c44', L: '#46344c', // luz do abajur na parede (pontilhado)
    y: '#ffd98a', Y: '#fff1c8', // cúpula
    f: '#3a2f4a', F: '#30263e', // chão (o mesmo tom do pacote antigo)
    p: '#b8485a', P: '#d0687a', q: '#8a3444', // almofada (cores do pacote antigo)
    r: '#2a5050', R: '#386a64', // tapete
  },
});
c.sky([[0, '#2a2236'], [16, '#2d2439'], [26, '#30273d'], [32, '#332941']]);
const { P, H, V, R, disc } = c;
// luz do abajur na parede, à direita
for (let y = 17; y < 36; y++) for (let x = 34; x < 48; x++) { const d = Math.hypot((x - 43) / 1.2, (y - 26) / 1.1); if (d < 3.6) P(x, y, 'L'); else if (d < 6.2) P(x, y, 'l'); }
// abajur de pé
for (let j = 0; j < 4; j++) H(41 - j * 0.6, 45 + j * 0.6, 22 + j, j === 0 ? 'Y' : 'y');
H(40, 46, 26, 'k'); V(43, 27, 37, 'k'); H(41, 45, 38, 'k');
// chão
c.floor(36, 'f');
H(0, 47, 36, 'F'); H(0, 47, 42, 'F');
// almofada (no lugar da do pacote antigo: x 40..200, y 168..194)
for (let y = 33; y < 39; y++) for (let x = 7; x < 41; x++) { const d = ((x - 24) / 16.5) ** 2 + ((y - 35.6) / 2.9) ** 2; if (d <= 1) P(x, y, y < 35 ? 'P' : y > 37 ? 'q' : 'p'); else if (d <= 1.2) P(x, y, 'k'); }
P(7, 36, 'y'); P(41, 36, 'y');
const tiles = slice(c);

// o gato e os Zzz do pacote antigo, sem mudança
c.sprites.gato = ORIG.sprites.gato;
c.sprites.zzz = ORIG.sprites.zzz;
const L = [...backLayers(c), ...tiles];
L.push({ type: 'sprite', x: 45, y: 105, size: 5, sprite: 'gato' });
L.push({ type: 'sprite', x: 162, y: 78, size: 2, sprite: 'zzz' });
L.push(...clock({ x: 120, y: 18, color: '#f4e9d8', shadow: '#130f1c' }));
L.push(text(120, 82, '#a99bc4', '{WD} {DD} {MON}', 'center', 1)); // tamanho 1 como no pacote antigo: os Zzz ocupam o lado direito
L.push(text(120, 214, '#f4e9d8', FOCOS));
write(c, { id: 'gato-soneca', name: 'Soneca', name_en: 'Catnap', author: 'davicorrea0',
  desc: 'Um gato laranja dormindo na almofada, respirando devagar, num quarto à noite com o abajur aceso',
  desc_en: 'An orange cat asleep on a cushion, breathing slowly, in a room at night with the lamp on',
  bg: c.bands[0][1] }, L, saida('gato-soneca'));
