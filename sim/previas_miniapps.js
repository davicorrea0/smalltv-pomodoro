'use strict';
const fs = require('fs');
const path = require('path');
const zlib = require('zlib');
const { spawnSync } = require('child_process');

// Miniapp novo: acrescente apenas mais um par nesta lista.
const MINIAPPS = [
  ['../docs/exemplos/casa-lavadora.json', 'miniapps-estados/casa-lavadora.json'],
  ['../docs/exemplos/casa-luzes.json', 'miniapps-estados/casa-luzes.json'],
  ['../docs/exemplos/casa-tomadas.json', 'miniapps-estados/casa-tomadas.json'],
  ['../docs/exemplos/musica-vidro.json', 'miniapps-estados/musica-vidro.json'],
  ['../docs/exemplos/musica-player.json', 'miniapps-estados/musica-player.json'],
  ['../docs/exemplos/musica-mini.json', 'miniapps-estados/musica-mini.json'],
  ['apps-seeds/tokensmall.json', 'miniapps-estados/tokensmall.json'],
  ['apps-seeds/tokensmall-arcade.json', 'miniapps-estados/tokensmall-arcade.json'],
  ['apps-seeds/tokensmall-clawd.json', 'miniapps-estados/tokensmall-clawd.json'],
  ['apps-seeds/tokensmall-codex.json', 'miniapps-estados/tokensmall-codex.json'],
  ['apps-seeds/tokensmall-clawd-mesa.json', 'miniapps-estados/tokensmall-clawd-mesa.json'],
  ['apps-seeds/tokensmall-clawd-rosto.json', 'miniapps-estados/tokensmall-clawd-rosto.json'],
  ['apps-seeds/tokensmall-trio.json', 'miniapps-estados/tokensmall-trio.json'],
  ['apps-seeds/tokensmall-combinado.json', 'miniapps-estados/tokensmall-combinado.json'],
  ['../miniapps/social/social-contador.json', 'miniapps-estados/social-contador.json'],
];

const T = [];
for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; T[n] = c >>> 0; }
const crc = b => { let c = 0xffffffff; for (const x of b) c = T[(c ^ x) & 255] ^ (c >>> 8); return (c ^ 0xffffffff) >>> 0; };
const chunk = (t, d) => { const l = Buffer.alloc(4); l.writeUInt32BE(d.length); const td = Buffer.concat([Buffer.from(t), d]); const c = Buffer.alloc(4); c.writeUInt32BE(crc(td)); return Buffer.concat([l, td, c]); };
function png(raw565, largura, altura = 240) {
  const raw = Buffer.alloc((largura * 3 + 1) * altura);
  for (let y = 0; y < altura; y++) for (let x = 0; x < largura; x++) {
    const v = raw565.readUInt16LE((y * largura + x) * 2), o = y * (largura * 3 + 1) + 1 + x * 3;
    raw[o] = ((v >> 11) & 31) * 255 / 31; raw[o + 1] = ((v >> 5) & 63) * 255 / 63; raw[o + 2] = (v & 31) * 255 / 31;
  }
  const ih = Buffer.alloc(13); ih.writeUInt32BE(largura, 0); ih.writeUInt32BE(altura, 4); ih[8] = 8; ih[9] = 2;
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ih), chunk('IDAT', zlib.deflateSync(raw, { level: 9 })), chunk('IEND', Buffer.alloc(0))]);
}

function pixelsPng(arq) {
  const b = fs.readFileSync(arq);
  if (!b.subarray(0, 8).equals(Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]))) throw new Error(`PNG invalido: ${arq}`);
  let p = 8, largura = 0, altura = 0; const idat = [];
  while (p < b.length) {
    const n = b.readUInt32BE(p), tipo = b.toString('ascii', p + 4, p + 8), dados = b.subarray(p + 8, p + 8 + n); p += n + 12;
    if (tipo === 'IHDR') { largura = dados.readUInt32BE(0); altura = dados.readUInt32BE(4); if (dados[8] !== 8 || dados[9] !== 2) throw new Error(`PNG nao e RGB 8 bits: ${arq}`); }
    if (tipo === 'IDAT') idat.push(dados);
    if (tipo === 'IEND') break;
  }
  const filtrado = zlib.inflateSync(Buffer.concat(idat)), passo = largura * 3 + 1, pixels = Buffer.alloc(largura * altura * 3);
  if (filtrado.length !== passo * altura) throw new Error(`tamanho PNG inesperado: ${arq}`);
  for (let y = 0; y < altura; y++) { if (filtrado[y * passo] !== 0) throw new Error(`filtro PNG inesperado em ${arq}, linha ${y}`); filtrado.copy(pixels, y * largura * 3, y * passo + 1, (y + 1) * passo); }
  return { largura, altura, pixels };
}

