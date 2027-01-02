// Gera o painel comprimido (gzip) a partir de web/index.html em web/out/panel-<hash>.html.gz (vai para o
// site e daí para a memória de arquivos do relógio) e smalltv-pomodoro/web.h com o carregador e o hash.
// O navegador descompacta sozinho (Content-Encoding: gzip). ~70 KB viram ~19 KB.
// Edite web/index.html (inglês/espanhol: web/i18n.json; os outros: web/i18n-<código>.json) e rode este script
// (sim/build.sh já roda). Com o terser instalado (npm install em web/), o JavaScript sai minificado.
//
// Os dicionários não vão na flash: o painel busca no site panel/i18n-<código>.json; os outros idiomas
// ficam em arquivos próprios, baixados só quando escolhidos. Os códigos são hashes trocados no HTML.
// O cartão de compartilhar (web/share.js) idem, como panel/share-<código>.js, baixado só na hora de compartilhar,
// e o editor de mostrador (web/editor.js), como panel/editor-<código>.js, baixado só ao abrir o editor.
// A cada versão, publique os arquivos de web/out/ na pasta panel/ do site (gh-pages).
const fs = require('fs'), path = require('path'), zlib = require('zlib'), crypto = require('crypto');
const src = path.join(__dirname, 'index.html');
const out = path.join(__dirname, '..', 'smalltv-pomodoro', 'web.h');

