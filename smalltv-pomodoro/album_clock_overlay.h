// Overlay de hora, dia e clima sobre as fotos e GIFs do álbum (album.cpp e album_gif_renderer.h).
// Suporta pílulas translúcidas nos 4 cantos (girando hora -> dia -> clima), barra preta discreta
// embaixo ou em cima (requadrando a imagem para 240x210 sem esconder detalhes da borda) e rotação por foto.
// Fontes, dias da semana e ícones 12x12 ficam todos em PROGMEM; a máscara da pílula ocupa 286 B.
#pragma once

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef ESP8266
#include <pgmspace.h>
#else
#ifndef PROGMEM
#define PROGMEM
#endif
#ifndef pgm_read_byte
#define pgm_read_byte(addr) (*(const uint8_t *)(addr))
#endif
#ifndef PSTR
#define PSTR(s) (s)
#endif
#ifndef snprintf_P
#define snprintf_P snprintf
#endif
#endif

static constexpr int ALBUM_CLK_W = 88;
static constexpr int ALBUM_CLK_H = 26;
static constexpr int ALBUM_CLK_STRIDE = (ALBUM_CLK_W + 7) / 8;  // 11 bytes/linha (286 B total)
static constexpr int ALBUM_CLK_MARGIN = 8;
static constexpr int ALBUM_BAR_H = 30;
static constexpr uint8_t ALBUM_ACLK_MAX = 7;

constexpr uint16_t albumOvBe(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((((r & 0xF8u) << 8) | ((g & 0xFCu) << 3) | (b >> 3)) << 8) |
                    ((((r & 0xF8u) << 8) | ((g & 0xFCu) << 3) | (b >> 3)) >> 8));
}

// Recuo horizontal (px) nos cantos arredondados da pílula (raio 6 px).
static const uint8_t ALBUM_CLK_INSET[6] PROGMEM = {4, 2, 1, 1, 0, 0};

// Glifos 5x7 em colunas (bit 0 = topo): 0..9, '-', ':', '/', '°', ' ', A..Z.
static const uint8_t ALBUM_FONT_DIG[10][5] PROGMEM = {
  {0x3E, 0x41, 0x41, 0x41, 0x3E},  // 0
  {0x00, 0x42, 0x7F, 0x40, 0x00},  // 1
  {0x42, 0x61, 0x51, 0x49, 0x46},  // 2
  {0x21, 0x41, 0x45, 0x4B, 0x31},  // 3
  {0x18, 0x14, 0x12, 0x7F, 0x10},  // 4
  {0x27, 0x45, 0x45, 0x45, 0x39},  // 5
  {0x3C, 0x4A, 0x49, 0x49, 0x30},  // 6
  {0x01, 0x71, 0x09, 0x05, 0x03},  // 7
  {0x36, 0x49, 0x49, 0x49, 0x36},  // 8
  {0x06, 0x49, 0x49, 0x29, 0x1E},  // 9
};

static const uint8_t ALBUM_FONT_ALPHA[26][5] PROGMEM = {
  {0x7E, 0x09, 0x09, 0x09, 0x7E},  // A
  {0x7F, 0x49, 0x49, 0x49, 0x36},  // B
  {0x3E, 0x41, 0x41, 0x41, 0x22},  // C
  {0x7F, 0x41, 0x41, 0x41, 0x3E},  // D
  {0x7F, 0x49, 0x49, 0x49, 0x41},  // E
  {0x7F, 0x09, 0x09, 0x09, 0x01},  // F
  {0x3E, 0x41, 0x49, 0x49, 0x3A},  // G
  {0x7F, 0x08, 0x08, 0x08, 0x7F},  // H
  {0x00, 0x41, 0x7F, 0x41, 0x00},  // I
  {0x20, 0x40, 0x41, 0x3F, 0x01},  // J
  {0x7F, 0x08, 0x14, 0x22, 0x41},  // K
  {0x7F, 0x40, 0x40, 0x40, 0x40},  // L
  {0x7F, 0x02, 0x0C, 0x02, 0x7F},  // M
  {0x7F, 0x04, 0x08, 0x10, 0x7F},  // N
  {0x3E, 0x41, 0x41, 0x41, 0x3E},  // O
  {0x7F, 0x09, 0x09, 0x09, 0x06},  // P
  {0x3E, 0x41, 0x51, 0x21, 0x5E},  // Q
  {0x7F, 0x09, 0x19, 0x29, 0x46},  // R
  {0x26, 0x49, 0x49, 0x49, 0x32},  // S
  {0x01, 0x01, 0x7F, 0x01, 0x01},  // T
  {0x3F, 0x40, 0x40, 0x40, 0x3F},  // U
  {0x1F, 0x20, 0x40, 0x20, 0x1F},  // V
  {0x3F, 0x40, 0x38, 0x40, 0x3F},  // W
  {0x63, 0x14, 0x08, 0x14, 0x63},  // X
  {0x03, 0x04, 0x78, 0x04, 0x03},  // Y
  {0x61, 0x51, 0x49, 0x45, 0x43},  // Z
};

