// ui_kit.h — kit de desenho para os mostradores (uso interno de ui.cpp e face_*.cpp).
//
// Um mostrador é uma função  void themeX(const UiState &s, bool full)  chamada a cada ~100 ms.
// full = true na primeira chamada (tela já limpa com BG): desenhe tudo. Nas seguintes,
// redesenhe só o que mudou, usando os caches abaixo. Guia completo: docs/CRIAR_MOSTRADOR.md
#pragma once
#include "ui.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

// ---------- tela e constantes ----------
extern Adafruit_GFX *G;  // a tela (no simulador, um framebuffer)
static const float K_PI = 3.14159265f;

// paleta comum
static const uint16_t BG     = uiRgb(0, 0, 0);
static const uint16_t CARD   = uiRgb(22, 22, 26);
static const uint16_t CARD2  = uiRgb(44, 44, 50);
static const uint16_t TEXT   = uiRgb(242, 242, 242);
static const uint16_t MUTED  = uiRgb(125, 125, 135);
static const uint16_t DIM    = uiRgb(30, 30, 34);
static const uint16_t WORK   = uiRgb(255, 90, 71);
static const uint16_t SHORT  = uiRgb(62, 207, 122);
static const uint16_t LONG   = uiRgb(79, 141, 255);
static const uint16_t SUN    = uiRgb(255, 196, 40);
static const uint16_t CLOUD  = uiRgb(214, 220, 230);
static const uint16_t DCLOUD = uiRgb(120, 126, 138);
static const uint16_t RAIN   = uiRgb(90, 170, 255);

// ---------- idioma (uiSetLang) ----------
extern char WD[7][7];   // dia da semana abreviado no idioma atual (russo até 4 bytes UTF-8; o pacote, até 6)
extern char MO[12][7];  // mês abreviado (russo ocupa até 6 bytes UTF-8)

// ---------- texto (fonte 6x8 embutida, escala inteira; ASCII, CP437 e cirílico) ----------
int textW(const char *s, uint8_t sz);
bool textSinalAcima(const char *s);  // maiúscula com sinal: o sinal ocupa 3 linhas (x tamanho) acima do texto
void text(int x, int y, uint8_t sz, uint16_t c, const char *s);
void textC(int cx, int y, uint8_t sz, uint16_t c, const char *s);  // centralizado em cx
void textR(int rx, int y, uint8_t sz, uint16_t c, const char *s);  // alinhado à direita em rx
inline void uiDrawPixelGlyph(Adafruit_GFX *g, int x, int y, uint16_t ch, uint16_t fg, uint8_t sz) {
  if (ch >= 0x100) uiDrawCyr(x, y, ch - 0x100, fg, sz);
  else g->drawChar(x, y, ch, fg, fg, sz);
}
void degree(int x, int y, uint8_t sz, uint16_t c);                 // símbolo de grau desenhado
void tempText(int cx, int y, uint8_t sz, uint16_t c, float v);     // "23°" centralizado
void tempDesc(int cy, uint8_t sz, uint16_t ct, uint16_t cd, float t, const char *desc);  // "23° Chuva"

// ---------- redesenho sem piscar ----------
// draw(ctx) na área (x, y, w, h): fora da tela (uiOffscreen) ou, com direct (tela inteira de uma vez)
// ou sem memória para a faixa, direto na tela.
void uiPaint(bool direct, int x, int y, int w, int h, void (*draw)(void *), void *ctx);

// ---------- formas ----------
void thickLine(float x0, float y0, float x1, float y1, float w, uint16_t c);  // pontas redondas
uint16_t mix(uint16_t a, uint16_t b, float f);                                  // f=0 -> a, f=1 -> b
void blit(int16_t x, int16_t y, uint16_t *px, int16_t w, int16_t h);            // bloco RGB565 (rápido)

