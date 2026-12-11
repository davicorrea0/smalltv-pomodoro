// Álbum × conferência de JPEG: o GIF na tela lê do mediaFile entre um quadro e outro. Quem decodifica um JPEG fora
// do álbum (conferência do envio e da capa ao vivo em validJpg, camada de imagem em drawJpgAt) abre um arquivo
// próprio (ownOpen/ownClose); se voltasse a usar mediaOpen, fecharia o arquivo do GIF e o álbum pararia.
const source = require('./fonte.cjs');
const fn = (sig) => { const a = source.indexOf(sig); if (a < 0) throw Error('não achei ' + sig); return source.slice(a, source.indexOf('\n}', a)); };
for (const sig of ['JpgResult validJpg(const String &path) {', 'bool drawJpgAt(const char *file, int x, int y) {']) {
  const f = fn(sig);
  if (/mediaOpen|mediaClose|mediaFile/.test(f)) throw Error(sig + ' não pode usar o arquivo do álbum (mediaFile)');
  if (!/ownOpen, ownClose/.test(f)) throw Error(sig + ' deve abrir o arquivo com ownOpen/ownClose');
}
const own = fn('static void *ownOpen(const char *fn, int32_t *size) {') + fn('static void ownClose(void *h) {');
if (!/new \(std::nothrow\) File\(/.test(own) || !/delete fl;[\s\S]*delete fl;/.test(own)) throw Error('ownOpen/ownClose: File próprio no heap, apagado ao fechar e na falha de abertura');
if (/mediaFile/.test(own)) throw Error('ownOpen/ownClose não podem tocar no mediaFile');
// o álbum continua com o mediaFile (GIF e JPEG na tela)
if (!/gif->open\(f\.c_str\(\), mediaOpen, mediaClose/.test(source)) throw Error('o GIF do álbum segue no mediaFile');
console.log('album: conferência de JPEG (envio, capa ao vivo) e camada de imagem com arquivo próprio, sem fechar o GIF do álbum');