static const uint8_t ALBUM_FONT_DASH[4] PROGMEM = {0x08, 0x08, 0x08, 0x08};
static const uint8_t ALBUM_FONT_COLON[2] PROGMEM = {0x36, 0x36};
static const uint8_t ALBUM_FONT_SLASH[3] PROGMEM = {0x60, 0x1C, 0x03};
static const uint8_t ALBUM_FONT_DEG[4] PROGMEM = {0x06, 0x09, 0x09, 0x06};
static const uint8_t ALBUM_FONT_SPACE[2] PROGMEM = {0x00, 0x00};

static inline uint8_t albumGlyph(char ch, const uint8_t *&cols) {
  if (ch >= '0' && ch <= '9') { cols = ALBUM_FONT_DIG[ch - '0']; return 5; }
  if (ch >= 'A' && ch <= 'Z') { cols = ALBUM_FONT_ALPHA[ch - 'A']; return 5; }
  if (ch >= 'a' && ch <= 'z') { cols = ALBUM_FONT_ALPHA[ch - 'a']; return 5; }
  if (ch == ':') { cols = ALBUM_FONT_COLON; return 2; }
  if (ch == '/') { cols = ALBUM_FONT_SLASH; return 3; }
  if (ch == '-') { cols = ALBUM_FONT_DASH; return 4; }
  if (ch == '*') { cols = ALBUM_FONT_DEG; return 4; }  // '*' representa o símbolo '°' em strings ASCII
  cols = ALBUM_FONT_SPACE;
  return 2;
}

static inline int albumTextWidth(const char *s, int scale, int gap) {
  int w = 0;
  for (int i = 0; s[i]; i++) {
    const uint8_t *cols = nullptr;
    w += (i ? gap : 0) + (int)albumGlyph(s[i], cols) * scale;
  }
  return w;
}

