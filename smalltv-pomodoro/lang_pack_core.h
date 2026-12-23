// lang_pack_core.h: formato LNG1 do pacote de idioma da tela (/lang.pack) e a conferência dele.
// Sem Arduino: o firmware (lang_pack.cpp, sobre um File do LittleFS), o simulador e o fuzz (sim/lang_pack_fuzz.cpp)
// usam o mesmo código. Tudo é lido aos pedaços por uma função de leitura; nada do pacote fica na RAM.
//
// Layout (little-endian). O gerador é scripts/idioma-pacote.cjs; mudou aqui, mude lá.
//   0  "LNG1"
//   4  u8  versão (1)
//   5  u8  ordem da data: 0 = "SEG 16 DEZ" (dia da semana, dia, mês); 1 = "12月16日 周三" (mês, dia + "@DSUF", dia da semana)
//   6  u16 reservado (0)
//   8  4 B código do idioma em ASCII minúsculo, completado com 0 ("zh")
//   12 u16 glifos (nG)        14 u16 textos (nT)
//   16 u32 início dos code points   20 u32 início dos bitmaps   24 u32 início dos hashes
//   28 u32 início dos deslocamentos 32 u32 início dos textos     36 u32 tamanho do arquivo
//   40 u32 CRC-32 (o do zlib) dos bytes de 44 até o fim
//   44 nG x u16 code point (crescente, >= U+0800: caracteres de 3 bytes em UTF-8)
//      nG x 18 B bitmap 12x12, linha a linha, bit mais alto primeiro
//      nT x u32 hash FNV-1a do texto em português do tr() (crescente; "@WD0".."@WD6", "@MO0".."@MO11", "@DSUF")
//      nT x u16 deslocamento do texto dentro da área de textos
//      textos UTF-8 terminados em 0 (até 47 bytes; o último byte do arquivo é 0)
// As seções vêm coladas e na ordem: qualquer outro layout é recusado, então não há deslocamento que aponte para fora.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

static const uint32_t LP_MAX = 16384;  // teto do arquivo (o envio também para aqui)
static const uint8_t LP_HDR = 44, LP_GLYPH = 18, LP_TXT_MAX = 47;

struct LpHdr {
  uint8_t ordem = 0;
  char code[5] = {0};
  uint16_t nG = 0, nT = 0;
  uint32_t oCP = 0, oBM = 0, oH = 0, oO = 0, oS = 0, size = 0, crc = 0;
};

// Leitura de n bytes em off; false se faltar arquivo. O núcleo nunca pede mais de 64 bytes de uma vez.
typedef bool (*LpRead)(void *ctx, uint32_t off, uint8_t *dst, uint16_t n);

static inline uint16_t lpU16(const uint8_t *b) { return b[0] | b[1] << 8; }
static inline uint32_t lpU32(const uint8_t *b) { return b[0] | b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24; }

static inline uint32_t lpCrcUpdate(uint32_t crc, const uint8_t *b, size_t n) {
  crc = ~crc;
  while (n--) {
    crc ^= *b++;
    for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
  }
  return ~crc;
}

// UTF-8 bem formado (sem sobrelongo, sem surrogate, até U+FFFF) num texto que acaba em 0. Devolve o comprimento ou -1.
static inline int lpUtf8Len(const uint8_t *s, int max) {
  int i = 0;
  while (i < max && s[i]) {
    const uint8_t c = s[i];
    if (c < 0x80) { i++; continue; }
    int n = c >= 0xE0 && c <= 0xEF ? 3 : c >= 0xC2 && c <= 0xDF ? 2 : 0;
    if (!n || i + n > max) return -1;
    for (int k = 1; k < n; k++)
      if ((s[i + k] & 0xC0) != 0x80) return -1;
    if (n == 3) {
      const uint16_t cp = (c & 0x0F) << 12 | (s[i + 1] & 0x3F) << 6 | (s[i + 2] & 0x3F);
      if (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF)) return -1;
    }
    i += n;
  }
  return i < max ? i : -1;
}