function tira(quadros) {
  const saida = Buffer.alloc(quadros.length * 240 * 240 * 2), linha = 240 * 2;
  for (let y = 0; y < 240; y++) quadros.forEach((q, i) => q.copy(saida, (y * quadros.length + i) * linha, y * linha, (y + 1) * linha));
  return saida;
}

// Uso de IA com mascotes (miniapps/tokensmall): arte MIT de terceiros e marcas de terceiros. O crédito e o aviso vão
// para o catálogo e aparecem na loja do painel e no site (as licenças ficam em sim/apps-seeds/LICENSE-*.txt).
const DOC_IA = 'https://github.com/davicorrea0/smalltv-pomodoro/blob/main/miniapps/tokensmall/README.md';
const CREDITO_IA = {
  pt: 'Arte: Clawd Quest (MIT, © 2026 ImTBY) e TokenTV (MIT, © 2026 click6067-ship-it). Não oficial: Claude é marca da Anthropic, Codex da OpenAI e Antigravity do Google.',
  en: 'Art: Clawd Quest (MIT, © 2026 ImTBY) and TokenTV (MIT, © 2026 click6067-ship-it). Unofficial: Claude is a trademark of Anthropic, Codex of OpenAI and Antigravity of Google.',
  es: 'Arte: Clawd Quest (MIT, © 2026 ImTBY) y TokenTV (MIT, © 2026 click6067-ship-it). No oficial: Claude es marca de Anthropic, Codex de OpenAI y Antigravity de Google.',
};
const LOJA_OFICIAL = [
  {
    rel: '../docs/exemplos/casa-lavadora.json',
    fw: '1.26.5',
    group: 'casa',
    doc: 'https://github.com/davicorrea0/smalltv-pomodoro/blob/main/docs/exemplos/README.md',
  },
  {
    rel: '../docs/exemplos/casa-luzes.json',
    fw: '1.26.5',
    group: 'casa',
    doc: 'https://github.com/davicorrea0/smalltv-pomodoro/blob/main/docs/exemplos/README.md',
  },
  {
    rel: '../docs/exemplos/casa-tomadas.json',
    fw: '1.26.5',
    group: 'casa',
    doc: 'https://github.com/davicorrea0/smalltv-pomodoro/blob/main/docs/exemplos/README.md',
  },
  {
    rel: '../docs/exemplos/musica-vidro.json',
    fw: '1.27.0',
    group: 'musica',
    doc: 'https://github.com/davicorrea0/smalltv-pomodoro/blob/main/miniapps/musica/README.md',
  },
  {
    rel: '../docs/exemplos/musica-player.json',
    fw: '1.27.0',
    group: 'musica',
    doc: 'https://github.com/davicorrea0/smalltv-pomodoro/blob/main/miniapps/musica/README.md',
  },
  {
    rel: '../docs/exemplos/musica-mini.json',
    fw: '1.27.0',
    group: 'musica',
    doc: 'https://github.com/davicorrea0/smalltv-pomodoro/blob/main/miniapps/musica/README.md',
  },
  {
    rel: 'apps-seeds/tokensmall-trio.json',
    fw: '1.26.5',
    group: 'ia',
    doc: DOC_IA,
    credit: CREDITO_IA,
  },
  {
    rel: 'apps-seeds/tokensmall-arcade.json',
    fw: '1.26.5',
    group: 'ia',
    doc: DOC_IA,
    credit: CREDITO_IA,
  },
  {
    rel: 'apps-seeds/tokensmall-clawd-rosto.json',
    fw: '1.26.5',
    group: 'ia',
    doc: DOC_IA,
    credit: CREDITO_IA,
  },
  {
    rel: 'apps-seeds/tokensmall-clawd.json',
    fw: '1.26.5',
    group: 'ia',
    doc: DOC_IA,
    credit: CREDITO_IA,
  },
  {
    rel: 'apps-seeds/tokensmall-codex.json',
    fw: '1.26.5',
    group: 'ia',
    doc: DOC_IA,
    credit: CREDITO_IA,
  },
  {
    rel: 'apps-seeds/tokensmall-clawd-mesa.json',
    fw: '1.26.5',
    group: 'ia',
    doc: DOC_IA,
    credit: CREDITO_IA,
  },  {
    rel: 'apps-seeds/tokensmall-combinado.json',
    fw: '1.26.5',
    group: 'ia',
    doc: DOC_IA,
    credit: CREDITO_IA,
  },
];