// Dias da semana abreviados por idioma (0=pt, 1=en, 2=es, 3=de, 4=ru -> vazio: usa DD/MM, 5=fr).
static const char ALBUM_WD[6][7][4] PROGMEM = {
  {"DOM", "SEG", "TER", "QUA", "QUI", "SEX", "SAB"},
  {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"},
  {"DOM", "LUN", "MAR", "MIE", "JUE", "VIE", "SAB"},
  {"SO", "MO", "DI", "MI", "DO", "FR", "SA"},
  {"", "", "", "", "", "", ""},
  {"DIM", "LUN", "MAR", "MER", "JEU", "VEN", "SAM"},
};

// 7 ícones de clima 12x12 em 2 bits/pixel (3 bytes/linha, MSB primeiro):
// 0=fundo, 1=primária, 2=secundária, 3=destaque.
enum AlbumWxIconKind : uint8_t {
  ALBUM_WX_SUN = 0,
  ALBUM_WX_MOON = 1,
  ALBUM_WX_PARTLY = 2,
  ALBUM_WX_CLOUD = 3,
  ALBUM_WX_RAIN = 4,
  ALBUM_WX_STORM = 5,
  ALBUM_WX_SNOW = 6,
};

static const uint8_t ALBUM_WX_ICONS[7][36] PROGMEM = {
  // 0: SOL
  {0x00,0x14,0x00, 0x10,0x00,0x04, 0x00,0x7D,0x00, 0x01,0xFF,0x40,
   0x07,0xD7,0xD0, 0x47,0x55,0xD1, 0x47,0x55,0xD1, 0x07,0xD7,0xD0,
   0x01,0xFF,0x40, 0x00,0x7D,0x00, 0x10,0x00,0x04, 0x00,0x14,0x00},
  // 1: LUA + ESTRELA
  {0x00,0x00,0x00, 0x01,0x50,0x00, 0x05,0x7C,0x20, 0x05,0x40,0xA8,
   0x15,0x00,0x20, 0x15,0x00,0x00, 0x15,0x00,0x00, 0x15,0x00,0x00,
   0x05,0x40,0x00, 0x05,0x55,0x30, 0x01,0x55,0x00, 0x00,0x00,0x00},
  // 2: PARCIALMENTE NUBLADO
  {0x04,0x00,0x00, 0x10,0x40,0x00, 0x05,0xE0,0x00, 0x43,0xF4,0x00,
   0x03,0x5A,0xA0, 0x10,0xAA,0xA8, 0x02,0xAA,0xAA, 0x2A,0xAA,0xAA,
   0x2A,0xAA,0xAA, 0x0A,0xAA,0xAA, 0x00,0x00,0x00, 0x00,0x00,0x00},
  // 3: NUBLADO / NEBLINA
  {0x00,0x00,0x00, 0x00,0x00,0x00, 0x01,0x54,0x00, 0x05,0x55,0x00,
   0x15,0x56,0x80, 0x55,0x5A,0xA0, 0x55,0x5A,0xA5, 0x55,0x55,0x95,
   0x15,0x55,0x54, 0x00,0x00,0x00, 0x00,0x00,0x00, 0x00,0x00,0x00},
  // 4: CHUVA
  {0x01,0x54,0x00, 0x05,0x55,0x00, 0x15,0x55,0x50, 0x55,0x55,0x54,
   0x55,0x55,0x55, 0x55,0x55,0x55, 0x15,0x55,0x54, 0x00,0x00,0x00,
   0x08,0x88,0x00, 0x28,0xA2,0x80, 0x22,0x22,0x00, 0x00,0x00,0x00},
  // 5: TEMPESTADE
  {0x01,0x54,0x00, 0x05,0x55,0x00, 0x15,0x55,0x50, 0x55,0x55,0x54,
   0x55,0x55,0x55, 0x15,0x5F,0x54, 0x01,0xF0,0x00, 0x07,0xF2,0x00,
   0x20,0xF8,0x00, 0x23,0xC0,0x00, 0x03,0xC0,0x00, 0x03,0x00,0x00},
  // 6: NEVE
  {0x01,0x54,0x00, 0x05,0x55,0x00, 0x15,0x55,0x50, 0x55,0x55,0x54,
   0x55,0x55,0x55, 0x55,0x55,0x55, 0x15,0x55,0x54, 0x00,0x00,0x00,
   0x08,0x32,0x00, 0x2E,0xCE,0x80, 0x08,0x32,0x00, 0x00,0x00,0x00},
};

static inline uint8_t albumWxKind(uint8_t code, bool day) {
  if (code == 0) return day ? ALBUM_WX_SUN : ALBUM_WX_MOON;
  if (code <= 2) return ALBUM_WX_PARTLY;
  if (code >= 95) return ALBUM_WX_STORM;
  if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82)) return ALBUM_WX_RAIN;
  if ((code >= 71 && code <= 77) || code == 85 || code == 86) return ALBUM_WX_SNOW;
  return ALBUM_WX_CLOUD;
}