(async () => {
  let html = fs.readFileSync(src, 'utf8');
  const dict = fs.readFileSync(path.join(__dirname, 'i18n.json'));
  const ver = crypto.createHash('sha1').update(dict).digest('hex').slice(0, 10);
  html = html.replace(/__I18V__/g, ver).replace(/__I18I__/g, 'sha384-' + crypto.createHash('sha384').update(dict).digest('base64'));
  fs.mkdirSync(path.join(__dirname, 'out'), { recursive: true });
  fs.writeFileSync(path.join(__dirname, 'out', `i18n-${ver}.json`), dict);
  const extraI18n = [];
  for (const l of ['de', 'ru', 'fr', 'zh', 'ko']) {
    const d = fs.readFileSync(path.join(__dirname, `i18n-${l}.json`));
    const v = crypto.createHash('sha1').update(d).digest('hex').slice(0, 10);
    const sri = 'sha384-' + crypto.createHash('sha384').update(d).digest('base64');
    html = html.replace(new RegExp(`__I18${l.toUpperCase()}V__`, 'g'), v).replace(new RegExp(`__I18${l.toUpperCase()}I__`, 'g'), sri);
    const file = `i18n-${l}-${v}.json`;
    fs.writeFileSync(path.join(__dirname, 'out', file), d);
    extraI18n.push(file);
  }
  // pacotes de idioma da tela (scripts/idioma-pacote.cjs): panel/lang-<código>-<versão>.pack com SRI, baixados pelo
  // painel só quando a pessoa escolhe o idioma; o CRC vai junto para o painel saber se o relógio tem o pacote atual
  const { montar: montarPacote } = require('../scripts/idioma-pacote.cjs');
  for (const l of ['zh', 'ko']) {
    const d = montarPacote(l);
    const v = crypto.createHash('sha1').update(d).digest('hex').slice(0, 10);
    const sri = 'sha384-' + crypto.createHash('sha384').update(d).digest('base64');
    const crc = d.readUInt32LE(40).toString(16).padStart(8, '0');
    const L = l.toUpperCase();
    html = html.replace(new RegExp(`__LP${L}V__`, 'g'), v).replace(new RegExp(`__LP${L}I__`, 'g'), sri).replace(new RegExp(`__LP${L}C__`, 'g'), crc);
    const file = `lang-${l}-${v}.pack`;
    fs.writeFileSync(path.join(__dirname, 'out', file), d);
    extraI18n.push(file);
  }
  // fusos (web/tz.json, gerado por web/tzgen.sh da tzdata): idem, panel/tz-<código>.json com SRI, baixado só
  // quando a pessoa escolhe a cidade (o relógio recebe a regra POSIX pronta)
  const tz = fs.readFileSync(path.join(__dirname, 'tz.json'));
  const tzv = crypto.createHash('sha1').update(tz).digest('hex').slice(0, 10);
  html = html.replace(/__TZV__/g, tzv).replace(/__TZI__/g, 'sha384-' + crypto.createHash('sha384').update(tz).digest('base64'));
  fs.writeFileSync(path.join(__dirname, 'out', `tz-${tzv}.json`), tz);
  // cartão de compartilhar: web/share.js vai para o site como panel/share-<código>.js (minificado, se der)
  let share = fs.readFileSync(path.join(__dirname, 'share.js'), 'utf8');

  // JavaScript minificado pelo terser, se estiver instalado (só renomeia o que é local: o HTML chama funções globais)
  let terser = null;
  try { terser = require('terser'); } catch (e) { console.log('aviso: sem o terser (npm install em web/), o painel fica ~1 KB maior'); }
  // outra versão do terser gera outro painel: o web.h não bate com o do CI e o painel publicado fica sem dono
  if (terser) {
    const quer = require('./package.json').devDependencies.terser, tem = require('terser/package.json').version;
    if (tem !== quer) { console.error(`ERRO: terser ${tem} instalado, o projeto usa ${quer}. Rode npm ci em web/.`); process.exit(1); }
  }
  if (terser) share = (await terser.minify(share, { compress: { passes: 2 }, format: { comments: false } })).code;
  // nome pelo conteúdo publicado (depois do terser): build com e sem terser não disputam o mesmo panel/*.js no site
  const shv = crypto.createHash('sha1').update(share).digest('hex').slice(0, 10);
  html = html.replace(/__SHV__/g, shv);
  fs.writeFileSync(path.join(__dirname, 'out', `share-${shv}.js`), share);
  // SRI do arquivo publicado (já minificado): o navegador recusa rodar se o site servir outra coisa
  html = html.replace(/__SHI__/g, 'sha384-' + crypto.createHash('sha384').update(share).digest('base64'));
  // editor de mostrador: web/editor.js vai para o site como panel/editor-<código>.js, igual ao cartão
  let edit = fs.readFileSync(path.join(__dirname, 'editor.js'), 'utf8');
  if (terser) edit = (await terser.minify(edit, { compress: { passes: 2 }, format: { comments: false } })).code;
  const edv = crypto.createHash('sha1').update(edit).digest('hex').slice(0, 10);  // pelo conteúdo publicado, como o cartão
  html = html.replace(/__EDV__/g, edv);
  fs.writeFileSync(path.join(__dirname, 'out', `editor-${edv}.js`), edit);
  html = html.replace(/__EDI__/g, 'sha384-' + crypto.createHash('sha384').update(edit).digest('base64'));
  // codec QOI-565/QA65: web/qoi.js vai para o site como panel/qoi-<código>.js, baixado sob demanda com SRI
  let qoiJs = fs.readFileSync(path.join(__dirname, 'qoi.js'), 'utf8');
  if (terser) qoiJs = (await terser.minify(qoiJs, { compress: { passes: 2 }, format: { comments: false } })).code;
  const qov = crypto.createHash('sha1').update(qoiJs).digest('hex').slice(0, 10);
  html = html.replace(/__QOV__/g, qov);
  fs.writeFileSync(path.join(__dirname, 'out', `qoi-${qov}.js`), qoiJs);
  html = html.replace(/__QOI__/g, 'sha384-' + crypto.createHash('sha384').update(qoiJs).digest('base64'));
  // LQIP 8x8 RGB (12 bits por pixel) dos mostradores embutidos (web/lqip.json, gerado a partir de sim/out/face-*.raw)
  const lqipPath = path.join(__dirname, 'lqip.json');
  const lqip = fs.existsSync(lqipPath) ? JSON.parse(fs.readFileSync(lqipPath, 'utf8')) : [];
  if (!lqip.length) for (let i = 0; ; i++) {
    const rawPath = path.join(__dirname, '..', 'sim', 'out', `face-${i}.raw`);
    if (!fs.existsSync(rawPath)) break;
    const raw = fs.readFileSync(rawPath);
    if (raw.length !== 240 * 240 * 2) break;
    let s = '';
    for (let by = 0; by < 8; by++) for (let bx = 0; bx < 8; bx++) {
      let r = 0, g = 0, b = 0;
      for (let dy = 0; dy < 30; dy++) for (let dx = 0; dx < 30; dx++) {
        const px = raw.readUInt16LE(((by * 30 + dy) * 240 + (bx * 30 + dx)) * 2);
        r += ((px >> 11) & 31) * 255 / 31;
        g += ((px >> 5) & 63) * 255 / 63;
        b += (px & 31) * 255 / 31;
      }
      const h = v => Math.min(15, Math.round((v / 900) / 17)).toString(16);
      s += h(r) + h(g) + h(b);
    }
    lqip.push(s);
  }
  html = html.replace(/__LQIP__/g, JSON.stringify(lqip));
  // minifica CSS mantendo o espaço antes de ':' em seletores filhos (ex.: html.sk :is(...)), e minifica todos os <script>
  html = html.replace(/<style>([\s\S]*?)<\/style>/g, (_, css) => '<style>' + css
    .replace(/\/\*[\s\S]*?\*\//g, '').replace(/\s*([{};,])\s*/g, '$1').replace(/:\s+/g, ':').replace(/;}/g, '}').trim() + '</style>');
  if (terser) {
    const parts = [];
    let pos = 0;
    for (;;) {
      const a = html.indexOf('<script>', pos);
      if (a < 0) { parts.push(html.slice(pos)); break; }
      const b = html.indexOf('</script>', a);
      parts.push(html.slice(pos, a + 8));
      parts.push((await terser.minify(html.slice(a + 8, b), { compress: { passes: 2 }, format: { comments: false } })).code);
      pos = b;
    }
    html = parts.join('');
  }

  // tira o que o navegador não usa antes de comprimir: comentários de linha inteira (HTML e JS) e indentação
  const stripComments = s => { let p; do { p = s; s = s.replace(/<!--[\s\S]*?-->/g, ''); } while (s !== p); return s; };
  const min = stripComments(html).split('\n').map(l => l.trim()).filter(l => l && !l.startsWith('//')).join('\n');
  const gzip = s => {
    const g = zlib.gzipSync(s, { level: 9 });
    g[4] = g[5] = g[6] = g[7] = 0;  // zera o horário no cabeçalho gzip: mesmo HTML -> mesmo arquivo
    return g;
  };
  const gz = gzip(min);
  // o relógio recusa em /api/panel um painel maior que isto (storage_stats.cpp): publicar assim deixaria todos sem painel
  const TETO = 65536;
  if (gz.length > TETO) { console.error(`ERRO: painel com ${gz.length} bytes comprimidos; o relógio aceita até ${TETO}. Nada foi gravado.`); process.exit(1); }
  if (gz.length > TETO * 0.9) console.log(`aviso: painel com ${gz.length} de ${TETO} bytes: perto do limite do relógio`);
  // A partir da 1.19 o painel não vai na flash do programa: fica na memória de arquivos do relógio como
  // /www/<hash>.gz. O site publica panel/panel-<hash>.html.gz (nunca sobrescrever: cada firmware pede o seu)
  // e o firmware só serve o arquivo cujo SHA-256 bate com o PANEL_HASH abaixo.
  const sha = crypto.createHash('sha256').update(gz);
  const hash = sha.copy().digest('hex').slice(0, 24), sri = 'sha256-' + sha.digest('base64');
  const file = `panel-${hash}.html.gz`;
  fs.writeFileSync(path.join(__dirname, 'out', file), gz);
  // carregador mínimo (web/loader.html), este sim na flash: instala o painel na primeira vez
  const loader = gzip(stripComments(fs.readFileSync(path.join(__dirname, 'loader.html'), 'utf8'))
    .replace(/__PANEL_FILE__/g, file).replace(/__PANEL_SRI__/g, sri).split('\n').map(l => l.trim()).filter(l => l).join('\n'));
  let h = '// Gerado por web/build.js a partir de web/index.html e web/loader.html — não edite à mão.\n';
  h += '#pragma once\n#include <pgmspace.h>\n\n';
  h += `// painel desta versão: ${file} (${gz.length} bytes), SRI ${sri}\n`;
  // o gzip do Node (zlib com otimizações do processador) pode dar bytes diferentes em outra máquina com o mesmo
  // conteúdo; esta linha só depende do conteúdo e é o que o build automático do GitHub compara
  h += `// conteúdo do painel antes do gzip: sha256 ${crypto.createHash('sha256').update(min).digest('hex')}\n`;
  h += `#define PANEL_HASH "${hash}"  // 24 primeiros hex do SHA-256: nome do arquivo em /www\n`;
  h += `static const uint8_t LOADER_HTML_GZ[${loader.length}] PROGMEM = {`;
  for (let i = 0; i < loader.length; i++) h += (i % 24 ? '' : '\n  ') + '0x' + loader[i].toString(16).padStart(2, '0') + ',';
  h += '\n};\n';
  fs.writeFileSync(out, h);
  // para o latest.json e o scripts/publicar.sh ("site": os arquivos que vão para panel/ no site)
  fs.writeFileSync(path.join(__dirname, 'out', 'panel.json'), JSON.stringify({ panel: file, psri: sri, psize: gz.length,
    site: [file, `i18n-${ver}.json`, ...extraI18n, `tz-${tzv}.json`, `share-${shv}.js`, `editor-${edv}.js`, `qoi-${qov}.js`] }) + '\n');
  console.log(`painel: ${(fs.statSync(src).size / 1024).toFixed(1)} KB -> ${(gz.length / 1024).toFixed(1)} KB (gzip) em ${file}; carregador na flash: ${loader.length} bytes; dicionário i18n-${ver}.json, fusos tz-${tzv}.json, cartão share-${shv}.js, editor editor-${edv}.js (${edit.length} bytes), qoi qoi-${qov}.js (${qoiJs.length} bytes)`);
})();
