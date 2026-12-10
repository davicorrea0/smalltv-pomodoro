// Gerador de SEO do site (scripts/site-seo.cjs): monta um site mínimo numa pasta temporária, roda o gerador e confere
// que title, description, Open Graph, Twitter e JSON-LD não levam número fixo de mostradores (o projeto cresce; número
// escrito envelhece), que a versão continua entrando onde se pede e que rodar de novo não muda nada.
const assert = require('assert'), fs = require('fs'), os = require('os'), path = require('path'), cp = require('child_process');
const ROOT = path.join(__dirname, '..');
const site = fs.mkdtempSync(path.join(os.tmpdir(), 'site-seo-'));
const put = (f, d) => { fs.mkdirSync(path.dirname(path.join(site, f)), { recursive: true }); fs.writeFileSync(path.join(site, f), d); };
const png = Buffer.alloc(32); png.write('\x89PNG', 0, 'latin1'); png.writeUInt32BE(1200, 16); png.writeUInt32BE(630, 20);

put('firmware/latest.json', JSON.stringify({ version: '1.26.5', date: '2026-12-01' }));
put('catalog/index.json', JSON.stringify({ version: 1, faces: Array.from({ length: 7 }, (_, i) => ({ id: 'p' + i, name: 'Pacote ' + i, file: 'p' + i + '.json' })) }));
const n = (fs.readFileSync(path.join(ROOT, 'smalltv-pomodoro/faces_list.h'), 'utf8').match(/\bX\(/g) || []).length;
for (let i = 0; i < n; i++) put(`img/faces/face-${i}.png`, png);
for (const f of ['img/mostradores.png', 'img/jogo/cartao-pt.png', 'img/jogo/cartao-en.png']) put(f, png);
const pagina = '<!doctype html>\n<html>\n<head>\n<meta charset="utf-8">\n<meta name="viewport" content="width=device-width,initial-scale=1">\n</head>\n<body></body>\n</html>\n';
const pares = [['index.html', 'en/index.html'], ['galeria.html', 'en/gallery.html'], ['docs.html', 'en/docs.html'], ['versoes.html', 'en/releases.html'], ['novidades.html', 'en/news.html'], ['jogo.html', 'en/game.html']];
const paginas = pares.map(p => p[0]);
for (const f of pares.flat()) put(f, pagina);

const rodar = () => cp.execFileSync('node', [path.join(ROOT, 'scripts/site-seo.cjs'), site], { encoding: 'utf8' });
const ler = () => pares.flat().map(f => fs.readFileSync(path.join(site, f), 'utf8'));
rodar();
const antes = ler();
rodar();
assert.deepStrictEqual(ler(), antes, 'rodar de novo não muda nada');

// trechos de SEO de todas as páginas, pt e en
const seo = [];
const re = /<title>([^<]*)<\/title>|<meta (?:name|property)="(?:description|og:title|og:description|twitter:title|twitter:description)" content="([^"]*)"|"description":"((?:[^"\\]|\\.)*)"/g;
for (const h of antes) for (const m of h.matchAll(re)) seo.push(m[1] || m[2] || m[3]);
assert(seo.length >= paginas.length * 2 * 5, 'achou os trechos de SEO');
// nenhum número de mostradores (nem a contagem real, nem os 7 pacotes do teste) em texto de busca e compartilhamento
const contagem = new RegExp(`\\b(${n}|7)\\s+(mostrador|built-in|embutid|clock faces|faces|para instalar|installable)`, 'i');
for (const t of seo) {
  assert(!contagem.test(t), `número fixo de mostradores em "${t}"`);
  assert(!/\{\w+\}/.test(t), `marcador sem preencher em "${t}"`);
}
// a mensagem ampla vale na home, pt e en
assert(/em constante evolução/.test(antes[0]), 'home pt com o texto amplo');
assert(/always growing/.test(antes[1]), 'home en com o texto amplo');
// a versão continua entrando onde o texto pede
assert(/atual: 1\.26\.5/.test(antes[paginas.indexOf('versoes.html') * 2]), 'versão na página de versões');
assert(fs.existsSync(path.join(site, 'faces.js')) && fs.existsSync(path.join(site, 'sitemap.xml')));
console.log('site_seo_test: ok');