static inline uint16_t albumWxColorBE(uint8_t kind, uint8_t px) {
  if (px == 0) return 0x0000u;
  switch (kind) {
    case ALBUM_WX_SUN: return px == 3 ? albumOvBe(255, 230, 118) : albumOvBe(255, 196, 40);
    case ALBUM_WX_MOON: return px == 2 ? albumOvBe(255, 212, 68) : px == 3 ? 0xFFFFu : albumOvBe(212, 222, 244);
    case ALBUM_WX_PARTLY: return px == 2 ? albumOvBe(224, 232, 245) : px == 3 ? albumOvBe(255, 230, 118) : albumOvBe(255, 196, 40);
    case ALBUM_WX_CLOUD: return px == 2 ? 0xFFFFu : albumOvBe(204, 212, 226);
    case ALBUM_WX_RAIN: return px == 2 ? albumOvBe(90, 174, 255) : albumOvBe(148, 158, 176);
    case ALBUM_WX_STORM: return px == 3 ? albumOvBe(255, 210, 63) : px == 2 ? albumOvBe(90, 174, 255) : albumOvBe(142, 152, 172);
    default: return px == 3 ? 0xFFFFu : px == 2 ? albumOvBe(154, 228, 255) : albumOvBe(176, 186, 204);
  }
}

enum AlbumOverlayKind : uint8_t {
  ALBUM_OV_NONE = 0,
  ALBUM_OV_PILL = 1,
  ALBUM_OV_BAR_BOT = 2,
  ALBUM_OV_BAR_TOP = 3,
};

struct AlbumOverlayData {
  uint8_t mode = 0;      // já resolvido (0..6)
  uint8_t infoMode = 0;  // 0 = hora, dia e clima; 1 = só a hora
  uint8_t slot = 0;      // 0 = hora, 1 = dia, 2 = clima (pílula quando infoMode==0)
  uint8_t lang = 0;
  bool timeOk = false;
  bool hour12 = false;
  int8_t hour = 0, min = 0;
  int8_t wday = 0, mday = 1, mon = 1;  // mon em 1..12
  bool wxOk = false;
  int16_t temp = 0;
  uint8_t wxCode = 0;
  bool wxDay = true;
};

struct AlbumClockOverlay {
  bool active = false;  // true apenas quando uma pílula translúcida (1..4) está ativa
  AlbumOverlayKind kind = ALBUM_OV_NONE;
  int16_t x = 0, y = 0;
  int16_t viewY0 = 0, viewY1 = 240;
  int16_t barY0 = 0;
  AlbumOverlayData last = {};
  bool hasLast = false;
  uint8_t mask[ALBUM_CLK_H * ALBUM_CLK_STRIDE] = {};
  bool touched = false;
  bool isBar() const { return kind == ALBUM_OV_BAR_BOT || kind == ALBUM_OV_BAR_TOP; }
};

static inline uint8_t albumOverlayResolveMode(uint8_t cfgMode, uint8_t itemSeq) {
  if (cfgMode <= 6) return cfgMode;
  static const uint8_t CYCLE[4] PROGMEM = {5, 3, 6, 2};  // barra embaixo -> canto sup. dir. -> barra em cima -> canto inf. esq.
  return pgm_read_byte(&CYCLE[itemSeq & 3]);
}

static inline void albumOverlayViewport(uint8_t resolvedMode, int &viewY0, int &viewY1) {
  if (resolvedMode == 5) { viewY0 = 0; viewY1 = 240 - ALBUM_BAR_H; }
  else if (resolvedMode == 6) { viewY0 = ALBUM_BAR_H; viewY1 = 240; }
  else { viewY0 = 0; viewY1 = 240; }
}

// Posição na tela 240x240: 1 inferior direito, 2 inferior esquerdo, 3 superior direito, 4 superior esquerdo.
static inline void albumClockPos(uint8_t pos, int16_t &x, int16_t &y) {
  x = (pos == 2 || pos == 4) ? ALBUM_CLK_MARGIN : (240 - ALBUM_CLK_MARGIN - ALBUM_CLK_W);
  y = (pos == 3 || pos == 4) ? ALBUM_CLK_MARGIN : (240 - ALBUM_CLK_MARGIN - ALBUM_CLK_H);
}

