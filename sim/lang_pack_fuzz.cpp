// Fuzz do leitor do pacote de idioma (smalltv-pomodoro/lang_pack_core.h), com -fsanitize=address,undefined.
// Uso: lang_pack_fuzz PACOTE.pack N
// Parte de um pacote bom e estraga bytes, corta o arquivo e mexe no cabeçalho; metade das vezes refaz o CRC, para o
// pacote estragado passar da primeira barreira e chegar às conferências de layout, ordem e textos. O que passar pela
// conferência é lido inteiro (todos os textos e glifos) como o firmware leria: o sanitizer acusa leitura fora do lugar.
#include "../smalltv-pomodoro/lang_pack_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <vector>

struct Mem {
  const uint8_t *p;
  uint32_t n;
};
static bool rdMem(void *ctx, uint32_t off, uint8_t *dst, uint16_t n) {
  const Mem &m = *(const Mem *)ctx;
  if (off > m.n || n > m.n - off) return false;
  memcpy(dst, m.p + off, n);
  return true;
}

static uint32_t rnd = 12345;
static uint32_t rand32() {
  rnd ^= rnd << 13; rnd ^= rnd >> 17; rnd ^= rnd << 5;
  return rnd;
}

static void refazCrc(std::vector<uint8_t> &b) {
  if (b.size() < LP_HDR) return;
  const uint32_t c = lpCrcUpdate(0, b.data() + LP_HDR, b.size() - LP_HDR);
  for (int i = 0; i < 4; i++) b[40 + i] = c >> (8 * i);
}

// Lê tudo o que um pacote aceito oferece; devolve quantos textos e glifos saíram.
static int lerTudo(const std::vector<uint8_t> &b, const LpHdr &h) {
  Mem m{b.data(), (uint32_t)b.size()};
  int n = 0;
  char txt[48];
  uint8_t g[LP_GLYPH];
  for (uint16_t i = 0; i < h.nT; i++) {
    const uint32_t hash = lpU32(b.data() + h.oH + 4u * i);
    for (size_t cap : {(size_t)2, (size_t)7, sizeof txt}) {  // 7: o tamanho de WD[i]; cortado = sem texto
      if (lpText(rdMem, &m, h, hash, txt, cap)) {
        if (strlen(txt) >= cap) return -1;
        n++;
      }
    }
  }
  for (uint16_t i = 0; i < h.nG; i++)
    if (lpGlyph(rdMem, &m, h, lpU16(b.data() + h.oCP + 2u * i), g)) n++;
  lpText(rdMem, &m, h, 0, txt, sizeof txt);
  lpGlyph(rdMem, &m, h, 0x4E00, g);
  return n;
}

static int testFmtSig() {
  int f = 0;
  char s[16];
  auto ram = [](const char *q) { return *q; };
  f += !lpFmtSig("%u %s hoje", ram, s, sizeof s) || strcmp(s, "%u%s");
  f += !lpFmtSig("%lu min", ram, s, sizeof s) || strcmp(s, "%lu");
  f += !lpFmtSig("100%%", ram, s, sizeof s) || strcmp(s, "%%");
  f += !lpFmtSig("%02d:%02d", ram, s, sizeof s) || strcmp(s, "%02d%02d");
  f += !lpFmtSig("solto %", ram, s, sizeof s) || strcmp(s, "%");
  f += !lpFmtSig("sem nada", ram, s, sizeof s) || strcmp(s, "");
  f += lpFmtSig("%d%d%d%d%d%d%d%d%d", ram, s, sizeof s);  // não cabe: o chamador usa o inglês
  return f;
}

int main(int argc, char **argv) {
  if (argc < 3) { fprintf(stderr, "uso: lang_pack_fuzz PACOTE.pack N\n"); return 2; }
  FILE *f = fopen(argv[1], "rb");
  if (!f) { fprintf(stderr, "sem %s\n", argv[1]); return 2; }
  std::vector<uint8_t> bom;
  for (int c; (c = fgetc(f)) != EOF;) bom.push_back((uint8_t)c);
  fclose(f);
  const long N = atol(argv[2]);
  int fails = testFmtSig();

  LpHdr h;
  Mem m{bom.data(), (uint32_t)bom.size()};
  if (!lpCheck(rdMem, &m, bom.size(), h)) { printf("lang_pack: o pacote bom foi recusado\n"); return 1; }
  const int total = lerTudo(bom, h);
  if (total <= 0) fails++;
  {  // um byte a mais, um a menos, CRC errado: recusa
    std::vector<uint8_t> b = bom;
    b.push_back(0);
    Mem mm{b.data(), (uint32_t)b.size()};
    fails += lpCheck(rdMem, &mm, b.size(), h);
    b = bom; b.pop_back();
    mm = {b.data(), (uint32_t)b.size()};
    fails += lpCheck(rdMem, &mm, b.size(), h);
    b = bom; b[b.size() / 2] ^= 1;
    mm = {b.data(), (uint32_t)b.size()};
    fails += lpCheck(rdMem, &mm, b.size(), h);
  }

  long aceitos = 0;
  for (long it = 0; it < N; it++) {
    std::vector<uint8_t> b = bom;
    const int modo = rand32() % 6;
    const int k = 1 + rand32() % 8;
    for (int j = 0; j < k; j++) {
      if (b.empty()) break;
      const uint32_t r = rand32();
      if (modo == 0) b[r % b.size()] ^= 1 << (r >> 24 & 7);                      // bit trocado em qualquer lugar
      else if (modo == 1) b[r % (b.size() < LP_HDR ? b.size() : LP_HDR)] = r >> 8;  // cabeçalho
      else if (modo == 2) b.resize(r % (b.size() + 1));                         // arquivo cortado
      else if (modo == 3 && h.oS < b.size()) b[h.oS + r % (b.size() - h.oS)] = r >> 8;  // área de textos
      else if (modo == 4 && h.oO + 2u * h.nT <= b.size()) {                    // deslocamento apontando longe
        const uint32_t i = r % h.nT;
        b[h.oO + 2 * i] = r >> 8; b[h.oO + 2 * i + 1] = r >> 16;
      } else if (h.oH < b.size()) b[h.oCP + r % (h.oH - h.oCP)] = r >> 8;     // code points e bitmaps
    }
    if (rand32() & 1) refazCrc(b);
    LpHdr hh;
    Mem mm{b.data(), (uint32_t)b.size()};
    if (lpCheck(rdMem, &mm, b.size(), hh)) {
      aceitos++;
      if (lerTudo(b, hh) < 0) fails++;
    }
  }
  printf("lang_pack: %s (%d leituras no pacote bom; %ld de %ld estragados ainda válidos e lidos sem erro)\n",
         fails ? "FALHOU" : "ok", total, aceitos, N);
  return fails ? 1 : 0;
}
