// Gera o catálogo de mostradores instaláveis a partir de faces/*.json (rode depois do simulador):
//  - faces/<id>.png: prévia 240x240 renderizada pelo simulador (out/pack-<id>.raw)
//  - faces/catalog.json: lista lida pelo site (galeria) e pelo painel do relógio (instalar)
const fs = require('fs'), path = require('path');
const { png240: png } = require('./png_240.cjs');
const root = path.join(__dirname, '..'), dir = path.join(root, 'faces');
if (!fs.existsSync(dir)) process.exit(0);

// mesmo id que o firmware calcula (facepack.cpp: safeId)
const safeId = s => {
  let o = '';
  for (let c of String(s || '')) {
    c = c.toLowerCase();
    if (/[a-z0-9_-]/.test(c)) o += c; else if (c === ' ' && o && !o.endsWith('-')) o += '-';
    if (o.length >= 23) break;
  }
  return o || 'pacote';
};

const list = [];
for (const f of fs.readdirSync(dir).filter(f => f.endsWith('.json') && f !== 'catalog.json').sort()) {
  const j = JSON.parse(fs.readFileSync(path.join(dir, f), 'utf8'));
  const id = safeId(j.id || j.name);
  const raw = path.join(__dirname, 'out', `pack-${id}.raw`);
  if (fs.existsSync(raw)) fs.writeFileSync(path.join(dir, `${id}.png`), png(fs.readFileSync(raw)));
  list.push({ id, name: j.name || id, author: j.author || '', desc: j.desc || '', file: f, preview: `${id}.png`,
    size: fs.statSync(path.join(dir, f)).size, ...(j.format >= 2 ? { fw: '1.26.0' } : {}) });  // formato 2: cenas 3D, motion...
}
fs.writeFileSync(path.join(dir, 'catalog.json'), JSON.stringify({ format: 1, faces: list }, null, 2) + '\n');
// Prévias de pacotes por idioma (gh-pages catalog/<idioma>/<id>.png): só existem quando diferem do padrão (pt)
const i18nIn = path.join(__dirname, 'out', 'i18n');
let nI18n = 0;
if (fs.existsSync(i18nIn)) {
  for (const lang of fs.readdirSync(i18nIn).sort()) {
    const ld = path.join(i18nIn, lang);
    if (!fs.statSync(ld).isDirectory()) continue;
    const files = fs.readdirSync(ld).filter(f => /^pack-.+\.raw$/.test(f)).sort();
    if (!files.length) continue;
    const outDir = path.join(__dirname, 'out', 'catalog-i18n', lang);
    fs.mkdirSync(outDir, { recursive: true });
    for (const f of files) {
      fs.writeFileSync(path.join(outDir, f.replace(/^pack-/, '').replace(/\.raw$/, '.png')), png(fs.readFileSync(path.join(ld, f))));
      nI18n++;
    }
  }
}
console.log(`catálogo: ${list.length} pacote(s)${nI18n ? ` (+${nI18n} prévias traduzidas em out/catalog-i18n)` : ''}`);