static inline bool albumClockInPill(int lx, int ly) {
  if (ly < 0 || ly >= ALBUM_CLK_H) return false;
  int ry = ly < 6 ? ly : ly >= ALBUM_CLK_H - 6 ? ALBUM_CLK_H - 1 - ly : 6;
  int ins = ry < 6 ? pgm_read_byte(&ALBUM_CLK_INSET[ry]) : 0;
  return lx >= ins && lx < ALBUM_CLK_W - ins;
}

static inline void albumMaskSetPx(AlbumClockOverlay &c, int px, int py) {
  if (px < 0 || px >= ALBUM_CLK_W || py < 0 || py >= ALBUM_CLK_H) return;
  c.mask[py * ALBUM_CLK_STRIDE + (px >> 3)] |= (uint8_t)(1u << (px & 7));
}

static inline void albumMaskText(AlbumClockOverlay &c, int x, int y, int scale, int gap, const char *s) {
  int cx = x;
  for (int i = 0; s[i]; i++) {
    const uint8_t *cols = nullptr;
    uint8_t nc = albumGlyph(s[i], cols);
    for (int col = 0; col < nc; col++) {
      uint8_t bits = pgm_read_byte(&cols[col]);
      for (int row = 0; row < 7; row++) {
        if (!(bits & (1u << row))) continue;
        for (int dy = 0; dy < scale; dy++)
          for (int dx = 0; dx < scale; dx++)
            albumMaskSetPx(c, cx + col * scale + dx, y + row * scale + dy);
      }
    }
    cx += nc * scale + gap;
  }
}

static inline void albumFormatTime(char *out, size_t n, const AlbumOverlayData &d) {
  if (!d.timeOk) { snprintf_P(out, n, PSTR("--:--")); return; }
  int h = d.hour;
  if (d.hour12) {
    h = h % 12;
    if (h == 0) h = 12;
    snprintf_P(out, n, PSTR("%d:%02d"), h, (int)d.min);
  } else {
    snprintf_P(out, n, PSTR("%02d:%02d"), h, (int)d.min);
  }
}

static inline void albumCopyWd(char out[4], uint8_t lang, int wday) {
  out[0] = 0;
  if (lang > 5 || wday < 0 || wday > 6) return;
  for (int i = 0; i < 4; i++) out[i] = (char)pgm_read_byte(&ALBUM_WD[lang][wday][i]);
  out[3] = 0;
}

static inline AlbumOverlayData albumNormData(const AlbumOverlayData &in) {
  AlbumOverlayData n = {};
  n.mode = in.mode <= 6 ? in.mode : 0;
  n.infoMode = in.infoMode ? 1 : 0;
  n.lang = in.lang <= 5 ? in.lang : 0;
  if (n.mode == 0) return n;
  if (n.mode <= 4) {
    uint8_t maxSlot = (n.infoMode == 0 && in.wxOk) ? 3 : (n.infoMode == 0 ? 2 : 1);
    n.slot = in.slot < maxSlot ? in.slot : 0;
    if (n.slot == 0) {
      n.timeOk = in.timeOk;
      n.hour12 = in.hour12;
      if (n.timeOk) { n.hour = in.hour; n.min = in.min; }
    } else if (n.slot == 1) {
      n.timeOk = in.timeOk;
      if (n.timeOk) { n.wday = in.wday; n.mday = in.mday; n.mon = in.mon; }
    } else {
      n.wxOk = in.wxOk;
      if (n.wxOk) { n.temp = in.temp; n.wxCode = in.wxCode; n.wxDay = in.wxDay; }
    }
  } else {
    n.timeOk = in.timeOk;
    n.hour12 = in.hour12;
    if (n.timeOk) { n.hour = in.hour; n.min = in.min; }
    if (n.infoMode == 0) {
      if (n.timeOk) { n.wday = in.wday; n.mday = in.mday; n.mon = in.mon; }
      n.wxOk = in.wxOk;
      if (n.wxOk) { n.temp = in.temp; n.wxCode = in.wxCode; n.wxDay = in.wxDay; }
    }
  }
  return n;
}

