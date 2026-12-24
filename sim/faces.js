// Gera as prévias dos mostradores para a galeria do painel web, a partir de sim/out/face-N.raw:
//  - docs/faces/face-N.png (240x240) para o README e para o site (gh-pages img/faces/), de onde o
//    painel do relógio carrega as prévias dos mostradores embutidos (não ocupam a flash do relógio)
// Rode depois do simulador (sim/build.sh já chama este script).
const fs = require('fs'), path = require('path');
const { png240: png } = require('./png_240.cjs');
const root = path.join(__dirname, '..');

fs.mkdirSync(path.join(root, 'docs', 'faces'), { recursive: true });
let n = 0, total = 0;
for (; ; n++) {
  const src = path.join(__dirname, 'out', `face-${n}.raw`);
  if (!fs.existsSync(src)) break;
  const p = png(fs.readFileSync(src));
  fs.writeFileSync(path.join(root, 'docs', 'faces', `face-${n}.png`), p);
  total += p.length;
}
// Prévias traduzidas para o site (gh-pages img/faces/<idioma>/face-N.png): ficam fora do git principal
const i18nIn = path.join(__dirname, 'out', 'i18n');
let nI18n = 0;
if (fs.existsSync(i18nIn)) {
  for (const lang of fs.readdirSync(i18nIn).sort()) {
    const ld = path.join(i18nIn, lang);
    if (!fs.statSync(ld).isDirectory()) continue;
    const files = fs.readdirSync(ld).filter(f => /^face-\d+\.raw$/.test(f)).sort();
    if (!files.length) continue;
    const outDir = path.join(__dirname, 'out', 'faces-i18n', lang);
    fs.mkdirSync(outDir, { recursive: true });
    for (const f of files) {
      fs.writeFileSync(path.join(outDir, f.replace(/\.raw$/, '.png')), png(fs.readFileSync(path.join(ld, f))));
      nI18n++;
    }
  }
}
console.log(`${n} prévias, ${(total / 1024).toFixed(1)} KB${nI18n ? ` (+${nI18n} traduzidas em out/faces-i18n)` : ''}`);