function camposDoPacote(pacoteJson) {
  const seen = new Set();
  const push = s => {
    if (typeof s !== 'string') return;
    for (const m of s.matchAll(/\{[xt]\.([a-z0-9_]+)\}/g)) seen.add(m[1]);
    const m2 = s.match(/^!?[xt]\.([a-z0-9_]+)/);
    if (m2) seen.add(m2[1]);
  };
  for (const l of pacoteJson.layers || []) {
    push(l.when); push(l.value); push(l.max);
    if (typeof l.text === 'string') push(l.text);
    else if (l.text && typeof l.text === 'object') Object.values(l.text).forEach(push);
  }
  return [...seen];
}

// Nome e descrição do catálogo (painel e site) em português correto: no .json do pacote eles ficam sem acento, por causa
// da fonte do relógio
const TEXTOS_LOJA = {
  "musica-vidro": {
    "name": "Música vidro",
    "name_en": "Now playing (glass)",
    "name_es": "Música cristal",
    "desc": "Capa em tela cheia com um desfoque leve de baixo para cima e o texto direto sobre ela, sem caixas",
    "desc_en": "Full-screen cover with a light bottom-up blur and the text right on top, no boxes",
    "desc_es": "Portada a pantalla completa con un desenfoque leve de abajo hacia arriba y el texto encima, sin cajas"
  },
  "musica-player": {
    "name": "Música",
    "name_en": "Now playing",
    "name_es": "Música",
    "desc": "Capa do álbum ao vivo com barra embaixo, progresso na linha divisória e a hora",
    "desc_en": "Live album cover with a bottom bar, progress on the divider line and the time",
    "desc_es": "Portada del álbum en vivo con barra inferior, progreso en la línea divisoria y la hora"
  },
  "musica-mini": {
    "name": "Música miniplayer",
    "name_en": "Now playing (mini)",
    "name_es": "Música mini",
    "desc": "Cartão no estilo de miniplayer: capa com cantos arredondados, botão de tocar e pausar ao lado e uma linha fina de progresso",
    "desc_en": "Miniplayer-style card: rounded cover, play and pause button on the side and a thin progress line",
    "desc_es": "Tarjeta estilo miniplayer: portada con esquinas redondeadas, botón de reproducir y pausar al lado y una línea fina de progreso"
  },
  "casa-luzes": {
    "desc": "Quais luzes estão acesas, pelo Home Assistant"
  },
  "tokensmall-clawd-mesa": {
    "desc_en": "Clawd typing at the desk, reacting to the 5 h limit (MIT art: Clawd Quest)"
  },
  "tokensmall-clawd": {
    "desc_en": "Big Clawd reacting to Claude's 5 h limit (MIT art: Clawd Quest)"
  },
  "tokensmall-combinado": {
    "desc_en": "Claude and Codex together: 5 h and weekly limits, with a small clock (MIT art: Clawd Quest and TokenTV)",
    "desc_es": "Claude y Codex juntos: límites de 5 h y de la semana, con un reloj pequeño (arte MIT: Clawd Quest y TokenTV)"
  }
};