static inline bool albumOverlayPrepare(AlbumClockOverlay &c, const AlbumOverlayData &raw) {
  AlbumOverlayData d = albumNormData(raw);
  if (c.hasLast && !memcmp(&c.last, &d, sizeof d)) return false;
  c.last = d;
  c.hasLast = true;
  int vy0 = 0, vy1 = 240;
  albumOverlayViewport(d.mode, vy0, vy1);
  c.viewY0 = (int16_t)vy0;
  c.viewY1 = (int16_t)vy1;
  if (d.mode == 0) {
    c.kind = ALBUM_OV_NONE;
    c.active = false;
    c.barY0 = 0;
    return true;
  }
  if (d.mode == 5 || d.mode == 6) {
    c.kind = d.mode == 5 ? ALBUM_OV_BAR_BOT : ALBUM_OV_BAR_TOP;
    c.active = false;
    c.barY0 = d.mode == 5 ? (int16_t)(240 - ALBUM_BAR_H) : 0;
    return true;
  }
  c.kind = ALBUM_OV_PILL;
  c.active = true;
  c.barY0 = 0;
  albumClockPos(d.mode, c.x, c.y);
  memset(c.mask, 0, sizeof c.mask);
  char buf[16];
  if (d.slot == 0) {
    albumFormatTime(buf, sizeof buf, d);
    int w = albumTextWidth(buf, 2, 2);
    albumMaskText(c, (ALBUM_CLK_W - w) / 2, 6, 2, 2, buf);
  } else if (d.slot == 1) {
    char wd[4];
    albumCopyWd(wd, d.lang, d.wday);
    if (!d.timeOk) snprintf_P(buf, sizeof buf, PSTR("--/--"));
    else if (wd[0]) snprintf_P(buf, sizeof buf, PSTR("%s %02d"), wd, (int)d.mday);
    else snprintf_P(buf, sizeof buf, PSTR("%02d/%02d"), (int)d.mday, (int)d.mon);
    int w = albumTextWidth(buf, 2, 2);
    albumMaskText(c, (ALBUM_CLK_W - w) / 2, 6, 2, 2, buf);
  } else {
    snprintf_P(buf, sizeof buf, PSTR("%d*"), (int)d.temp);
    int tw = albumTextWidth(buf, 2, 2);
    int tot = 12 + 4 + tw;
    int ix = (ALBUM_CLK_W - tot) / 2;
    uint8_t wk = albumWxKind(d.wxCode, d.wxDay);
    const uint8_t *ic = ALBUM_WX_ICONS[wk];
    for (int py = 0; py < 12; py++) {
      for (int px = 0; px < 12; px++) {
        uint8_t b = pgm_read_byte(&ic[py * 3 + (px >> 2)]);
        uint8_t v = (b >> (6 - ((px & 3) << 1))) & 3u;
        if (v) albumMaskSetPx(c, ix + px, 7 + py);
      }
    }
    albumMaskText(c, ix + 12 + 4, 6, 2, 2, buf);
  }
  return true;
}

// Escurece o pixel RGB565 Big-Endian para ~37,5% (1/4 + 1/8 por canal): mantém >5,9:1 de contraste com texto branco.
static inline uint16_t albumClockDarkenBE(uint16_t be) {
  uint16_t le = (uint16_t)((be << 8) | (be >> 8));
  uint16_t d = (uint16_t)(((le >> 2) & 0x39E7u) + ((le >> 3) & 0x18E3u));
  return (uint16_t)((d << 8) | (d >> 8));
}

// Mistura a pílula numa faixa horizontal já em RGB565 Big-Endian a partir de (screenX, screenY).
static inline void albumClockBlendRowBE(uint16_t *buf, int screenX, int screenY, int w, AlbumClockOverlay &c) {
  if (!c.active || w <= 0) return;
  int ly = screenY - c.y;
  if (ly < 0 || ly >= ALBUM_CLK_H) return;
  int ry = ly < 6 ? ly : ly >= ALBUM_CLK_H - 6 ? ALBUM_CLK_H - 1 - ly : 6;
  int ins = ry < 6 ? pgm_read_byte(&ALBUM_CLK_INSET[ry]) : 0;
  int x0 = screenX > c.x + ins ? screenX : c.x + ins;
  int x1 = screenX + w < c.x + ALBUM_CLK_W - ins ? screenX + w : c.x + ALBUM_CLK_W - ins;
  if (x0 >= x1) return;
  const uint8_t *mrow = c.mask + ly * ALBUM_CLK_STRIDE;
  for (int sx = x0; sx < x1; sx++) {
    int lx = sx - c.x;
    uint16_t &dst = buf[sx - screenX];
    dst = (mrow[lx >> 3] & (1u << (lx & 7))) ? 0xFFFFu : albumClockDarkenBE(dst);
  }
  c.touched = true;
}

