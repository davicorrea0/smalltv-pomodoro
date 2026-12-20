#include "../smalltv-pomodoro/utf8_pixel.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int casos = 0;

static void confere(const unsigned char *s, uint16_t esperado, size_t avanco) {
  const unsigned char *p = s;
  assert(utf8ToCp437(p) == esperado);
  assert((size_t)(p - s) == avanco);
  casos++;
}

static void percorre(const unsigned char *s) {
  const unsigned char *fim = s;
  while (*fim) fim++;
  const unsigned char *p = s;
  int passos = 0;
  while (*p) {
    const unsigned char *antes = p;
    (void)utf8ToCp437(p);
    assert(p > antes);
    assert(p <= fim);
    assert(++passos <= 13);
  }
  assert(p == fim);
  casos++;
}

static void buffer(const unsigned char *src, size_t n) {
  unsigned char *s = (unsigned char *)malloc(n + 1);
  assert(s);
  memcpy(s, src, n);
  s[n] = 0;
  percorre(s);
  free(s);
}

int main() {
  // Ä Ö Ü: a letra inteira com o trema acima da célula (UTF8_LAT + 22..24), não o 0x8E/0x99/0x9A achatado da CP437
  struct Mapa { uint8_t segundo; uint16_t cp; char letra; } mapa[] = {
    {0xA4, 0x84, 'a'}, {0xB6, 0x94, 'o'}, {0xBC, 0x81, 'u'}, {0x9F, 0xE1, 0},
    {0x84, (uint16_t)(UTF8_LAT + 22), 'A'}, {0x96, (uint16_t)(UTF8_LAT + 23), 'O'}, {0x9C, (uint16_t)(UTF8_LAT + 24), 'U'},
  };
  for (const Mapa &m : mapa) {
    const unsigned char pre[] = {0xC3, m.segundo, 0};
    confere(pre, m.cp, 2);
    if (m.letra) {
      const unsigned char dec[] = {(unsigned char)m.letra, 0xCC, 0x88, 0};
      confere(dec, m.cp, 3);
    }
  }
  const unsigned char outroTrema[] = {'e', 0xCC, 0x88, 0};
  confere(outroTrema, 'e', 3);
  const unsigned char controleTrema[] = {1, 0xCC, 0x88, 0};
  confere(controleTrema, 1, 1);
  const unsigned char *combina = controleTrema + 1;
  confere(combina, 0, 2);

  // pt/es/fr: o glifo CP437 quando a fonte tem o acento; senão o latino desenhado (UTF8_LAT + i, ordem de
  // utf8_pixel.h). Sem glifo: Ð Ø Ý Þ × ÷ ð ø ý þ viram a letra base (ñ/Ñ eram reduzidos a o/O no runText antigo).
  const uint16_t L = UTF8_LAT;
  struct Acento { uint8_t segundo; uint16_t cp; } acentos[] = {
    {0xA1, 0xA0}, {0xA9, 0x82}, {0xAD, 0xA1}, {0xB3, 0xA2}, {0xBA, 0xA3}, {0xA3, (uint16_t)(L + 18)}, {0xB5, (uint16_t)(L + 19)},
    {0xA7, (uint16_t)(L + 20)}, {0xB1, 0xA4},
    {0x81, (uint16_t)(L + 1)}, {0x89, (uint16_t)(L + 21)}, {0x8D, (uint16_t)(L + 8)}, {0x93, (uint16_t)(L + 12)}, {0x9A, (uint16_t)(L + 16)},
    {0x83, (uint16_t)(L + 3)}, {0x95, (uint16_t)(L + 14)}, {0x87, 0x80}, {0x91, (uint16_t)(L + 25)},
    {0xA0, 0x85}, {0xA2, 0x83}, {0xA8, 0x8A}, {0xAA, 0x88}, {0xAB, 0x89}, {0xAE, 0x8C}, {0xAF, 0x8B}, {0xB4, 0x93},
    {0xB9, 0x97}, {0xBB, 0x96}, {0x80, L}, {0x88, (uint16_t)(L + 4)}, {0x8A, (uint16_t)(L + 5)},
    {0x90, 'D'}, {0x98, 'O'}, {0x9D, 'Y'}, {0xB0, 'd'}, {0xB8, 'o'}, {0xBD, 'y'},
  };
  // todo segundo byte 0x80..0xBF dá um glifo que existe: ASCII, CP437 0x80..0xFF ou latino desenhado
  for (int d = 0x80; d <= 0xBF; d++) {
    const unsigned char s[] = {0xC3, (unsigned char)d, 0};
    const unsigned char *p = s;
    const uint16_t g = utf8ToCp437(p);
    assert(g >= 0x20 && (g < 0x100 || (g >= L && g < L + UTF8_LAT_N)));
  }
  for (const Acento &a : acentos) {
    const unsigned char s[] = {0xC3, a.segundo, 0};
    confere(s, a.cp, 2);
  }

  // ¡ ª « º » ¿ viram os glifos da CP437; os outros C2 xx (° incluído) continuam sumindo
  {
    struct { uint8_t segundo; uint16_t cp; } sinais[] = {{0xA1, 0xAD}, {0xAA, 0xA6}, {0xAB, 0xAE}, {0xBA, 0xA7}, {0xBB, 0xAF}, {0xBF, 0xA8}};
    for (const auto &x : sinais) {
      const unsigned char s[] = {0xC2, x.segundo, 0};
      confere(s, x.cp, 2);
    }
    const unsigned char grau[] = {0xC2, 0xB0, 0};
    confere(grau, 0, 2);
  }

  // latin1Base inteira (U+00C0..U+00FF) contra o FOLD de face_mundo.cpp (maiúsculas; '.' = sem letra)
  {
    const char FOLD[65] = "AAAAAAACEEEEIIIIDNOOOOO.OUUUUY..AAAAAAACEEEEIIIIDNOOOOO.OUUUUY.Y";
    for (int d = 0x80; d <= 0xBF; d++) {
      const unsigned char b = latin1Base((unsigned char)d);
      assert(b >= 0x20 && b < 0x7F);
      if (FOLD[d - 0x80] != '.') assert((b >= 'a' && b <= 'z' ? b - 32 : b) == (unsigned char)FOLD[d - 0x80]);
      if (d != 0x97 && d != 0x9F) assert((d >= 0xA0) == (b >= 'a' && b <= 'z') || b == '/');   // caixa acompanha a do original (× e ß são exceções)
    }
  }

  for (uint8_t d = 0x90; d <= 0xAF; d++) {
    const unsigned char s[] = {0xD0, d, 0};
    confere(s, (uint16_t)(0x100 + d - 0x90), 2);  // А..Я
  }
  confere((const unsigned char *)"\xD0\x81", 0x100 + 32, 2);  // Ё
  for (uint8_t d = 0xB0; d <= 0xBF; d++) {
    const unsigned char s[] = {0xD0, d, 0};
    confere(s, (uint16_t)(0x100 + 33 + d - 0xB0), 2);  // а..п
  }
  for (uint8_t d = 0x80; d <= 0x8F; d++) {
    const unsigned char s[] = {0xD1, d, 0};
    confere(s, (uint16_t)(0x100 + 49 + d - 0x80), 2);  // р..я
  }
  confere((const unsigned char *)"\xD1\x91", 0x100 + 65, 2);  // ё

  confere((const unsigned char *)"І", 0, 2);  // І (ucraniano): fora do russo, ignorado sem largura
  confere((const unsigned char *)"ї", 0, 2);  // ї
  const uint8_t valores[] = {0x41,0x80,0x81,0x8F,0x91,0xA4,0xAF,0xB0,0xBC,
                             0xC0,0xC3,0xCC,0xD0,0xD1,0xE2,0xF0,0xFF};
  for (int a = 1; a < 256; a++) {
    unsigned char s[] = {(unsigned char)a};
    buffer(s, 1);
  }
  for (int a = 1; a < 256; a++)
    for (int b = 0; b < 256; b++) {
      unsigned char s[] = {(unsigned char)a, (unsigned char)b};
      buffer(s, 2);
    }
  for (uint8_t a : valores) for (uint8_t b : valores) for (uint8_t c : valores) {
    unsigned char s[] = {a, b, c};
    buffer(s, 3);
  }

  uint32_t r = 0x5A17C9E3u;
  for (int k = 0; k < 20000; k++) {
    r = r * 1664525u + 1013904223u;
    size_t n = r % 13;
    unsigned char s[12];
    for (size_t i = 0; i < n; i++) {
      r = r * 1664525u + 1013904223u;
      s[i] = (unsigned char)(r >> 24);
    }
    buffer(s, n);
  }
  printf("utf8_pixel: ok (%d casos)\n", casos);
}