// ---------- dígitos ----------
// Pixel art 5x7 sólido: p = tamanho da célula (dígito = 5p x 7p); d < 0 apaga; DM_MINUS = "-".
static const int DM_MINUS = 10;
void dmDigit(int x, int y, int d, int p, uint16_t on, uint16_t off, bool drawOff);
// HH:MM em pixel art com redesenho incremental (usa lastDig/lastColon)
struct TimeLayout { int x[4]; int y; int p; int colonX; };
void drawTime4(const TimeLayout &L, int a, int b, int c, int d, bool colon, uint16_t on, uint16_t off);
// DSEG7 (relógio LCD): dígito de 0,618h x h; segmentos apagados em "off"; d = 10 desenha "-", d < 0 só os apagados
static const uint16_t LCD_BG    = uiRgb(166, 180, 140);
static const uint16_t LCD_ON    = uiRgb(18, 24, 16);
static const uint16_t LCD_GHOST = uiRgb(161, 175, 136);
static const uint16_t LCD_EDGE  = uiRgb(140, 154, 116);
void dsegDigit(int x, int y, int h, int d, uint16_t on, uint16_t off);
const char *lcdLabel(uint8_t kind);  // rótulo de cima dos mostradores LCD: 0 LCD retrô, 1 Previsão LCD, 2 Mundo, 3 Mundo relógio (face_previsao_lcd.cpp)
void lcdFrame(uint8_t kind);         // moldura comum dos 4 mostradores LCD (face_lcd.cpp)
void drawDsegTime4(const int x[4], int y, int h, const UiState &s, bool full, bool blankLeadZero = true);
void drawDsegSec(int x0, int x1, int y, int h, const UiState &s, bool full);
void drawDsegDate(int x, int y, int h, int step, int dashY, int dashW, int dashH, int dashAdv, const UiState &s);
// Fontes vetoriais suavizadas sobre bg (só dígitos, ':' e espaço), altura h (fonts.cpp)
// Contornos comprimidos em deltas int8_t (0x80 = escape para ponto absoluto empacotado em 3 bytes, offset +512).
struct VecFont {
  const uint8_t *pt;       // stream de contornos comprimido (PROGMEM)
  const uint16_t *cend;    // fim (exclusivo, em bytes) de cada contorno no stream
  const uint8_t *glyph;    // primeiro contorno de 0-9 e ':' (+ fim)
  const uint16_t *adv;     // avanço de 0-9 e ':'
  const char *chars = nullptr;  // fonte de texto: caracteres na ordem de glyph/adv (PROGMEM); nullptr = só dígitos
};
static inline void vfDecAbs(const uint8_t *p, int &off, int &x, int &y) {
  uint8_t b0 = pgm_read_byte(p + off), b1 = pgm_read_byte(p + off + 1), b2 = pgm_read_byte(p + off + 2);
  off += 3;
  x = (int)(b0 | ((b1 & 0x0Fu) << 8)) - 512;
  y = (int)((b1 >> 4) | ((uint16_t)b2 << 4)) - 512;
}
static inline void vfDecNext(const uint8_t *p, int &off, int &x, int &y) {
  uint8_t b0 = pgm_read_byte(p + off++);
  if (b0 == 0x80) { vfDecAbs(p, off, x, y); return; }
  uint8_t b1 = pgm_read_byte(p + off++);
  x += (int)(int8_t)b0;
  y += (int)(int8_t)b1;
}
extern const VecFont VF_BEBAS, VF_OUTFIT, VF_RIGHTEOUS;
// Outfit com letras, dígitos, espaço, ':', '-' e '%': célula de 720 = topo das maiúsculas até o fim
// das descendentes (h é a altura da linha inteira). Caracteres fora da lista avançam meio espaço.
extern const VecFont VF_OUTFIT_TXT;
void vecText(const VecFont &f, int x, int y, int h, const char *s, uint16_t fg, uint16_t bg);
void vecTextOver(const VecFont &f, int x, int y, int h, const char *s, uint16_t fg);
void uiBlendCoverage(int x, int y, const uint8_t *coverage, int w, uint16_t fg);
int vecWidth(const VecFont &f, const char *s, int h);
uint16_t mix16(uint16_t a, uint16_t b, int n);  // n/16 de b sobre a
// Fonte vetorial "Geo": dígito de 6s x 10s com traço de espessura w
void geoDigit(float x, float y, int d, float s, float w, uint16_t c);

