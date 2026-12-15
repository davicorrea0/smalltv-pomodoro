'use strict';

const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const seeds = path.join(__dirname, 'apps-seeds');
const clawd = require('./apps-seeds/tokensmall-clawd.json').sprites;
const codex = require('./apps-seeds/tokensmall-codex.json').sprites;

// Cada célula do pacote de origem vira um pixel. O rosto e o boné passam
// para o mesmo sprite do corpo, com a paleta e os desenhos originais.
function pose(w, h, parts, fps) {
  const pal = Object.assign({}, ...parts.map(([sprite]) => sprite.pal));
  const frames = parts[0][3].map((_, index) => {
    const grid = Array.from({ length: h }, () => Array(w).fill('.'));
    for (const [sprite, x, y, indices] of parts) {
      const frame = sprite.px || sprite.frames[indices[index]];
      frame.forEach((row, j) => [...row].forEach((color, i) => {
        if (color !== '.') grid[y + j][x + i] = color;
      }));
    }
    return grid.map(row => row.join(''));
  });
  return fps ? { fps, pal, frames } : { pal, px: frames[0] };
}

const sprites = {
  c_dorme: pose(32, 24, [[clawd.dorme, 0, 9, [0]], [clawd.bone, 5, 0]]),
  c_trab: pose(32, 24, [[clawd.trab, 0, 9, [0, 2, 4, 6]], [clawd.olhos, 7, 12, [4, 5, 8, 13]], [clawd.bone, 5, 0]], 4),
  c_zero: pose(32, 24, [[clawd.festa, 0, 6, [2]], [clawd.bone, 5, 0]]),
  x_dorme: pose(32, 21, [[codex.dorme, 0, 2, [0]]]),
  x_trab: pose(32, 21, [[codex.trab, 0, 2, [0, 0, 0, 0]], [codex.rosto, 10, 8, [0, 2, 4, 6]]], 4),
  x_zero: pose(32, 21, [[codex.festa, 0, 0, [0]]]),
};

const fg = '#f4f2fa';
const muted = '#b5b1c4';
const text = (x, y, size, value, color = fg, options = {}) =>
  ({ type: 'text', x, y, font: 'pixel', size, text: value, color, ...options });
const rect = (x, y, w, h, color, options = {}) =>
  ({ type: 'rect', x, y, w, h, color, ...options });

function card(y, name, prefix, color, bg, track) {
  const daily = `x.tk_${prefix}5`, reset = `${daily}r`, weekly = `x.tk_${prefix}7`;
  const zero = `${daily}=0`, dash = `${daily}=--`;
  const mascotY = y + (prefix === 'c' ? 5 : 8);
  const mascot = (mood, when) =>
    ({ type: 'sprite', x: 183, y: mascotY, size: 1, sprite: `${prefix}_${mood}`, when });
  const bar = (dy, h, value) =>
    ({ type: 'bar', x: 22, y: y + dy, w: 196, h, r: 1, value, max: 100, color, track });
  return [
    rect(10, y, 220, 96, bg, { r: 8 }),
    text(22, y + 8, 2, name, color),
    mascot('dorme', `!${daily}`),
    mascot('trab', daily),
    // O fundo apaga a pose anterior quando a condição de ausência ou zero é verdadeira.
    rect(183, mascotY, 32, 24, bg, { when: dash }),
    mascot('dorme', dash),
    rect(183, mascotY, 32, 24, bg, { when: zero }),
    mascot('zero', zero),
    text(22, y + 38, 1, '5 h', muted),
    text(44, y + 27, 4, '--', fg, { when: `!${daily}` }),
    text(44, y + 27, 4, `{${daily}}%`, fg, { when: daily }),
    rect(44, y + 27, 96, 32, bg, { when: dash }),
    text(44, y + 27, 4, '--', fg, { when: dash }),
    rect(44, y + 27, 48, 32, bg, { when: zero }),
    text(44, y + 27, 4, '0%', fg, { when: zero }),
    text(218, y + 32, 1, { pt: 'Reinicia em', en: 'Resets in', es: 'Reinicia en' }, muted, { align: 'right' }),
    text(218, y + 43, 2, `{${reset}}`, fg, { align: 'right' }),
    bar(60, 6, daily),
    text(22, y + 73, 1, { pt: 'Semana', en: 'Week', es: 'Semana' }, muted),
    text(218, y + 70, 2, `{${weekly}}`, fg, { align: 'right' }),
    bar(88, 3, weekly),
  ];
}

const meta = {
  format: 2, author: 'davicorrea0', id: 'tokensmall-combinado',
  name: 'Uso de IA: Claude e Codex',
  name_en: 'AI usage: Claude and Codex',
  name_es: 'Uso de IA: Claude y Codex',
  desc: 'Limites de 5 h e da semana. Arte MIT: Clawd Quest e TokenTV.',
  bg: '#12121a',
};
const layers = [
  text(120, 10, 2, '{HH}:{MM}', muted, { align: 'center' }),
  ...card(30, 'Claude', 'c', '#efa383', '#262027', '#4d3a43'),
  ...card(133, 'Codex', 'x', '#bbb9ff', '#222239', '#414263'),
];

let bytes = 0;
for (const s of Object.values(sprites)) {
  const frames = s.frames || [s.px];
  assert(frames.length <= 16 && Object.keys(s.pal).length <= 15);
  bytes += 34 + frames.length * Math.ceil(frames[0].length * frames[0][0].length / 2);
}
const refs = new Set(layers.flatMap(l => [l.when?.replace(/^!/, ''), l.value]).filter(Boolean));
assert(Object.keys(sprites).length <= 12 && bytes <= 8192);
assert(layers.length <= 48 && layers.filter(l => l.motion).length <= 12 && refs.size <= 8);
const json = [
  '{',
  ...Object.entries(meta).map(([key, value]) => `  "${key}": ${JSON.stringify(value)},`),
  '  "sprites": {',
  Object.entries(sprites).map(([key, value]) => `    "${key}": ${JSON.stringify(value)}`).join(',\n'),
  '  },',
  '  "layers": [',
  layers.map(layer => `    ${JSON.stringify(layer)}`).join(',\n'),
  '  ]',
  '}',
  '',
].join('\n');
assert(Buffer.byteLength(json) <= 24576);
fs.writeFileSync(path.join(seeds, 'tokensmall-combinado.json'), json);
console.log(`tokensmall-combinado: ${layers.length} camadas, ${Object.keys(sprites).length} sprites, ${bytes} B de sprites, ${refs.size} referências, ${Buffer.byteLength(json)} B de JSON`);