function gerarCatalogoLoja() {
  return JSON.stringify({
    format: 1,
    apps: LOJA_OFICIAL.map(item => {
      const abs = path.resolve(raiz, item.rel);
      const txt = fs.readFileSync(abs, 'utf8');
      const j = JSON.parse(txt);
      const id = j.id;
      const tx = TEXTOS_LOJA[id] || {};
      return {
        id,
        name: tx.name || j.name || id,
        name_en: tx.name_en || j.name_en || tx.name || j.name || id,
        name_es: tx.name_es || j.name_es || tx.name || j.name || id,
        desc: tx.desc || j.desc || '',
        desc_en: tx.desc_en || j.desc_en || tx.desc || j.desc || '',
        desc_es: tx.desc_es || j.desc_es || tx.desc || j.desc || '',
        author: j.author || '',
        file: `${id}.json`,
        preview: `${id}.png`,
        states: `${id}-estados.png`,
        size: Buffer.byteLength(txt),
        fw: item.fw,
        fields: camposDoPacote(j),
        group: item.group,
        doc: item.doc,
        ...(item.credit ? { credit: item.credit.pt, credit_en: item.credit.en, credit_es: item.credit.es } : {}),
      };
    }),
  }, null, 2) + '\n';
}

const modo = process.argv[2] || '';
if (modo && modo !== '--gravar' && modo !== '--conferir') { console.error('Uso: node sim/previas_miniapps.js [--gravar|--conferir]'); process.exit(1); }
const raiz = __dirname, saida = path.join(raiz, 'out', 'miniapps');
fs.mkdirSync(saida, { recursive: true });
const binario = path.join(raiz, 'out', process.platform === 'win32' ? 'previa_miniapp.exe' : 'previa_miniapp');
for (const [pacoteRel, estadosRel] of MINIAPPS) {
  const pacote = path.resolve(raiz, pacoteRel), estadosArq = path.resolve(raiz, estadosRel);
  const pacoteJson = JSON.parse(fs.readFileSync(pacote, 'utf8')), estados = JSON.parse(fs.readFileSync(estadosArq, 'utf8')), id = pacoteJson.id;
  const r = spawnSync(binario, [pacote, estadosArq, saida], { encoding: 'utf8' });
  if (r.stdout) process.stdout.write(r.stdout);
  if (r.status !== 0) { if (r.stderr) process.stderr.write(r.stderr); else console.error(`nao foi possivel executar ${binario}`); process.exit(1); }
  const quadros = estados.estados.map((_, i) => fs.readFileSync(path.join(saida, `${id}-${i}.raw`)));
  if (!Number.isInteger(estados.capa) || !quadros[estados.capa]) { console.error(`capa invalida em ${estadosRel}`); process.exit(1); }
  fs.writeFileSync(path.join(saida, `${id}.png`), png(quadros[estados.capa], 240));
  fs.writeFileSync(path.join(saida, `${id}-estados.png`), png(tira(quadros), quadros.length * 240));
  if (modo === '--gravar' && pacoteRel.includes('../docs/exemplos/')) for (const sufixo of ['', '-estados']) fs.copyFileSync(path.join(saida, `${id}${sufixo}.png`), path.resolve(raiz, '../docs/exemplos', `${id}${sufixo}.png`));
}
const lojaJson = gerarCatalogoLoja(), lojaDest = path.resolve(raiz, '../docs/exemplos/index.json');
if (modo === '--gravar') fs.writeFileSync(lojaDest, lojaJson);
if (modo === '--conferir') {
  if (!fs.existsSync(lojaDest) || fs.readFileSync(lojaDest, 'utf8') !== lojaJson) {
    console.error('docs/exemplos/index.json difere; rode node sim/previas_miniapps.js --gravar');
    process.exit(1);
  }
  for (const [pacoteRel] of MINIAPPS.filter(([p]) => p.includes('../docs/exemplos/'))) {
    const id = JSON.parse(fs.readFileSync(path.resolve(raiz, pacoteRel), 'utf8')).id;
    for (const sufixo of ['', '-estados']) {
      const atual = path.join(saida, `${id}${sufixo}.png`), salvo = path.resolve(raiz, '../docs/exemplos', `${id}${sufixo}.png`);
      if (!fs.existsSync(salvo)) { console.error(`${salvo} nao existe; rode node sim/previas_miniapps.js --gravar`); process.exit(1); }
      const a = pixelsPng(atual), b = pixelsPng(salvo);
      if (a.largura !== b.largura || a.altura !== b.altura || !a.pixels.equals(b.pixels)) { console.error(`${path.basename(salvo)} difere; rode node sim/previas_miniapps.js --gravar`); process.exit(1); }
    }
  }
  console.log('previas_miniapps: PNGs dos exemplos e catalogo da loja conferem');
}
