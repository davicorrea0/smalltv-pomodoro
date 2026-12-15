// Janela: a janela, a cidade e a chuva do pacote antigo (sprites, tamanhos e lugares), agora com céu em degradê de dia
// e de noite, um segundo plano de prédios distantes, janelas acesas que mudam devagar, estrelas e um vaso no peitoril.
const { cena, anim, path, loop, write, original, saida } = require('./cena.cjs');
const ORIG = original('janela');
const c = cena({ pal: {} });
c.sprites.cidade = ORIG.sprites.cidade; c.sprites.chuva = ORIG.sprites.chuva; c.sprites.chuva2 = ORIG.sprites.chuva2;
// prédios distantes (30x8 em 6x): mais claros e baixos, um tom para o dia e outro para a noite
const longe = (name, a, b) => anim(c, name, 30, 8, 1, 1, { a, b }, (P) => {
  const h = [3, 3, 4, 4, 4, 2, 2, 5, 5, 5, 5, 3, 3, 4, 4, 6, 6, 6, 3, 3, 3, 5, 5, 4, 4, 4, 2, 2, 4, 4];
  h.forEach((t, x) => { for (let y = 8 - t; y < 8; y++) P(x, y, y === 8 - t ? 'a' : 'b'); });
});
longe('longe_noite', '#2e4a6c', '#28425f'); longe('longe_dia', '#7da0b4', '#6f93a8');
// janelas que acendem e apagam devagar (3 quadros a 1 fps) por cima dos prédios da cidade
anim(c, 'luzes', 30, 12, 3, 1, { w: '#e6bd74', y: '#f3d99a' }, (P, f) => {
  const jan = [[4, 3], [5, 6], [4, 8], [11, 6], [13, 8], [20, 5], [21, 7], [27, 6], [26, 8], [19, 2], [28, 5], [12, 4]];
  jan.forEach(([x, y], i) => { if ((i + f) % 3 !== 0) P(x, y, i % 2 ? 'w' : 'y'); });
});
// vaso de planta no peitoril: as folhas balançam (2 quadros a 1 fps)
anim(c, 'vaso', 10, 12, 2, 1, { g: '#3f8a56', G: '#5cb06e', p: '#a0663e', P: '#bb7c4f', k: '#15263b' }, (P, f) => {
  const folhas = f ? ['.G.....G..', '.GG...GG..', '..GG.GG...', '...GGG....', '...kGk....'] : ['..G...G...', '.GG...GG..', '.GGG.GGG..', '..GGGGG...', '...kGk....'];
  folhas.forEach((row, y) => [...row].forEach((ch, x) => ch !== '.' && P(x, y, ch === 'k' ? 'g' : ch)));
  ['.pPPPPp...', '..pppp....'.padEnd(10, '.'), '..pppp....', '...pp.....'].forEach((row, y) => [...row].forEach((ch, x) => ch !== '.' && P(x, y + 7, ch)));
});

const L = [];
const mix = (a, b, t) => { const h = s => [1, 3, 5].map(i => parseInt(s.slice(i, i + 2), 16)); const A = h(a), B = h(b); return '#' + A.map((v, k) => Math.round(v + (B[k] - v) * t).toString(16).padStart(2, '0')).join(''); };
// parede de dentro: tom escuro com um leve degradê, atrás da hora
for (let i = 0; i < 4; i++) L.push({ type: 'rect', x: 0, y: i * 26, w: 240, h: 26, color: mix('#0e1a2c', '#16253c', i / 3) });
L.push({ type: 'rect', x: 0, y: 104, w: 240, h: 136, color: '#16253c' });
// moldura da janela (a do pacote antigo)
L.push(...ORIG.layers.filter(l => l.type === 'rect' && l.x === 14 && l.y === 105));
// vidro: degradê de dia e de noite
const vidro = (a, b, when) => { for (let i = 0; i < 6; i++) L.push({ type: 'rect', x: 20, y: 111 + i * 16, w: 200, h: 16, color: mix(a, b, i / 5), when }); };
vidro('#5f8fb0', '#c8dcdc', 'day'); vidro('#16264a', '#33466a', 'night');
// estrelas da noite (retângulos fixos) e o sol e a lua do pacote antigo
for (const [x, y] of [[40, 120], [66, 128], [96, 118], [140, 126], [196, 116], [208, 138], [30, 140]]) L.push({ type: 'rect', x, y, w: 3, h: 3, color: '#dfe6ef', when: 'night' });
L.push(...ORIG.layers.filter(l => l.type === 'circle'));
L.push({ type: 'sprite', sprite: 'longe_noite', size: 6, x: 30, y: 128, when: 'night' }, { type: 'sprite', sprite: 'longe_dia', size: 6, x: 30, y: 128, when: 'day' });
L.push(...ORIG.layers.filter(l => l.type === 'sprite' && l.sprite === 'cidade'));
L.push({ type: 'sprite', sprite: 'luzes', size: 6, x: 30, y: 135 });
L.push(...ORIG.layers.filter(l => l.type === 'sprite' && l.when === 'rain'));
// travessas da janela e peitoril (do pacote antigo)
L.push(...ORIG.layers.filter(l => l.type === 'rect' && ((l.x === 116) || (l.y === 159) || (l.y === 209))));
L.push({ type: 'sprite', sprite: 'vaso', size: 3, x: 186, y: 177 });
L.push(...ORIG.layers.filter(l => l.type === 'text' || l.type === 'bar').map(l => (l.font === 'outfit' ? { ...l, overlay: true } : l)));
write(c, { id: 'janela', name: 'Janela', name_en: 'Window', author: 'davicorrea0',
  desc: 'Uma cidade vista da janela, com prédios ao fundo, janelas acendendo e a chuva conforme o clima real',
  desc_en: 'A city seen through the window, with distant buildings, lights switching on and rain following the real weather',
  bg: '#111e32' }, L, saida('janela'));