// ---------- hora e data ----------
int displayHour(const UiState &s);                       // respeita o formato 12 h
void dateLabel(const UiState &s, char *out, size_t n);   // "TER 20 OUT"
void statusBar(const UiState &s, const char *right, uint16_t bg);  // data à esquerda, texto à direita

// ---------- clima ----------
void weatherIcon(int cx, int cy, float s, int code, bool day, uint16_t bg);  // s=1 -> ~40 px
int focusKey(const UiState &s);                       // muda quando a parte dos focos precisa redesenhar
void humText(const UiState &s, char *b, size_t n);   // "44%" ou "--" sem clima
bool wxAnimTick(uint32_t ms, uint16_t periodMs);  // true quando a animação do clima deu mais um passo
static const uint16_t WX_STILL = 0xFFFF;  // passo do wxPixIcon para o quadro fixo (animação desligada)
void wxPixIcon(int x, int y, uint8_t sc, int code, bool day, uint16_t step);  // ícone em pixel art 24 x 24 x sc
void wxEmptyTexts(const UiState &s, const char *&title, const char *&sub);   // mensagens de clima desligado/indisponível/buscando
struct Cache;
bool wxForecastChanged(Cache &c, const UiState &s);                          // chave de versão/estado/dia para previsão
inline uint16_t wxForecastStep(const UiState &s, int i) { return uiAnimPaused ? WX_STILL : (uint16_t)(s.ms / 150 + i * 7); }
void drawRainDrop(int cx, int cy, int r, int tipY, uint16_t c);
const char *weatherText(int code);                                          // "Chuva", "Nublado"...
const char *rainSoonText(uint8_t minutes);  // "chuva 15 min" / "chuva logo" (UiWeather::rainIn); "" se 0
void cloudShape(int cx, int cy, float s, uint16_t c);
void sunShape(int cx, int cy, float s);
void moonShape(int cx, int cy, float s, uint16_t bg);

// ---------- mascote (sprites de assets/, ver assets.h) ----------
enum Face : uint8_t { FACE_HAPPY, FACE_SLEEP, FACE_FOCUS, FACE_RELAX, FACE_CHEER, FACE_UMBRELLA, FACE_SCARF, FACE_SHADES };
void mascot(int x, int y, int sc, uint8_t face, int32_t bg = UI_TRANSPARENT);  // tomate 16x16 x sc
// Planta do tomate conforme a sequência: semente, broto, flor, tomate verde, maduro e dourado (7+ dias)
const UiSprite *plantSprite(uint16_t streak);
void streakBadge(int x, int y, uint16_t streak, uint16_t c);  // chama + número; nada se streak == 0

// ---------- redesenho incremental ----------
// Cada área guarda o que mostrou e só repinta quando muda. Tudo é zerado ao trocar de tela.
struct Cache { char s[40]; };
bool changed(Cache &c, const char *now);  // true (e guarda) se o texto mudou
extern Cache cStatL, cStatR, cA, cB, cC;
extern int8_t lastDig[4], lastColon;
extern uint16_t lastDigCol;
extern int lastSecW, lastMin, lastHour, lastToday, lastGoal, lastRing, lastDots, lastWxOn;
extern int8_t lastFace;
extern uint16_t lastWx;  // compare com s.wx.version para saber se o clima mudou

// ---------- mostradores registrados (faces_list.h) ----------
#define X(id, fn, name, desc) void fn(const UiState &s, bool full);
UI_FACES(X)
#undef X
