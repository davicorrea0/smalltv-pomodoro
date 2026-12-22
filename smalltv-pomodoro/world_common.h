// Funções e tabelas compartilhadas entre os mostradores de mapa-múndi (face_mundo.cpp e face_mundo_relogio.cpp).
#pragma once
#include "ui_kit.h"

// Quarto de onda do seno com 65 pontos (255 = 1), compartilhado em PROGMEM.
static const uint8_t WORLD_SIN_Q[65] PROGMEM = {
  0, 6, 13, 19, 25, 31, 37, 44, 50, 56, 62, 68, 74, 80, 86, 92, 98, 103, 109, 115, 120, 126, 131, 136,
  142, 147, 152, 157, 162, 167, 171, 176, 180, 185, 189, 193, 197, 201, 205, 208, 212, 215, 219, 222,
  225, 228, 231, 233, 236, 238, 240, 242, 244, 246, 247, 249, 250, 251, 252, 253, 254, 254, 255, 255, 255
};

// Seno/cosseno em inteiros: ângulo em 1/4096 de volta com interpolação linear (face_mundo.cpp).
inline int worldSin4096(int a) {
  a &= 4095;
  int i = a & 1023;
  if (a & 1024) i = 1024 - i;
  int k = i >> 4, f = i & 15, v = pgm_read_byte(&WORLD_SIN_Q[k]);
  if (f) v += (pgm_read_byte(&WORLD_SIN_Q[k + 1]) - v) * f >> 4;
  return a & 2048 ? -v : v;
}
inline int worldCos4096(int a) { return worldSin4096(a + 1024); }
inline int worldAngle4096(int deg10) { return deg10 * 256 / 225; }

// Seno/cosseno em inteiros: ângulo em 1/256 de volta sem interpolação (face_mundo_relogio.cpp).
inline int worldSin256(int a) {
  a &= 255;
  int i = a & 63, v = pgm_read_byte(&WORLD_SIN_Q[(a & 64) ? 64 - i : i]);
  return a & 128 ? -v : v;
}
inline int worldCos256(int a) { return worldSin256(a + 64); }

inline int worldUtcMin(const UiState &s) {
  return ((s.now.tm_hour * 60 + s.now.tm_min - s.utcOff / 60) % 1440 + 1440) % 1440;
}

// Código da cidade: 3 primeiras letras ASCII em maiúsculas, dobrando acentos Latin-1 em UTF-8.
static const char WORLD_FOLD[65] PROGMEM = "AAAAAAACEEEEIIIIDNOOOOO.OUUUUY..AAAAAAACEEEEIIIIDNOOOOO.OUUUUY.Y";
inline void worldCityCode(const char *c, char *out, bool padDash) {
  int n = 0;
  for (const uint8_t *p = (const uint8_t *)(c ? c : ""); *p && n < 3; p++) {
    char ch = 0;
    if (*p >= 'a' && *p <= 'z') ch = *p - 32;
    else if (*p >= 'A' && *p <= 'Z') ch = *p;
    else if (*p == 0xC3 && p[1] >= 0x80 && p[1] <= 0xBF) ch = pgm_read_byte(&WORLD_FOLD[*++p - 0x80]);
    if (ch >= 'A' && ch <= 'Z') out[n++] = ch;
  }
  if (padDash)
    while (n < 3) out[n++] = '-';
  out[n] = 0;
}

inline int worldFormatUtc(int32_t utcOffSec, char *out, size_t n, bool alwaysSign) {
  const int off = utcOffSec / 60, aoff = off < 0 ? -off : off;
  if (!alwaysSign && !off) return snprintf_P(out, n, PSTR("UTC"));
  if (aoff % 60) return snprintf_P(out, n, PSTR("UTC%c%d:%02d"), off < 0 ? '-' : '+', aoff / 60, aoff % 60);
  return snprintf_P(out, n, PSTR("UTC%c%d"), off < 0 ? '-' : '+', aoff / 60);
}

inline void worldBottomIp(const UiState &s) {
  if (changed(cStatR, s.ip ? s.ip : "")) {
    G->fillRect(0, 216, 240, 12, BG);
    textC(120, 220, 1, MUTED, cStatR.s);
  }
}