// Pinta a pílula sobre cor sólida bgBE, pulando uma área já desenhada [skipX0, skipX1) x [skipY0, skipY1).
template <class Display>
static inline void albumClockPaintBox(Display &out, uint16_t *rowBuf, const AlbumClockOverlay &c, uint16_t bgBE,
                                      int skipX0 = 0, int skipY0 = 0, int skipX1 = 0, int skipY1 = 0) {
  if (!c.active) return;
  bool hasSkip = skipX1 > skipX0 && skipY1 > skipY0;
  uint16_t pillBE = albumClockDarkenBE(bgBE);
  out.startWrite();
  for (int ly = 0; ly < ALBUM_CLK_H; ly++) {
    int ry = ly < 6 ? ly : ly >= ALBUM_CLK_H - 6 ? ALBUM_CLK_H - 1 - ly : 6;
    int ins = ry < 6 ? pgm_read_byte(&ALBUM_CLK_INSET[ry]) : 0;
    int px0 = c.x + ins, px1 = c.x + ALBUM_CLK_W - ins, sy = c.y + ly;
    const uint8_t *mrow = c.mask + ly * ALBUM_CLK_STRIDE;
    auto emitSeg = [&](int sx0, int sx1) {
      if (sx0 >= sx1) return;
      int n = sx1 - sx0;
      for (int sx = sx0; sx < sx1; sx++) {
        int lx = sx - c.x;
        rowBuf[sx - sx0] = (mrow[lx >> 3] & (1u << (lx & 7))) ? 0xFFFFu : pillBE;
      }
      out.setAddrWindow(sx0, sy, n, 1);
      out.writePixelsBE(rowBuf, n);
    };
    if (!hasSkip || sy < skipY0 || sy >= skipY1 || px1 <= skipX0 || px0 >= skipX1) {
      emitSeg(px0, px1);
    } else {
      if (px0 < skipX0) emitSeg(px0, skipX0 < px1 ? skipX0 : px1);
      if (skipX1 < px1) emitSeg(skipX1 > px0 ? skipX1 : px0, px1);
    }
  }
  out.endWrite();
}

static inline void albumRowDrawText(uint16_t *rowBuf, int ly, int x, int y, int scale, int gap, const char *s, uint16_t fgBE) {
  int rel = ly - y;
  int maxH = 7 * scale;
  if (rel < 0 || rel >= maxH) return;
  int grow = rel / scale;
  int cx = x;
  for (int i = 0; s[i]; i++) {
    const uint8_t *cols = nullptr;
    uint8_t nc = albumGlyph(s[i], cols);
    for (int col = 0; col < nc; col++) {
      if (pgm_read_byte(&cols[col]) & (1u << grow)) {
        for (int dx = 0; dx < scale; dx++) {
          int px = cx + col * scale + dx;
          if (px >= 0 && px < 240) rowBuf[px] = fgBE;
        }
      }
    }
    cx += nc * scale + gap;
  }
}