// Confere o pacote inteiro: cabeçalho, layout exato, ordem dos code points e dos hashes, textos (UTF-8, tamanho,
// terminados em 0 dentro da área) e CRC. size = tamanho do arquivo como o sistema de arquivos diz.
static inline bool lpCheck(LpRead rd, void *ctx, uint32_t size, LpHdr &h) {
  uint8_t b[64];
  if (size < LP_HDR + 1 || size > LP_MAX || !rd(ctx, 0, b, LP_HDR)) return false;
  if (memcmp(b, "LNG1", 4) || b[4] != 1 || b[5] > 1 || b[6] || b[7]) return false;
  for (int i = 0; i < 4; i++) {
    const uint8_t c = b[8 + i];
    if (c ? (c < 'a' || c > 'z') && c != '-' : false) return false;
    if (!c)
      for (int k = i; k < 4; k++)
        if (b[8 + k]) return false;
    h.code[i] = c;
  }
  h.code[4] = 0;
  if (!h.code[0]) return false;
  h.ordem = b[5];
  h.nG = lpU16(b + 12);
  h.nT = lpU16(b + 14);
  h.oCP = lpU32(b + 16); h.oBM = lpU32(b + 20); h.oH = lpU32(b + 24); h.oO = lpU32(b + 28); h.oS = lpU32(b + 32);
  h.size = lpU32(b + 36);
  h.crc = lpU32(b + 40);
  if (h.size != size || !h.nT) return false;
  if (h.oCP != LP_HDR || h.oBM != h.oCP + 2u * h.nG || h.oH != h.oBM + (uint32_t)LP_GLYPH * h.nG ||
      h.oO != h.oH + 4u * h.nT || h.oS != h.oO + 2u * h.nT || h.oS >= size)
    return false;
  // CRC primeiro: o resto lê partes que só fazem sentido num arquivo inteiro
  uint32_t crc = 0;
  for (uint32_t off = LP_HDR; off < size;) {
    const uint16_t n = size - off < sizeof b ? size - off : sizeof b;
    if (!rd(ctx, off, b, n)) return false;
    crc = lpCrcUpdate(crc, b, n);
    off += n;
  }
  if (crc != h.crc) return false;
  uint32_t prev = 0;
  for (uint16_t i = 0; i < h.nG; i++) {
    if (!rd(ctx, h.oCP + 2u * i, b, 2)) return false;
    const uint16_t cp = lpU16(b);
    if (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF) || (i && cp <= prev)) return false;
    prev = cp;
  }
  const uint32_t area = size - h.oS;
  if (!rd(ctx, size - 1, b, 1) || b[0]) return false;  // o último texto termina no fim do arquivo
  for (uint16_t i = 0; i < h.nT; i++) {
    if (!rd(ctx, h.oH + 4u * i, b, 4)) return false;
    const uint32_t v = lpU32(b);
    if (i && v <= prev) return false;
    prev = v;
    if (!rd(ctx, h.oO + 2u * i, b, 2)) return false;
    const uint32_t o = lpU16(b);
    if (o >= area) return false;
    const uint16_t n = area - o < LP_TXT_MAX + 1 ? area - o : LP_TXT_MAX + 1;
    if (!rd(ctx, h.oS + o, b, n) || lpUtf8Len(b, n) < 0) return false;
  }
  return true;
}

// Texto de hash `hash` em dst (n >= 2); false se não houver (ou se não couber inteiro: aí o chamador usa o inglês).
static inline bool lpText(LpRead rd, void *ctx, const LpHdr &h, uint32_t hash, char *dst, size_t n) {
  int32_t a = 0, z = (int32_t)h.nT - 1;
  uint8_t b[4];
  while (a <= z) {
    const int32_t m = a + (z - a) / 2;
    if (!rd(ctx, h.oH + 4u * m, b, 4)) return false;
    const uint32_t v = lpU32(b);
    if (v < hash) a = m + 1;
    else if (v > hash) z = m - 1;
    else {
      if (!rd(ctx, h.oO + 2u * m, b, 2)) return false;
      const uint32_t off = h.oS + lpU16(b);
      const uint32_t cab = h.size - off;
      const uint16_t k = (uint16_t)(cab < n ? cab : n);
      if (!rd(ctx, off, (uint8_t *)dst, k)) return false;
      for (uint16_t i = 0; i < k; i++)
        if (!dst[i]) return true;
      return false;  // não coube
    }
  }
  return false;
}

// Bitmap 12x12 do code point em out[18]; false se o pacote não tem o glifo.
static inline bool lpGlyph(LpRead rd, void *ctx, const LpHdr &h, uint16_t cp, uint8_t *out) {
  int32_t a = 0, z = (int32_t)h.nG - 1;
  uint8_t b[2];
  while (a <= z) {
    const int32_t m = a + (z - a) / 2;
    if (!rd(ctx, h.oCP + 2u * m, b, 2)) return false;
    const uint16_t v = lpU16(b);
    if (v < cp) a = m + 1;
    else if (v > cp) z = m - 1;
    else return rd(ctx, h.oBM + (uint32_t)LP_GLYPH * m, out, LP_GLYPH);
  }
  return false;
}

static inline uint32_t lpFnv(const char *s) {
  uint32_t h = 2166136261u;
  for (; *s; s++) { h ^= (uint8_t)*s; h *= 16777619u; }
  return h;
}
// Mesmo hash em tempo de compilação ("@DSUF" não vai para a RAM) e com um número no fim ("@WD" + 3 = "@WD3").
static constexpr uint32_t lpFnvC(const char *s, uint32_t h = 2166136261u) {
  return *s ? lpFnvC(s + 1, (h ^ (uint8_t)*s) * 16777619u) : h;
}
static inline uint32_t lpFnvNum(uint32_t h, unsigned n) {
  if (n >= 10) h = lpFnvNum(h, n / 10);
  return (h ^ (uint8_t)('0' + n % 10)) * 16777619u;
}

// Assinatura dos especificadores de printf de um texto ("%u %s" -> "%u%s"), para comparar o do pacote com o do inglês.
// Devolve false se não couber em n. `rd` lê um byte (texto na RAM ou no PROGMEM).
template <typename Byte>
static inline bool lpFmtSig(const char *s, Byte byteAt, char *sig, size_t n) {
  size_t o = 0;
  for (size_t i = 0;; i++) {
    char c = byteAt(s + i);
    if (!c) break;
    if (c != '%') continue;
    if (o + 1 >= n) return false;
    sig[o++] = '%';
    for (i++;; i++) {
      c = byteAt(s + i);
      if (!c) { sig[o] = 0; return true; }  // % solto no fim: a assinatura fica diferente da do inglês
      if (o + 1 >= n) return false;
      sig[o++] = c;
      if ((c >= 'a' && c <= 'z' && c != 'l' && c != 'h' && c != 'z' && c != 'j' && c != 't') || (c >= 'A' && c <= 'Z' && c != 'L') || c == '%') break;
    }
  }
  sig[o] = 0;
  return true;
}