// Pinta a barra preta discreta de 240x30 px com hora, dia e clima (ou só a hora).
template <class Display>
static inline void albumBarPaint(Display &out, uint16_t *rowBuf, const AlbumClockOverlay &c) {
  if (!c.isBar()) return;
  const AlbumOverlayData &d = c.last;
  char tbuf[8], wdbuf[4], dtbuf[16];
  albumFormatTime(tbuf, sizeof tbuf, d);
  albumCopyWd(wdbuf, d.lang, d.wday);
  if (d.timeOk) snprintf_P(dtbuf, sizeof dtbuf, PSTR("%02d/%02d"), (int)d.mday, (int)d.mon);
  else snprintf_P(dtbuf, sizeof dtbuf, PSTR("--/--"));

  char tempbuf[8];
  int tempW = 0, wxX = 0;
  uint8_t wk = 0;
  if (d.infoMode == 0 && d.wxOk) {
    snprintf_P(tempbuf, sizeof tempbuf, PSTR("%d*"), (int)d.temp);
    tempW = albumTextWidth(tempbuf, 2, 2);
    wxX = 230 - (12 + 4 + tempW);
    wk = albumWxKind(d.wxCode, d.wxDay);
  }
  char fullDt[16];
  if (wdbuf[0]) snprintf_P(fullDt, sizeof fullDt, PSTR("%s %s"), wdbuf, dtbuf);
  else snprintf_P(fullDt, sizeof fullDt, PSTR("%s"), dtbuf);

  const uint16_t borderBE = albumOvBe(31, 37, 54);
  const uint16_t divBE = albumOvBe(37, 44, 61);
  const uint16_t mutedBE = albumOvBe(142, 152, 173);
  const uint16_t dateBE = albumOvBe(220, 227, 240);
  const uint16_t whiteBE = 0xFFFFu;
  const int sepLine = (c.kind == ALBUM_OV_BAR_BOT) ? 0 : (ALBUM_BAR_H - 1);

  out.startWrite();
  out.setAddrWindow(0, c.barY0, 240, ALBUM_BAR_H);
  for (int ly = 0; ly < ALBUM_BAR_H; ly++) {
    if (ly == sepLine) {
      for (int x = 0; x < 240; x++) rowBuf[x] = borderBE;
      out.writePixelsBE(rowBuf, 240);
      continue;
    }
    for (int x = 0; x < 240; x++) rowBuf[x] = 0x0000u;

    if (d.infoMode == 1) {
      int tw = albumTextWidth(tbuf, 2, 2);
      albumRowDrawText(rowBuf, ly, (240 - tw) / 2, 8, 2, 2, tbuf, whiteBE);
    } else {
      int tw = albumTextWidth(tbuf, 2, 2);
      int tx = 10 + (62 - tw) / 2;
      if (tx < 8) tx = 8;
      albumRowDrawText(rowBuf, ly, tx, 8, 2, 2, tbuf, whiteBE);
      if (ly >= 7 && ly < 23) rowBuf[76] = divBE;

      if (d.wxOk) {
        if (wdbuf[0]) {
          int wdw = albumTextWidth(wdbuf, 1, 1);
          int dtw = albumTextWidth(dtbuf, 1, 1);
          albumRowDrawText(rowBuf, ly, 115 - wdw / 2, 6, 1, 1, wdbuf, mutedBE);
          albumRowDrawText(rowBuf, ly, 115 - dtw / 2, 16, 1, 1, dtbuf, dateBE);
        } else {
          int dtw = albumTextWidth(dtbuf, 2, 2);
          albumRowDrawText(rowBuf, ly, 115 - dtw / 2, 8, 2, 2, dtbuf, dateBE);
        }
        if (ly >= 7 && ly < 23) rowBuf[154] = divBE;

        int iy = ly - 9;
        if (iy >= 0 && iy < 12) {
          const uint8_t *ic = ALBUM_WX_ICONS[wk];
          for (int px = 0; px < 12; px++) {
            uint8_t b = pgm_read_byte(&ic[iy * 3 + (px >> 2)]);
            uint8_t v = (b >> (6 - ((px & 3) << 1))) & 3u;
            if (v && wxX + px >= 0 && wxX + px < 240) rowBuf[wxX + px] = albumWxColorBE(wk, v);
          }
        }
        albumRowDrawText(rowBuf, ly, wxX + 16, 8, 2, 2, tempbuf, whiteBE);
      } else {
        int fw = albumTextWidth(fullDt, 2, 2);
        albumRowDrawText(rowBuf, ly, 230 - fw, 8, 2, 2, fullDt, dateBE);
      }
    }
    out.writePixelsBE(rowBuf, 240);
  }
  out.endWrite();
}
