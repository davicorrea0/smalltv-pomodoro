// ui.cpp — sistema visual "Tomate" para a tela 240x240 do SmallTV.
//
// Princípios (pensados para um IPS de 1,54" visto a ~1 m):
//  - fundo preto puro (o IPS fica realmente escuro) e cartões cinza-escuro arredondados;
//  - números em pixel art sólido (mesma estética do mascote): traços grossos e contínuos,
//    legíveis de longe; sem flicker, porque cada célula é sempre repintada (cor ou fundo);
//  - só a fonte 6x8 embutida, em escala inteira (pixels nítidos, nada borrado);
//  - redesenho incremental: cada área guarda o que mostrou e só repinta se mudou.

#include "ui.h"
#include "lang_tr.h"
#include "assets.h"
#include "ui_kit.h"
#include "facepack.h"
#include "setup_qr.h"
#include "utf8_pixel.h"
#include "lang_pack.h"
#include "lang_pack_core.h"

Adafruit_GFX *G = nullptr;
#include <math.h>
#include <stdio.h>
#include <string.h>


// ---------- idioma ----------
static const char WD_L[6][7][5] PROGMEM = {{"DOM", "SEG", "TER", "QUA", "QUI", "SEX", "SÁB"},
                                           {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"},
                                           {"DOM", "LUN", "MAR", "MIÉ", "JUE", "VIE", "SÁB"},
                                           {"SO", "MO", "DI", "MI", "DO", "FR", "SA"},
                                           {"ВС", "ПН", "ВТ", "СР", "ЧТ", "ПТ", "СБ"},
                                           {"DIM", "LUN", "MAR", "MER", "JEU", "VEN", "SAM"}};
static const char MO_L[6][12][7] PROGMEM = {{"JAN", "FEV", "MAR", "ABR", "MAI", "JUN", "JUL", "AGO", "SET", "OUT", "NOV", "DEZ"},
                                            {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"},
                                            {"ENE", "FEB", "MAR", "ABR", "MAY", "JUN", "JUL", "AGO", "SEP", "OCT", "NOV", "DIC"},
                                            {"JAN", "FEB", "MRZ", "APR", "MAI", "JUN", "JUL", "AUG", "SEP", "OKT", "NOV", "DEZ"},
                                            {"ЯНВ", "ФЕВ", "МАР", "АПР", "МАЙ", "ИЮН", "ИЮЛ", "АВГ", "СЕН", "ОКТ", "НОЯ", "ДЕК"},
                                            {"JAN", "FÉV", "MAR", "AVR", "MAI", "JUN", "JUL", "AOÛ", "SEP", "OCT", "NOV", "DÉC"}};
static uint16_t rowBuf[240] __attribute__((aligned(4)));
uint16_t *uiRowBuf() { return rowBuf; }
uint8_t uiLang = 0;
char WD[7][7] = {"DOM", "SEG", "TER", "QUA", "QUI", "SEX", "SÁB"};  // português até o uiSetLang (7: "周三" do pacote)
char MO[12][7] = {"JAN", "FEV", "MAR", "ABR", "MAI", "JUN", "JUL", "AGO", "SET", "OUT", "NOV", "DEZ"};
void uiSetLang(uint8_t lang) {
  uiLang = lang <= LANG_PACK ? lang : 0;
  if (uiLang == LANG_PACK && !langPackOn()) uiLang = 1;  // sem pacote (ainda não montou, inválido, recuperação): inglês
  const uint8_t base = uiLang == LANG_PACK ? 1 : uiLang;
  for (int i = 0; i < 7; i++) strncpy_P(WD[i], WD_L[base][i], sizeof WD[0]);
  memcpy_P(MO, MO_L[base], sizeof MO);
  if (uiLang == LANG_PACK) {  // dias e meses do pacote; o que faltar (ou não couber) fica em inglês
    char v[8];
    for (int i = 0; i < 7; i++)
      if (langPackText(lpFnvNum(lpFnvC("@WD"), i), v, sizeof WD[0])) strcpy(WD[i], v);
    for (int i = 0; i < 12; i++)
      if (langPackText(lpFnvNum(lpFnvC("@MO"), i), v, sizeof MO[0])) strcpy(MO[i], v);
  }
  uiInvalidate();
}
static void trFmtPut(char *dst, size_t n, size_t &o, char ch) {
  if (o + 1 < n) dst[o++] = ch;
}
static void trFmtPutStr(char *dst, size_t n, size_t &o, const char *s) {
  if (!s) return;
  while (*s && o + 1 < n) dst[o++] = *s++;
}
static void trFmtPutNum(char *dst, size_t n, size_t &o, long v, bool isUnsigned, int width, bool zeroPad) {
  char tmp[16];
  size_t len = 0;
  bool neg = false;
  unsigned long u;
  if (!isUnsigned && v < 0) {
    neg = true;
    u = (unsigned long)(-(v + 1)) + 1u;
  } else {
    u = (unsigned long)v;
  }
  do {
    tmp[len++] = (char)('0' + (u % 10u));
    u /= 10u;
  } while (u && len < sizeof tmp);
  if (neg) trFmtPut(dst, n, o, '-');
  for (int pad = width - (int)len - (neg ? 1 : 0); pad > 0; pad--)
    trFmtPut(dst, n, o, zeroPad ? '0' : ' ');
  while (len) trFmtPut(dst, n, o, tmp[--len]);
}
static void trFmtExec(char *dst, size_t n, const char *tpl,
                      const unsigned long *nums, const bool *isU, int nNums,
                      const char *const *strs, int nStrs) {
  if (!n) return;
  size_t o = 0;
  int ni = 0, si = 0;
  for (const char *p = tpl ? tpl : ""; *p && o + 1 < n; p++) {
    if (*p != '%') { trFmtPut(dst, n, o, *p); continue; }
    p++;
    if (!*p) break;
    if (*p == '%') { trFmtPut(dst, n, o, '%'); continue; }
    bool zeroPad = false;
    int width = 0;
    if (*p == '0') { zeroPad = true; p++; }
    while (*p >= '0' && *p <= '9') { width = width * 10 + (*p - '0'); p++; }
    if ((*p == 'u' || *p == 'd') && ni < nNums) {
      trFmtPutNum(dst, n, o, (long)nums[ni], isU[ni], width, zeroPad);
      ni++;
    } else if (*p == 's' && si < nStrs) {
      trFmtPutStr(dst, n, o, strs[si++]);
    } else if (*p) {
      trFmtPut(dst, n, o, '%');
      trFmtPut(dst, n, o, *p);
    } else {
      break;
    }
  }
  dst[o] = 0;
}
void trFmtU(char *dst, size_t n, const char *tpl, unsigned val) {
  unsigned long nums[1] = {val}; bool isU[1] = {true};
  trFmtExec(dst, n, tpl, nums, isU, 1, nullptr, 0);
}
void trFmtD(char *dst, size_t n, const char *tpl, int val) {
  unsigned long nums[1] = {(unsigned long)(long)val}; bool isU[1] = {false};
  trFmtExec(dst, n, tpl, nums, isU, 1, nullptr, 0);
}
void trFmtS(char *dst, size_t n, const char *tpl, const char *s) {
  const char *strs[1] = {s};
  trFmtExec(dst, n, tpl, nullptr, nullptr, 0, strs, 1);
}
void trFmtUS(char *dst, size_t n, const char *tpl, unsigned u, const char *s) {
  unsigned long nums[1] = {u}; bool isU[1] = {true};
  const char *strs[1] = {s};
  trFmtExec(dst, n, tpl, nums, isU, 1, strs, 1);
}
void trFmtUSS(char *dst, size_t n, const char *tpl, unsigned u, const char *s1, const char *s2) {
  unsigned long nums[1] = {u}; bool isU[1] = {true};
  const char *strs[2] = {s1, s2};
  trFmtExec(dst, n, tpl, nums, isU, 1, strs, 2);
}
void trFmtHHMM(char *dst, size_t n, const char *tpl, int h, int m) {
  unsigned long nums[2] = {(unsigned long)(long)h, (unsigned long)(long)m}; bool isU[2] = {false, false};
  trFmtExec(dst, n, tpl, nums, isU, 2, nullptr, 0);
}

// WD/MO em letras latinas (inglês) para as fontes que só têm ASCII, com o pacote ativo
void uiWdLatin(int i, char *out, size_t n) { strncpy_P(out, WD_L[1][i], n - 1); out[n - 1] = 0; }
void uiMoLatin(int i, char *out, size_t n) { strncpy_P(out, MO_L[1][i], n - 1); out[n - 1] = 0; }
static uint32_t fnvP(PGM_P p) {
  uint32_t h = 2166136261u;
  for (;; p++) {
    const uint8_t c = pgm_read_byte(p);
    if (!c) return h;
    h ^= c;
    h *= 16777619u;
  }
}
const char *trP(PGM_P pt, PGM_P en, PGM_P es) {
  static char buf[4][48];
  static uint8_t k = 0;
  char *b = buf[k++ & 3];
  PGM_P texto = uiLang == 1 ? en : uiLang == 2 ? es : pt;
  if (uiLang == LANG_PACK) {
    // Texto do pacote: só vale se os especificadores de printf forem os mesmos do inglês (alguns tr() são o formato
    // de um snprintf); senão, e sem tradução, o inglês.
    char sigP[16], sigE[16];
    if (langPackText(fnvP(pt), b, sizeof buf[0]) &&
        lpFmtSig(b, [](const char *q) { return *q; }, sigP, sizeof sigP) &&
        lpFmtSig(en, [](const char *q) { return (char)pgm_read_byte(q); }, sigE, sizeof sigE) && !strcmp(sigP, sigE))
      return b;
    texto = en;
  } else if (uiLang >= 3) {
    uint32_t hash = 2166136261u;
    for (PGM_P p = pt;; p++) {
      const uint8_t c = pgm_read_byte(p);
      if (!c) break;
      hash ^= c;
      hash *= 16777619u;
    }
    const uint32_t *hashes = uiLang == 3 ? LANG_DE_H : uiLang == 4 ? LANG_RU_H : LANG_FR_H;
    const uint16_t *offsets = uiLang == 3 ? LANG_DE_O : uiLang == 4 ? LANG_RU_O : LANG_FR_O;
    PGM_P strings = uiLang == 3 ? LANG_DE_S : uiLang == 4 ? LANG_RU_S : LANG_FR_S;
    int16_t inicio = 0;
    int16_t fim = (uiLang == 3 ? LANG_DE_N : uiLang == 4 ? LANG_RU_N : LANG_FR_N) - 1;
    texto = en;  // tr() novo ou alterado sem tradução: mantém a queda para inglês.
    while (inicio <= fim) {
      const int16_t meio = inicio + (fim - inicio) / 2;
      const uint32_t atual = pgm_read_dword(hashes + meio);
      if (atual < hash) inicio = meio + 1;
      else if (atual > hash) fim = meio - 1;
      else {
        texto = strings + pgm_read_word(offsets + meio);
        break;
      }
    }
  }
  strncpy_P(b, texto, sizeof buf[0] - 1);
  b[sizeof buf[0] - 1] = 0;
  return b;
}
// rótulos dentro do anel do Pomodoro: até 11 caracteres
static const char *phaseLabel(uint8_t p) {
  return p == PH_WORK ? tr("FOCO", "FOCUS", "FOCO") : p == PH_SHORT ? tr("PAUSA", "BREAK", "PAUSA") : p == PH_LONG ? tr("PAUSA LONGA", "LONG BREAK", "PAUSA LARGA") : "";
}

// ---------- texto (fonte 6x8 embutida) ----------
// Ideogramas do pacote de idioma (idioma 6): célula 12x12; a partir do tamanho 3, dobrada (24x24).
uint8_t uiPackScale(uint8_t sz) { return sz >= 3 ? 2 : 1; }
// Caractere de 3 bytes em UTF-8 (U+0800..U+FFFF) com o pacote ativo: devolve o code point e avança p; senão 0 e p fica.
uint16_t uiPackNext(const unsigned char *&p) {
  if (uiLang != LANG_PACK || p[0] < 0xE0 || p[0] > 0xEF || (p[1] & 0xC0) != 0x80 || (p[2] & 0xC0) != 0x80) return 0;
  const uint16_t cp = (p[0] & 0x0F) << 12 | (p[1] & 0x3F) << 6 | (p[2] & 0x3F);
  if (cp < 0x800) return 0;
  p += 3;
  return cp;
}
// Desenha o glifo com o canto em (x, y0), escala k; sem o glifo no pacote, uma caixa vazada. Devolve a largura.
int uiPackGlyph(int x, int y0, uint8_t k, uint16_t c, uint16_t cp) {
  uint8_t bm[LP_GLYPH];
  if (!langPackGlyph(cp, bm)) {
    G->drawRect(x + k, y0 + k, 10 * k, 10 * k, c);
    return 12 * k;
  }
  for (int r = 0; r < 12; r++)
    for (int q = 0; q < 12; q++) {
      const int bit = r * 12 + q;
      if (bm[bit >> 3] & (0x80 >> (bit & 7))) G->fillRect(x + q * k, y0 + r * k, k, k, c);
    }
  return 12 * k;
}

int textW(const char *s, uint8_t sz) {
  bool ascii = true;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++)
    if (*p >= 0x80) { ascii = false; break; }
  int n = 0;
  if (ascii) n = strlen(s);
  else if (uiLang == LANG_PACK) {
    int w = 0;
    bool latino = false;  // o espaço de 1 px depois da última letra latina não conta (como no caso sem ideogramas)
    for (const unsigned char *p = (const unsigned char *)s; *p;) {
      if (uiPackNext(p)) { w += 12 * uiPackScale(sz); latino = false; }
      else if (utf8ToCp437(p)) { w += 6 * sz; latino = true; }
    }
    return w ? w - (latino ? sz : 0) : 0;
  } else
    for (const unsigned char *p = (const unsigned char *)s; *p;)
      if (utf8ToCp437(p)) n++;
  return n ? n * 6 * sz - sz : 0;
}
bool textSinalAcima(const char *s) {
  for (const unsigned char *p = (const unsigned char *)s; *p;)
    if (*p < 0x80) p++;
    else if (utf8MaiusculaComSinal(utf8ToCp437(p))) return true;
  return false;
}
void text(int x, int y, uint8_t sz, uint16_t c, const char *s) {
  bool ascii = true;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++)
    if (*p >= 0x80) { ascii = false; break; }
  if (!ascii) {
    G->cp437(true);
    for (const unsigned char *p = (const unsigned char *)s; *p;) {
      if (const uint16_t cp = uiPackNext(p)) {  // ideograma de 12 px centrado na linha de 8*sz
        const uint8_t k = uiPackScale(sz);
        x += uiPackGlyph(x, y + (8 * sz - 12 * k) / 2, k, c, cp);
        continue;
      }
      uint16_t ch = utf8ToCp437(p);
      if (!ch) continue;
      uiDrawPixelGlyph(G, x, y, ch, c, sz);
      x += 6 * sz;
    }
    return;
  }
  G->setTextSize(sz);
  G->setTextColor(c);
  G->setCursor(x, y);
  G->print(s);
}
void textC(int cx, int y, uint8_t sz, uint16_t c, const char *s) { text(cx - textW(s, sz) / 2, y, sz, c, s); }
void textR(int rx, int y, uint8_t sz, uint16_t c, const char *s) { text(rx - textW(s, sz), y, sz, c, s); }

void wxEmptyTexts(const UiState &s, const char *&title, const char *&sub) {
  title = !s.weatherOn ? tr("Clima desligado", "Weather off", "Clima apagado")
        : s.wx.fail    ? tr("Clima indisponível", "Weather unavailable", "Clima no disponible")
                       : tr("Buscando clima", "Fetching weather", "Buscando clima");
  sub = !s.weatherOn ? tr("defina a cidade no painel", "set the city in the panel", "elige la ciudad en el panel")
      : s.wx.fail    ? tr("tentando de novo", "retrying", "reintentando")
                     : nullptr;
}

bool wxForecastChanged(Cache &c, const UiState &s) {
  char key[24];
  snprintf_P(key, sizeof key, PSTR("%u %d %d %d"), (unsigned)s.wx.version, s.weatherOn, s.wx.ok, s.timeOk ? s.now.tm_wday : -1);
  return changed(c, key);
}

void drawRainDrop(int cx, int cy, int r, int tipY, uint16_t c) {
  G->fillCircle(cx, cy, r, c);
  G->fillTriangle(cx - r, cy - 1, cx + r, cy - 1, cx, tipY, c);
}

// Cirílico 5x7: cinco colunas, bit 0 no alto. As caudas usam a oitava linha da célula 6x8.
// Letras iguais às latinas repetem aqui os bytes de glcdfont.c; a tabela inteira fica na flash.
static const uint8_t CYR[66][5] PROGMEM = {
  {0x7C,0x12,0x11,0x12,0x7C}, // А
  {0x7F,0x49,0x49,0x49,0x31}, // Б
  {0x7F,0x49,0x49,0x49,0x36}, // В
  {0x7F,0x01,0x01,0x01,0x01}, // Г
  {0x60,0x3E,0x21,0x3E,0x60}, // Д
  {0x7F,0x49,0x49,0x49,0x41}, // Е
  {0x63,0x14,0x7F,0x14,0x63}, // Ж
  {0x00,0x41,0x49,0x49,0x36}, // З
  {0x7F,0x20,0x10,0x08,0x7F}, // И
  {0x7E,0x21,0x12,0x09,0x7E}, // Й: И nas linhas 1..6 com a breve em "v" nas linhas 0-1
  {0x7F,0x08,0x14,0x22,0x41}, // К
  {0x40,0x3F,0x01,0x01,0x7F}, // Л
  {0x7F,0x02,0x1C,0x02,0x7F}, // М
  {0x7F,0x08,0x08,0x08,0x7F}, // Н
  {0x3E,0x41,0x41,0x41,0x3E}, // О
  {0x7F,0x01,0x01,0x01,0x7F}, // П
  {0x7F,0x09,0x09,0x09,0x06}, // Р
  {0x3E,0x41,0x41,0x41,0x22}, // С
  {0x03,0x01,0x7F,0x01,0x03}, // Т
  {0x03,0x04,0x78,0x04,0x03}, // У (igual ao Y latino)
  {0x1C,0x22,0x7F,0x22,0x1C}, // Ф
  {0x63,0x14,0x08,0x14,0x63}, // Х
  {0x7F,0x40,0x40,0x7F,0x40}, // Ц
  {0x07,0x08,0x08,0x08,0x7F}, // Ч
  {0x7F,0x40,0x7F,0x40,0x7F}, // Ш
  {0x3F,0x20,0x3F,0x20,0x7F}, // Щ
  {0x01,0x7F,0x48,0x48,0x30}, // Ъ
  {0x7F,0x48,0x30,0x00,0x7F}, // Ы
  {0x7F,0x48,0x48,0x48,0x30}, // Ь
  {0x22,0x49,0x49,0x49,0x3E}, // Э
  {0x7F,0x08,0x3E,0x41,0x3E}, // Ю
  {0x46,0x29,0x19,0x09,0x7F}, // Я
  {0x7C,0x55,0x54,0x55,0x44}, // Ё: pontos na linha 0, Е compactado nas linhas 2..6
  {0x20,0x54,0x54,0x78,0x40}, // а
  {0x7E,0x4A,0x4A,0x4A,0x30}, // б: haste a partir da linha 1 e barra no alto, para não ficar igual ao в
  {0x7C,0x54,0x54,0x54,0x28}, // в
  {0x7C,0x04,0x04,0x04,0x04}, // г
  {0xC0,0x78,0x44,0x78,0xC0}, // д
  {0x38,0x54,0x54,0x54,0x18}, // е
  {0x44,0x28,0x7C,0x28,0x44}, // ж
  {0x00,0x44,0x54,0x54,0x28}, // з
  {0x7C,0x40,0x20,0x10,0x7C}, // и
  {0x7C,0x41,0x21,0x11,0x7C}, // й
  {0x7C,0x10,0x28,0x44,0x00}, // к
  {0x40,0x38,0x04,0x04,0x7C}, // л
  {0x7C,0x08,0x30,0x08,0x7C}, // м
  {0x7C,0x10,0x10,0x10,0x7C}, // н
  {0x38,0x44,0x44,0x44,0x38}, // о
  {0x7C,0x04,0x04,0x04,0x7C}, // п
  {0xFC,0x18,0x24,0x24,0x18}, // р
  {0x38,0x44,0x44,0x44,0x28}, // с
  {0x04,0x04,0x7C,0x04,0x04}, // т
  {0x4C,0x90,0x90,0x90,0x7C}, // у
  {0x38,0x44,0x7C,0x44,0x38}, // ф
  {0x44,0x28,0x10,0x28,0x44}, // х
  {0x7C,0x40,0x40,0x7C,0xC0}, // ц
  {0x1C,0x20,0x20,0x20,0x7C}, // ч
  {0x7C,0x40,0x7C,0x40,0x7C}, // ш
  {0x7C,0x40,0x7C,0x40,0xFC}, // щ
  {0x04,0x7C,0x50,0x50,0x20}, // ъ
  {0x7C,0x50,0x20,0x00,0x7C}, // ы
  {0x7C,0x50,0x50,0x50,0x20}, // ь
  {0x28,0x54,0x54,0x54,0x38}, // э
  {0x7C,0x10,0x38,0x44,0x38}, // ю
  {0x48,0x34,0x14,0x14,0x7C}, // я
  {0x38,0x55,0x54,0x55,0x18}, // ё: pontos na linha 0, е nas linhas 2..6
};

static_assert(sizeof(CYR) == 66 * 5, "a tabela cirílica tem 66 glifos de 5 colunas");

// Latinos que a CP437 não tem ou tem achatados (índices 66.., na ordem de utf8_pixel.h).
// Minúsculas ã õ ç: desenhos 5x8 no estilo da CP437 (til nas linhas 0..1; o ç substitui o 0x87 da glcdfont, grosso
// e mais alto que o c). Maiúsculas: a letra inteira da glcdfont e o sinal nas linhas -3..-2, acima da célula, com a
// linha -1 de folga; na célula de 8 linhas a letra teria de encolher para 5 e "SÁB" parecia "SaB".
// Conferidos em sim/sim.cpp (testGlifosTextoUtf8 e testAcentosTela).
static const uint8_t LAT_MIN[3][5] PROGMEM = {
  {0x22,0x55,0x55,0x7A,0x41}, // ã
  {0x3A,0x45,0x45,0x46,0x39}, // õ
  {0x38,0x44,0xC4,0xC4,0x28}, // ç
};
// letra base e sinal de cada maiúscula (índice i de UTF8_LAT + i; 18..20 são as minúsculas acima)
static const char LAT_BASE[UTF8_LAT_N + 1] PROGMEM = "AAAAEEEIIIIOOOOUUU   EAOUN";
static const char LAT_SINAL[UTF8_LAT_N + 1] PROGMEM = "213423521352134213   15554";
// sinais em 2 linhas de 5 colunas: bits 0..4 = linha -3, bits 5..9 = linha -2 (1 agudo, 2 grave, 3 circunflexo,
// 4 til, 5 trema)
static const uint16_t SINAL[5] PROGMEM = {0x088, 0x082, 0x144, 0x136, 0x140};

void uiDrawCyr(int x, int y, int i, uint16_t fg, int sz) {
  if (i < 0 || i >= 66 + UTF8_LAT_N) return;
  const int l = i - 66;
  if (l >= 0 && (l < 18 || l > 20)) {  // maiúscula com sinal
    G->drawChar(x, y, pgm_read_byte(&LAT_BASE[l]), fg, fg, sz);
    const uint16_t m = pgm_read_word(&SINAL[pgm_read_byte(&LAT_SINAL[l]) - '1']);
    for (int b = 0; b < 10; b++)
      if (m & (1u << b)) G->fillRect(x + (b % 5) * sz, y + (b < 5 ? -3 : -2) * sz, sz, sz, fg);
    return;
  }
  const uint8_t *g = l < 0 ? CYR[i] : LAT_MIN[l - 18];
  G->startWrite();
  for (int c = 0; c < 5; c++) {
    uint8_t bits = pgm_read_byte(&g[c]);
    for (int r = 0; r < 8;) {
      while (r < 8 && !(bits & (1u << r))) r++;
      int r0 = r;
      while (r < 8 && (bits & (1u << r))) r++;
      if (r > r0) G->writeFillRect(x + c * sz, y + r0 * sz, sz, (r - r0) * sz, fg);
    }
  }
  G->endWrite();
}

void degree(int x, int y, uint8_t sz, uint16_t c) {
  int r = sz + 1;
  G->drawCircle(x + r, y + r, r, c);
  if (sz >= 3) G->drawCircle(x + r, y + r, r - 1, c);
}
// "23°" centralizado em cx
void tempText(int cx, int y, uint8_t sz, uint16_t c, float v) {
  char b[8];
  snprintf_P(b, sizeof b, PSTR("%d"), (int)lroundf(v));
  int w = textW(b, sz) + sz + 2 * (sz + 1) + 2;
  int x = cx - w / 2;
  text(x, y, sz, c, b);
  degree(x + textW(b, sz) + sz + 1, y, sz, c);
}

// Linha grossa com pontas arredondadas (dois triângulos + dois círculos).
void thickLine(float x0, float y0, float x1, float y1, float w, uint16_t c) {
  float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy), r = w / 2;
  if (len > 0.01f) {
    float nx = -dy / len * r, ny = dx / len * r;
    G->fillTriangle(lroundf(x0 + nx), lroundf(y0 + ny), lroundf(x1 + nx), lroundf(y1 + ny), lroundf(x1 - nx), lroundf(y1 - ny), c);
    G->fillTriangle(lroundf(x0 + nx), lroundf(y0 + ny), lroundf(x1 - nx), lroundf(y1 - ny), lroundf(x0 - nx), lroundf(y0 - ny), c);
  }
  if (r >= 1) {
    G->fillCircle(lroundf(x0), lroundf(y0), lroundf(r), c);
    G->fillCircle(lroundf(x1), lroundf(y1), lroundf(r), c);
  }
}

// ---------- cache de áreas ----------
bool changed(Cache &c, const char *now) {
  if (strcmp(c.s, now) == 0) return false;
  strncpy(c.s, now, sizeof c.s - 1);
  c.s[sizeof c.s - 1] = 0;
  return true;
}

// Tela na frente: o número do mostrador (0..THEME_COUNT-1) ou uma das telas abaixo. Os números das outras
// telas ficam longe dos mostradores: até a 1.19 o Pomodoro era 10, o mesmo do 11º mostrador (Previsão LCD),
// e ao trocar entre os dois a tela não era limpa (um aparecia por cima do outro).
enum : int8_t { SCR_PACK = 100, SCR_POMO, SCR_NOTIFY, SCR_MSG, SCR_COLOR, SCR_ERROR, SCR_VCOM, SCR_OTA };
static_assert(THEME_COUNT < SCR_PACK, "número de mostrador colidiria com o de outra tela");
static int8_t screen = -1;
Cache cStatL, cStatR, cA, cB, cC;
int8_t lastDig[4], lastColon;
uint16_t lastDigCol;
int lastSecW, lastMin, lastHour, lastToday, lastGoal, lastRing, lastDots, lastWxOn;
int8_t lastFace;
uint16_t lastWx;

static void resetCaches() {
  cStatL.s[0] = cStatR.s[0] = cA.s[0] = cB.s[0] = cC.s[0] = 1;  // valor impossível
  cStatL.s[1] = cStatR.s[1] = cA.s[1] = cB.s[1] = cC.s[1] = 0;
  for (auto &d : lastDig) d = -2;
  lastColon = -1;
  lastDigCol = 0xFFFF;
  lastSecW = lastMin = lastHour = lastToday = lastGoal = lastRing = lastDots = lastWxOn = -1;
  lastFace = -1;
  lastWx = 0xFFFF;
}

uint32_t uiEnters = 0;  // quantas vezes a tela inteira foi trocada (main.cpp mede o tempo desse desenho)
static bool enter(int8_t id) {
  if (screen == id) return false;
  screen = id;
  uiEnters++;
  uiScrollEnd();
  resetCaches();
  G->fillScreen(BG);
  return true;
}

void uiBegin(Adafruit_GFX *gfx) {
  G = gfx;
  G->setTextWrap(false);
  uiScrollEnd();
  screen = -1;
}
static bool slideOn = false;  // a próxima tela cheia (screen == -1) substitui um mostrador do firmware
void uiInvalidate() {
  screen = -1;
  slideOn = false;
}
bool uiNeedsFull() { return screen < 0; }
static int8_t slidePrev = -1;  // mostrador que estava na tela quando pediram a troca animada
void uiInvalidateSlide() {
  bool was = screen >= 0 && screen < THEME_COUNT;
  slidePrev = screen;
  screen = -1;
  slideOn = was;
}

// ---------- dígitos em pixel art 5x7 (células sólidas) ----------
static const uint8_t DM[11][7] PROGMEM = {
    {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},
    {0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F}, {0x1F, 0x01, 0x02, 0x06, 0x01, 0x11, 0x0E},
    {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E},
    {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},
    {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C},
    {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00},  // 10 = sinal de menos
};

// p = tamanho da célula; d < 0 = dígito apagado. Células acesas são quadrados cheios
// (traço contínuo); com drawOff, as apagadas recebem "off" (a cor do fundo), o que
// substitui o dígito anterior sem limpar a área antes (sem flicker).
void dmDigit(int x, int y, int d, int p, uint16_t on, uint16_t off, bool drawOff) {
  G->startWrite();
  for (int row = 0; row < 7; row++) {
    uint8_t bits = d < 0 ? 0 : pgm_read_byte(&DM[d][row]);
    for (int col = 0; col < 5;) {
      bool lit = bits & (0x10 >> col);
      int run = 1;  // junta células vizinhas iguais num retângulo só (menos chamadas SPI)
      while (col + run < 5 && (bool)(bits & (0x10 >> (col + run))) == lit) run++;
      if (lit || drawOff) G->writeFillRect(x + col * p, y + row * p, run * p, p, lit ? on : off);
      col += run;
    }
  }
  G->endWrite();
}


void drawTime4(const TimeLayout &L, int a, int b, int c, int d, bool colon, uint16_t on, uint16_t off) {
  int v[4] = {a, b, c, d};
  bool colChanged = on != lastDigCol;
  for (int i = 0; i < 4; i++)
    if (colChanged || lastDig[i] != v[i]) {
      dmDigit(L.x[i], L.y, v[i], L.p, on, off, true);
      lastDig[i] = v[i];
    }
  if (colChanged || lastColon != colon) {
    uint16_t cc = colon ? on : off;
    G->fillRect(L.colonX, L.y + 2 * L.p, L.p, L.p, cc);
    G->fillRect(L.colonX, L.y + 4 * L.p, L.p, L.p, cc);
    lastColon = colon;
  }
  lastDigCol = on;
}

int displayHour(const UiState &s) {
  int h = s.now.tm_hour;
  if (s.hour12) h = h % 12 == 0 ? 12 : h % 12;
  return h;
}

void dateLabel(const UiState &s, char *out, size_t n) {
  if (s.timeOk && uiLang == LANG_PACK && langPackOrder() == 1)  // 12月16日 周三
    snprintf_P(out, n, PSTR("%s%d%s %s"), MO[s.now.tm_mon], s.now.tm_mday, langPackDaySuffix(), WD[s.now.tm_wday]);
  else if (s.timeOk) snprintf_P(out, n, PSTR("%s %02d %s"), WD[s.now.tm_wday], s.now.tm_mday, MO[s.now.tm_mon]);
  else snprintf_P(out, n, PSTR("%s"), tr("SINCRONIZANDO", "SYNCING", "SINCRONIZANDO"));
}

// Barra superior: data à esquerda, texto livre (IP/hora) à direita.
void statusBar(const UiState &s, const char *right, uint16_t bg) {
  char l[24];
  dateLabel(s, l, sizeof l);
  if (changed(cStatL, l)) {
    G->fillRect(0, 3, 120, 11, bg);  // desde y 3: o sinal de SÁB e FÉV fica 3 linhas acima do texto
    text(10, 6, 1, MUTED, l);
  }
  if (changed(cStatR, right)) {
    G->fillRect(120, 4, 120, 10, bg);
    textR(230, 6, 1, MUTED, right);
  }
}

// ---------- ícones de clima ----------
void cloudShape(int cx, int cy, float s, uint16_t c) {
  G->fillCircle(cx - 8 * s, cy + 3 * s, 8 * s, c);
  G->fillCircle(cx + 2 * s, cy - 3 * s, 11 * s, c);
  G->fillCircle(cx + 12 * s, cy + 4 * s, 7 * s, c);
  G->fillRoundRect(cx - 16 * s, cy + 3 * s, 35 * s, 9 * s, 4 * s, c);
}
void sunShape(int cx, int cy, float s) {
  for (int i = 0; i < 8; i++) {
    float a = i * K_PI / 4;
    int x0 = cx + cosf(a) * 13 * s, y0 = cy + sinf(a) * 13 * s;
    int x1 = cx + cosf(a) * 18 * s, y1 = cy + sinf(a) * 18 * s;
    for (int k = -1; k <= 1; k++) G->drawLine(x0 + k, y0, x1 + k, y1, SUN);
  }
  G->fillCircle(cx, cy, 9 * s, SUN);
}
void moonShape(int cx, int cy, float s, uint16_t bg) {
  G->fillCircle(cx, cy, 12 * s, uiRgb(244, 236, 200));
  G->fillCircle(cx + 6 * s, cy - 4 * s, 10 * s, bg);
}
// Desenha sobre uma área já limpa com "bg".
void weatherIcon(int cx, int cy, float s, int c, bool day, uint16_t bg) {
  bool rain = (c >= 51 && c <= 67) || (c >= 80 && c <= 82);
  bool snow = (c >= 71 && c <= 77) || c == 85 || c == 86;
  bool storm = c >= 95;
  if (c == 0) {
    if (day) sunShape(cx, cy, s);
    else moonShape(cx, cy, s, bg);
  } else if (c <= 2) {
    if (day) sunShape(cx - 7 * s, cy - 7 * s, s * 0.75f);
    else moonShape(cx - 7 * s, cy - 7 * s, s * 0.75f, bg);
    cloudShape(cx + 3 * s, cy + 4 * s, s * 0.8f, CLOUD);
  } else if (c == 45 || c == 48) {
    for (int i = 0; i < 4; i++) G->fillRoundRect(cx - 18 * s, cy - 10 * s + i * 7 * s, 36 * s, 3 * s + 1, 2, CLOUD);
  } else {
    cloudShape(cx, cy - 4 * s, s, storm || rain ? DCLOUD : CLOUD);
    if (rain)
      for (int i = -1; i <= 1; i++)
        for (int k = 0; k < 2; k++)
          G->drawLine(cx + i * 9 * s + k, cy + 12 * s, cx + i * 9 * s - 4 * s + k, cy + 20 * s, RAIN);
    if (snow)
      for (int i = -1; i <= 1; i++) G->fillCircle(cx + i * 9 * s, cy + 16 * s, 2 * s + 1, TEXT);
    if (storm) {
      G->fillTriangle(cx + 2 * s, cy + 6 * s, cx - 6 * s, cy + 16 * s, cx + 1 * s, cy + 15 * s, SUN);
      G->fillTriangle(cx - 1 * s, cy + 13 * s, cx + 6 * s, cy + 13 * s, cx - 4 * s, cy + 24 * s, SUN);
    }
  }
}

// Passo da animação dos ícones de clima: um mostrador na tela por vez, então um contador só.
static uint16_t wxAnimStep = 0xFFFF;
bool uiFocusHide = false;
// O que decide redesenhar a parte dos focos: a contagem e a meta, ou (com a chave desligada) a umidade
int focusKey(const UiState &s) { return uiFocusHide ? -1 - (s.weatherOn && s.wx.ok ? s.wx.hum : 1000) : (int)s.today * 1000 + s.dailyGoal; }
void humText(const UiState &s, char *b, size_t n) {
  if (s.weatherOn && s.wx.ok) snprintf_P(b, n, PSTR("%d%%"), s.wx.hum);
  else snprintf_P(b, n, PSTR("--"));
}
bool uiAnimPaused = false;  // não animar (tela apagada ou chave Animação desligada): não redesenha nem pede memória
bool wxAnimTick(uint32_t ms, uint16_t periodMs) {
  if (uiAnimPaused) return false;
  const uint16_t st = (uint16_t)(ms / periodMs);
  if (st == wxAnimStep) return false;
  wxAnimStep = st;
  return true;
}

const char *rainSoonText(uint8_t m) {
  static char b[20];
  if (!m) return "";
  if (m < 15) return tr("chuva logo", "rain soon", "lluvia ya");
  trFmtU(b, sizeof b, tr("chuva %u min", "rain %u min", "lluvia %u min"), m);  // curto: cabe ao lado do tomate
  return b;
}

const char *weatherText(int c) {
  if (c == 0) return tr("Céu limpo", "Clear sky", "Despejado");
  if (c <= 2) return tr("Poucas nuvens", "Few clouds", "Poco nuboso");
  if (c == 3) return tr("Nublado", "Cloudy", "Nublado");
  if (c == 45 || c == 48) return tr("Neblina", "Fog", "Niebla");
  if (c >= 51 && c <= 57) return tr("Garoa", "Drizzle", "Llovizna");
  if ((c >= 61 && c <= 67) || (c >= 80 && c <= 82)) return tr("Chuva", "Rain", "Lluvia");
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return tr("Neve", "Snow", "Nieve");
  if (c >= 95) return tr("Tempestade", "Storm", "Tormenta");
  return "";
}

// Ícone do tempo em pixel art (sprites assets/clima_*.txt), numa grade de 24 x 24 em escala sc: (x, y) é o canto
// da grade; tudo fica dentro de x - sc a x + 24 sc e de y a y + 24 sc. A Previsão usa 1x, os Cartões 2x e o Clima 3x.
// step anda a cada 150 ms (o mostrador defasa por linha); WX_STILL = quadro fixo (animação desligada): sol com
// raios, nuvem centrada, gotas e flocos espalhados, raio aceso e estrelas acesas. Movimentos de 1 px da grade: os
// raios do sol respiram, a nuvem desliza, gotas e flocos caem em ciclo, o raio aparece por ~0,45 s a cada 3,6 s e
// as estrelas da noite brilham uma de cada vez (~0,6 s a cada 1,8 s). day = false troca o sol pela lua.
void wxPixIcon(int x, int y, uint8_t sc, int c, bool day, uint16_t step) {
  const bool still = step == WX_STILL;
  if (still) step = 0;
  const bool rain = (c >= 51 && c <= 67) || (c >= 80 && c <= 82), snow = (c >= 71 && c <= 77) || c == 85 || c == 86;
  const bool storm = c >= 95, fog = c == 45 || c == 48, drizzle = c >= 51 && c <= 57;
  auto R = [&](int gx, int gy, int w, int h, uint16_t col) { G->fillRect(x + gx * sc, y + gy * sc, w * sc, h * sc, col); };
  auto S = [&](const UiSprite *sp, int gx, int gy, uint8_t f) { uiSprite(sp, x + gx * sc, y + gy * sc, sc, f); };
  static const int8_t DRIFT[8] PROGMEM = {0, 0, 1, 1, 0, 0, -1, -1};  // nuvem: 1 px para cada lado, devagar
  const int dx = still ? 0 : (int8_t)pgm_read_byte(&DRIFT[step / 4 % 8]);
  const uint8_t sunF = still ? 0 : step / 2 % 4;
  if (c <= 2 && !day) {  // noite: lua (com estrelas no céu limpo)
    if (c == 0) {
      static const int8_t STAR[3][2] PROGMEM = {{19, 3}, {21, 13}, {14, 20}};
      for (int k = 0; k < 3; k++) {
        const int sx = (int8_t)pgm_read_byte(&STAR[k][0]), sy = (int8_t)pgm_read_byte(&STAR[k][1]);
        const bool on = still || (step + k * 4) % 12 < 4;
        if (on) {
          R(sx - 1, sy, 3, 1, uiRgb(150, 150, 120));
          R(sx, sy - 1, 1, 3, uiRgb(150, 150, 120));
        }
        R(sx, sy, 1, 1, on ? uiRgb(255, 246, 200) : uiRgb(120, 118, 96));
      }
      S(&SPR_CLIMA_LUA, 3, 4, 0);
      return;
    }
    S(&SPR_CLIMA_LUA, 0, 0, 0);
    S(&SPR_CLIMA_NUVEM, 3 + dx, 12, 0);
    return;
  }
  if (c == 0) {
    S(&SPR_CLIMA_SOL, 0, 0, sunF);
    return;
  }
  if (c <= 2) {  // poucas nuvens: sol atrás, nuvem na frente
    S(&SPR_CLIMA_SOL_P, 0, 0, sunF);
    S(&SPR_CLIMA_NUVEM, 3 + dx, 12, 0);
    return;
  }
  if (fog) {  // nuvem clara e três faixas de neblina indo e vindo, cada uma no seu tempo
    S(&SPR_CLIMA_NUVEM, 2, 1, 0);
    for (int k = 0; k < 3; k++) {
      const int o = still ? 0 : (int8_t)pgm_read_byte(&DRIFT[(step / 3 + k * 3) % 8]) * (k == 1 ? -2 : 2);
      const int bx = 1 + k * 2 + o, w = 20 - k * 3;
      R(bx + 1, 14 + k * 4, w - 2, 1, CLOUD);
      R(bx, 15 + k * 4, w, 1, DCLOUD);
    }
    return;
  }
  if (!rain && !snow && !storm) {  // nublado: nuvem carregada atrás, clara na frente, deslizando ao contrário
    S(&SPR_CLIMA_NUVEM_ESCURA, 4 - dx, 3, 0);
    S(&SPR_CLIMA_NUVEM, dx, 10, 0);
    return;
  }
  // chuva, garoa, neve e tempestade: gotas ou flocos nascem sob a nuvem e caem 10 px em ciclo
  const int top = 9;
  if (rain || storm) {
    const int n = drizzle ? 3 : 4;
    for (int k = 0; k < n; k++) {
      const int col = 4 + k * (drizzle ? 6 : 5), fall = (step + k * 3) % 10;
      const int len = drizzle ? 2 : 3, yy = top + fall;
      if (storm && k == 2) continue;  // lugar do raio
      R(col - fall / 3, yy, 1, len, RAIN);
      R(col - fall / 3, yy + len, 1, 1, uiRgb(170, 214, 255));  // ponta mais clara
    }
  }
  if (snow)
    for (int k = 0; k < 3; k++) {
      const int fall = (step / 2 + k * 4) % 11, fx = 5 + k * 6 + (((step / 4 + k) & 2) ? 1 : 0), fy = top + 1 + fall;
      R(fx - 1, fy, 3, 1, TEXT);
      R(fx, fy - 1, 1, 3, TEXT);
    }
  S(snow ? &SPR_CLIMA_NUVEM : &SPR_CLIMA_NUVEM_ESCURA, 2 + dx, 0, 0);
  if (storm && (still || step % 24 < 3)) S(&SPR_CLIMA_RAIO, 12, 13, 0);  // ~0,45 s a cada 3,6 s
}

// ---------- sprites em pixel art (assets/*.txt -> assets.h) ----------
void uiSprite(const UiSprite *sp, int x, int y, uint8_t sc, uint8_t frame, int32_t bg) {
  UiSprite s;
  memcpy_P(&s, sp, sizeof s);
  const uint8_t *px = s.px + (frame % s.frames) * ((s.w * s.h + 1) / 2);
  auto at = [&](int i) { uint8_t b = pgm_read_byte(px + i / 2); return i & 1 ? b & 15 : b >> 4; };
  G->startWrite();
  for (int r = 0; r < s.h; r++)
    for (int c = 0; c < s.w;) {
      int i = r * s.w + c, v = at(i), run = 1;  // junta pixels vizinhos iguais num retângulo só
      while (c + run < s.w && at(i + run) == v) run++;
      if (v || bg >= 0) G->writeFillRect(x + c * sc, y + r * sc, run * sc, sc, v ? pgm_read_word(s.pal + v - 1) : (uint16_t)bg);
      c += run;
    }
  G->endWrite();
}

uint8_t uiSpriteFrame(const UiSprite *sp, uint32_t ms) {
  UiSprite s;
  memcpy_P(&s, sp, sizeof s);
  return s.frames > 1 && s.frameMs ? ms / s.frameMs % s.frames : 0;
}

// Mascote: tomate 16x16 com uma expressão por asset.
static const UiSprite *const FACES[] PROGMEM = {&SPR_TOMATE_FELIZ, &SPR_TOMATE_DORMINDO, &SPR_TOMATE_FOCADO, &SPR_TOMATE_RELAX,
                                        &SPR_TOMATE_COMEMORANDO, &SPR_TOMATE_GUARDA_CHUVA, &SPR_TOMATE_CACHECOL, &SPR_TOMATE_OCULOS};

void mascot(int x, int y, int sc, uint8_t face, int32_t bg) { uiSprite((const UiSprite *)pgm_read_ptr(&FACES[face]), x, y, sc, 0, bg); }

const UiSprite *plantSprite(uint16_t streak) {
  static const UiSprite *const STAGE[8] PROGMEM = {&SPR_PLANTA_SEMENTE, &SPR_PLANTA_BROTO, &SPR_PLANTA_FLOR, &SPR_PLANTA_FLOR,
                                           &SPR_PLANTA_VERDE, &SPR_PLANTA_VERDE, &SPR_PLANTA_MADURA, &SPR_PLANTA_DOURADA};
  return (const UiSprite *)pgm_read_ptr(&STAGE[streak < 7 ? streak : 7]);
}

void streakBadge(int x, int y, uint16_t streak, uint16_t c) {
  if (!streak) return;
  char n[6];
  snprintf_P(n, sizeof n, PSTR("%u"), streak);
  uiSprite(&SPR_CHAMA, x, y, 1);
  text(x + 10, y + 2, 1, c, n);
}

// Atividades do foco (UiActivity): objeto ao lado do tomate e título da tela do Pomodoro.
static const UiSprite *const ACTIVITY_SPRITE[ACT_COUNT] PROGMEM = {&SPR_LIVRO, &SPR_CADERNO, &SPR_NOTEBOOK, &SPR_PRANCHETA, &SPR_PALETA_PINTOR};
static const char *activityLabel(uint8_t a) {
  switch (a) {
    case 1: return tr("ESTUDANDO", "STUDYING", "ESTUDIANDO");
    case 2: return tr("PROGRAMANDO", "CODING", "PROGRAMANDO");
    case 3: return tr("TAREFAS", "TASKS", "TAREAS");
    case 4: return tr("DESENHANDO", "DRAWING", "DIBUJANDO");
  }
  return tr("LENDO", "READING", "LEYENDO");
}

void (*uiFrameHook)() = nullptr;     // o firmware usa para ceder tempo ao Wi-Fi entre quadros
void (*uiLcdViewHook)(bool) = nullptr;
static void notifyLcdView(bool lcd) {
  if (uiLcdViewHook) uiLcdViewHook(lcd);
}
uint32_t (*uiMillis)() = nullptr;    // relógio em ms (firmware: millis); sem ele, passos fixos de 20 ms
void (*uiBlit)(int16_t, int16_t, uint16_t *, int16_t, int16_t) = nullptr;
void (*uiBlitSwap)(int16_t, int16_t, uint16_t *, int16_t, int16_t) = nullptr;

// ---------- rolagem vertical por hardware (ver ui.h) ----------
void (*uiScrollHw)(int16_t, int16_t) = nullptr;
static int16_t scrollRows = 0;  // 0 = parada
bool uiScrollBegin(int rows) {
  if (!uiScrollHw || rows <= 240 || rows > UI_PANEL_ROWS) return false;
  scrollRows = rows;
  uiScrollHw(rows, 0);
  return true;
}
void uiScrollTo(int offset) {
  if (!scrollRows) return;
  offset %= scrollRows;
  if (offset < 0) offset += scrollRows;
  uiScrollHw(scrollRows, offset);
}
void uiScrollEnd() {
  if (!scrollRows) return;
  scrollRows = 0;
  uiScrollHw(0, 0);
}
bool uiScrollActive() { return scrollRows != 0; }

// ---------- recorte (clip) ----------
// Os pacotes de mostrador redesenham só a área que mudou: G passa a ser este embrulho, que
// descarta o que cai fora do retângulo e repassa o resto para a tela de verdade.
UiClip uiClip = {false, 0, 0, 0, 0};
static Adafruit_GFX *realG = nullptr;

class ClipGfx : public Adafruit_GFX {
 public:
  Adafruit_GFX *t = nullptr;
  ClipGfx() : Adafruit_GFX(240, 240) {}
  static bool in(int16_t x, int16_t y) { return x >= uiClip.x0 && x < uiClip.x1 && y >= uiClip.y0 && y < uiClip.y1; }
  static bool rect(int16_t &x, int16_t &y, int16_t &w, int16_t &h) {
    if (x < uiClip.x0) { w -= uiClip.x0 - x; x = uiClip.x0; }
    if (y < uiClip.y0) { h -= uiClip.y0 - y; y = uiClip.y0; }
    if (x + w > uiClip.x1) w = uiClip.x1 - x;
    if (y + h > uiClip.y1) h = uiClip.y1 - y;
    return w > 0 && h > 0;
  }
  void drawPixel(int16_t x, int16_t y, uint16_t c) override { if (in(x, y)) t->drawPixel(x, y, c); }
  void writePixel(int16_t x, int16_t y, uint16_t c) override { if (in(x, y)) t->writePixel(x, y, c); }
  void writeFillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) override { if (rect(x, y, w, h)) t->writeFillRect(x, y, w, h, c); }
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) override { if (rect(x, y, w, h)) t->fillRect(x, y, w, h, c); }
  void writeFastHLine(int16_t x, int16_t y, int16_t w, uint16_t c) override { int16_t h = 1; if (rect(x, y, w, h)) t->writeFastHLine(x, y, w, c); }
  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t c) override { int16_t h = 1; if (rect(x, y, w, h)) t->drawFastHLine(x, y, w, c); }
  void writeFastVLine(int16_t x, int16_t y, int16_t h, uint16_t c) override { int16_t w = 1; if (rect(x, y, w, h)) t->writeFastVLine(x, y, h, c); }
  void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t c) override { int16_t w = 1; if (rect(x, y, w, h)) t->drawFastVLine(x, y, h, c); }
  void startWrite() override { t->startWrite(); }
  void endWrite() override { t->endWrite(); }
};
static ClipGfx clipGfx;

void uiClipBegin(int x0, int y0, int x1, int y1) {
  if (!uiClip.on) realG = G;
  uiClip = {true, (int16_t)(x0 < 0 ? 0 : x0), (int16_t)(y0 < 0 ? 0 : y0), (int16_t)(x1 > 240 ? 240 : x1), (int16_t)(y1 > 240 ? 240 : y1)};
  clipGfx.t = realG;
  clipGfx.setTextWrap(false);
  G = &clipGfx;
}

void uiClipEnd() {
  if (!uiClip.on) return;
  uiClip.on = false;
  G = realG;
}

// ---------- desenho fora da tela (uiOffscreen) ----------
// Sem frame buffer (240x240 x 2 bytes não cabe na RAM): G passa a ser esta faixa de memória, que
// recorta tudo para (bx, by, bw, bh). Os blits (fontes vetoriais, imagens) também caem nela.
class BufGfx : public Adafruit_GFX {
 public:
  uint16_t *buf = nullptr;
  int16_t bx = 0, by = 0, bw = 0, bh = 0;
  BufGfx() : Adafruit_GFX(240, 240) {}
  bool rect(int16_t &x, int16_t &y, int16_t &w, int16_t &h) {
    if (x < bx) { w -= bx - x; x = bx; }
    if (y < by) { h -= by - y; y = by; }
    if (x + w > bx + bw) w = bx + bw - x;
    if (y + h > by + bh) h = by + bh - y;
    return w > 0 && h > 0;
  }
  void fill(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) {
    if (!rect(x, y, w, h)) return;
    typedef uint32_t __attribute__((__may_alias__)) u32a;
    uint32_t c2 = ((uint32_t)c << 16) | c;
    for (int r = 0; r < h; r++) {
      uint16_t *p = buf + (y - by + r) * bw + (x - bx);
      int n = w;
      if (((uintptr_t)p & 2) && n > 0) { *p++ = c; n--; }
      u32a *q = (u32a *)p;
      while (n >= 2) { *q++ = c2; n -= 2; }
      if (n) *(uint16_t *)q = c;
    }
  }
  void put(int16_t x, int16_t y, const uint16_t *px, int16_t w, int16_t h) {
    for (int r = 0; r < h; r++) {
      int yy = y + r, x0 = x > bx ? x : bx, x1 = x + w < bx + bw ? x + w : bx + bw;
      if (yy >= by && yy < by + bh && x1 > x0) memcpy(buf + (yy - by) * bw + (x0 - bx), px + r * w + (x0 - x), (x1 - x0) * 2);
    }
  }
  void drawPixel(int16_t x, int16_t y, uint16_t c) override { fill(x, y, 1, 1, c); }
  void writePixel(int16_t x, int16_t y, uint16_t c) override { fill(x, y, 1, 1, c); }
  void writeFillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) override { fill(x, y, w, h, c); }
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) override { fill(x, y, w, h, c); }
  void writeFastHLine(int16_t x, int16_t y, int16_t w, uint16_t c) override { fill(x, y, w, 1, c); }
  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t c) override { fill(x, y, w, 1, c); }
  void writeFastVLine(int16_t x, int16_t y, int16_t h, uint16_t c) override { fill(x, y, 1, h, c); }
  void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t c) override { fill(x, y, 1, h, c); }
};
static BufGfx bufGfx;
static bool offscreen = false;

// Cobertura de 0..64 sobre a faixa existente; nunca pinta os pixels transparentes.
void uiBlendCoverage(int x, int y, const uint8_t *coverage, int w, uint16_t fg) {
  if (offscreen) {
    if (y < bufGfx.by || y >= bufGfx.by + bufGfx.bh) return;
    int x0 = x > bufGfx.bx ? x : bufGfx.bx;
    int x1 = x + w < bufGfx.bx + bufGfx.bw ? x + w : bufGfx.bx + bufGfx.bw;
    for (int xx = x0; xx < x1; ++xx) {
      int n = coverage[xx-x] / 4; if (n > 16) n = 16;
      if (n) { uint16_t &p = bufGfx.buf[(y - bufGfx.by) * bufGfx.bw + (xx - bufGfx.bx)]; p = mix16(p, fg, n); }
    }
    return;
  }
  // Sem faixa legível, mantém transparência com borda binária (ex.: primeiro desenho ou falta de RAM).
  for (int i = 0; i < w;) {
    while (i < w && coverage[i] < 32) ++i;
    int start = i;
    while (i < w && coverage[i] >= 32) ++i;
    if (i > start) G->drawFastHLine(x + start, y, i - start, fg);
  }
}

static void rawBlit(int16_t x, int16_t y, uint16_t *px, int16_t w, int16_t h) {
  if (offscreen) {
    for (int r = 0; r < h; r++) bufGfx.put(x, y + r, px + r * w, w, 1);
    return;
  }
  if (uiBlit) uiBlit(x, y, px, w, h);
  else (uiClip.on ? realG : G)->drawRGBBitmap(x, y, px, w, h);  // genérico: pixel a pixel (simulador)
}

void blit(int16_t x, int16_t y, uint16_t *px, int16_t w, int16_t h) {
  if (!uiClip.on) {
    rawBlit(x, y, px, w, h);
    return;
  }
  for (int r = 0; r < h; r++) {  // recorta linha a linha
    int yy = y + r;
    if (yy < uiClip.y0 || yy >= uiClip.y1) continue;
    int x0 = x > uiClip.x0 ? x : uiClip.x0, x1 = x + w < uiClip.x1 ? x + w : uiClip.x1;
    if (x1 > x0) rawBlit(x0, yy, px + r * w + (x0 - x), x1 - x0, 1);
  }
}

uint8_t uiOffscreenFail = 0;
static uint16_t *offBuf = nullptr;
static size_t offCap = 0;

void uiOffscreenRelease() {
  if (offscreen || !offBuf) return;
  free(offBuf);
  offBuf = nullptr;
  offCap = 0;
}

bool uiOffscreen(int x, int y, int w, int h, void (*draw)(void *), void *ctx) {
  if (offscreen) {  // já dentro de uma faixa (troca por rolagem): a cena já recorta para ela
    draw(ctx);
    return true;
  }
  if (x < 0) { w += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  if (x + w > 240) w = 240 - x;
  if (y + h > 240) h = 240 - y;
  if (w <= 0 || h <= 0) return true;
  const int BYTES = 8192;  // ~8 KB por faixa: fica retida entre desenhos e é solta sob demanda (álbum/OTA)
  int rows = BYTES / (2 * w);
  if (rows > h) rows = h;
  size_t need = (size_t)w * (size_t)rows * 2;
  if (!offBuf || offCap < need) {
    if (offBuf) {
      free(offBuf);
      offBuf = nullptr;
      offCap = 0;
    }
    size_t want = need < (size_t)BYTES ? (size_t)BYTES : need;
    uint16_t *b = (uint16_t *)malloc(want);
    if (!b && want > need) {
      want = need;
      b = (uint16_t *)malloc(want);
    }
    if (!b) {
      if (uiOffscreenFail < 255) uiOffscreenFail++;
      return false;
    }
    offBuf = b;
    offCap = want;
  }
  Adafruit_GFX *g0 = G;
  UiClip c0 = uiClip;
  for (int sy = y; sy < y + h; sy += rows) {
    int sh = y + h - sy < rows ? y + h - sy : rows;
    bufGfx.buf = offBuf;
    bufGfx.bx = x;
    bufGfx.by = sy;
    bufGfx.bw = w;
    bufGfx.bh = sh;
    bufGfx.setTextWrap(false);
    uiClip = {true, (int16_t)x, (int16_t)sy, (int16_t)(x + w), (int16_t)(sy + sh)};  // blit() e imagens recortam aqui
    offscreen = true;
    G = &bufGfx;
    draw(ctx);
    G = g0;
    offscreen = false;
    uiClip = c0;
    if (uiBlitSwap) uiBlitSwap(x, sy, offBuf, w, sh);
    else rawBlit(x, sy, offBuf, w, sh);
    if (uiFrameHook) uiFrameHook();  // cede tempo ao Wi-Fi entre as faixas
  }
  return true;
}

void uiPaint(bool direct, int x, int y, int w, int h, void (*draw)(void *), void *ctx) {
  if (direct || !uiOffscreen(x, y, w, h, draw, ctx)) draw(ctx);
}

// =====================================================================================
// Fonte vetorial "Geo": dígitos como traços (linhas e arcos) numa grade 6x10, em décimos.
// Sem bitmap na flash: serve em qualquer tamanho e espessura (Neon fino, Flip grosso).
// =====================================================================================
struct Stk { int8_t t; int16_t a, b, c, d, e; };  // t=0 linha (a,b)-(c,d); t=1 arco: centro (a,b), raio c, de d a e graus
static const Stk GEO0[] PROGMEM = {{1, 30, 30, 30, 180, 360}, {0, 0, 30, 0, 70, 0}, {0, 60, 30, 60, 70, 0}, {1, 30, 70, 30, 0, 180}};
static const Stk GEO1[] PROGMEM = {{0, 30, 0, 30, 100, 0}, {0, 8, 22, 30, 0, 0}};
static const Stk GEO2[] PROGMEM = {{1, 30, 30, 30, 180, 380}, {0, 58, 40, 0, 100, 0}, {0, 0, 100, 60, 100, 0}};
static const Stk GEO3[] PROGMEM = {{0, 0, 0, 60, 0, 0}, {0, 60, 0, 30, 40, 0}, {1, 30, 70, 30, 270, 510}};
static const Stk GEO4[] PROGMEM = {{0, 45, 100, 45, 0, 0}, {0, 45, 0, 0, 70, 0}, {0, 0, 70, 60, 70, 0}};
static const Stk GEO5[] PROGMEM = {{0, 60, 0, 5, 0, 0}, {0, 5, 0, 5, 48, 0}, {0, 5, 48, 2, 60, 0}, {1, 30, 70, 30, 200, 510}};
static const Stk GEO6[] PROGMEM = {{1, 30, 70, 30, 0, 360}, {0, 1, 62, 42, 0, 0}};
static const Stk GEO7[] PROGMEM = {{0, 0, 0, 60, 0, 0}, {0, 60, 0, 20, 100, 0}};
static const Stk GEO8[] PROGMEM = {{1, 30, 26, 26, 0, 360}, {1, 30, 70, 30, 0, 360}};
static const Stk GEO9[] PROGMEM = {{1, 30, 30, 30, 0, 360}, {0, 59, 38, 18, 100, 0}};
static const Stk *const GEO[10] PROGMEM = {GEO0, GEO1, GEO2, GEO3, GEO4, GEO5, GEO6, GEO7, GEO8, GEO9};
static const uint8_t GEO_N[10] PROGMEM = {4, 2, 3, 3, 3, 4, 2, 2, 2, 2};

// s = pixels por unidade da grade (o dígito ocupa 6s x 10s); w = espessura do traço.
void geoDigit(float x, float y, int d, float s, float w, uint16_t c) {
  if (d < 0 || d > 9) return;
  const float k = s / 10.0f;
  const Stk *strokes = (const Stk *)pgm_read_ptr(&GEO[d]);
  for (int i = 0, n = pgm_read_byte(&GEO_N[d]); i < n; i++) {
    Stk st;
    memcpy_P(&st, &strokes[i], sizeof st);
    if (st.t == 0) {
      thickLine(x + st.a * k, y + st.b * k, x + st.c * k, y + st.d * k, w, c);
      continue;
    }
    float cx = x + st.a * k, cy = y + st.b * k, r = st.c * k;
    int steps = (st.e - st.d) / 12;
    if (steps < 6) steps = 6;
    float px = cx + r * cosf(st.d * K_PI / 180), py = cy + r * sinf(st.d * K_PI / 180);
    for (int j = 1; j <= steps; j++) {
      float a = (st.d + (st.e - st.d) * j / (float)steps) * K_PI / 180;
      float nx = cx + r * cosf(a), ny = cy + r * sinf(a);
      thickLine(px, py, nx, ny, w, c);
      px = nx;
      py = ny;
    }
  }
}

// Mistura duas cores RGB565 (f=0 -> a, f=1 -> b).
uint16_t mix(uint16_t a, uint16_t b, float f) {
  int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31;
  int br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
  return ((int)(ar + (br - ar) * f) << 11) | ((int)(ag + (bg - ag) * f) << 5) | (int)(ab + (bb - ab) * f);
}

// "23° Poucas nuvens" centralizado (grau desenhado à mão)
void tempDesc(int cy, uint8_t sz, uint16_t ct, uint16_t cd, float t, const char *desc) {
  char n[8];
  snprintf_P(n, sizeof n, PSTR("%d"), (int)lroundf(t));
  int degW = 2 * (sz + 1) + sz;
  int w = textW(n, sz) + degW + 6 * sz + textW(desc, sz);
  int x = 120 - w / 2;
  text(x, cy, sz, ct, n);
  degree(x + textW(n, sz) + sz, cy, sz, ct);
  text(x + textW(n, sz) + degW + 6 * sz, cy, sz, cd, desc);
}

// Tabela gerada de faces_list.h: o número do tema indexa a função, o nome e a descrição.
typedef void (*FaceFn)(const UiState &, bool);
static const FaceFn FACE_FN[THEME_COUNT] PROGMEM = {
#define X(id, fn, name, desc) fn,
    UI_FACES(X)
#undef X
};
#define X(id, fn, name, desc) static const char FNAME_##id[] PROGMEM = name; static const char FDESC_##id[] PROGMEM = desc;
UI_FACES(X)
#undef X
static const char *const FACE_NAME[THEME_COUNT] PROGMEM = {
#define X(id, fn, name, desc) FNAME_##id,
    UI_FACES(X)
#undef X
};
static const char *const FACE_DESC[THEME_COUNT] PROGMEM = {
#define X(id, fn, name, desc) FDESC_##id,
    UI_FACES(X)
#undef X
};
PGM_P uiFaceName(uint8_t t) { return t < THEME_COUNT ? (PGM_P)pgm_read_ptr(&FACE_NAME[t]) : PSTR(""); }
PGM_P uiFaceDesc(uint8_t t) { return t < THEME_COUNT ? (PGM_P)pgm_read_ptr(&FACE_DESC[t]) : PSTR(""); }

// ---------- troca de mostrador por rolagem de hardware ----------
// Anel de 320 linhas: o mostrador antigo (linhas 0..239) sobe e sai pelo topo, passa o vão preto da
// margem (80 linhas) e o novo entra por baixo, parando nas linhas 0..239, onde o offset volta a 0. Nada
// é copiado no fim. O novo é desenhado em faixas de 16 linhas direto nas linhas de RAM que o antigo
// já deixou, atrás da rolagem: a faixa n só é desenhada depois que o antigo saiu da tela (offset
// >= 16*(n+1)) e tem que estar pronta antes de entrar (offset <= 80 + 16*n). Cada faixa roda o
// mostrador inteiro (full) recortado nela: custa ~15 desenhos completos, mas só de CPU de desenho,
// a rolagem em si é um comando por quadro.
struct SlideCtx { const UiState *s; uint8_t t; };
static void slideStrip(void *p) {
  SlideCtx *c = (SlideCtx *)p;
  resetCaches();  // cada faixa é um desenho completo do zero
  G->fillScreen(BG);
  ((FaceFn)pgm_read_ptr(&FACE_FN[c->t]))(*c->s, true);
}
static uint32_t slideNow() {
  static uint32_t fake;  // sem relógio (simulador): 20 ms por consulta
  return uiMillis ? uiMillis() : (fake += 20);
}
static bool slideTo(const UiState &s, uint8_t t) {
  const int R = UI_PANEL_ROWS, STRIP = 16, N = 240 / STRIP, GAP = R - 240;
  const uint32_t MS = 700;
  if (!uiScrollBegin(R)) return false;
  SlideCtx c = {&s, t};
  uint32_t t0 = slideNow();
  int done = 0;  // faixas desenhadas
  bool ok = true;
  for (;;) {
    uint32_t e = slideNow() - t0;
    uint32_t x = (e > MS ? MS : e) * 1024 / MS, sm = x * x * (3072 - 2 * x) >> 20;  // suaviza início e fim
    int want = R * sm / 1024, cap = done < N ? GAP + STRIP * done : R;
    int L = want < cap ? want : cap;
    uiScrollTo(L);  // L == R é offset 0 outra vez, já com o mostrador novo
    if (L >= R) break;
    if (done < N && L >= STRIP * (done + 1)) {
      if (!uiOffscreen(0, STRIP * done, 240, STRIP, slideStrip, &c)) { ok = false; break; }  // sem memória
      done++;
    } else if (uiFrameHook) uiFrameHook();
  }
  uiScrollEnd();
  return ok;  // false: quem chamou desenha o mostrador novo do jeito normal (tela cheia)
}

// ---------- troca entre os mostradores LCD (LCD retrô, Previsão LCD, Mundo, Mundo relógio): moldura parada, tinta com tempo de resposta ----------
// Os dois mostradores têm a mesma moldura (retângulo arredondado verde-acinzentado e sombra interna); mudam
// o miolo (x 10..229, y 28..207: os dígitos grandes do LCD retrô passam de x 14) e os rótulos de fora
// (y < 24 e y >= 210), que nunca passam da moldura. Num LCD de verdade o segmento não acende nem apaga de
// estalo: escurece e clareia. Como na rolagem (slideTo), a troca é guiada pelo relógio, não por degraus
// fixos: a cada volta o miolo é redesenhado com a tinta do instante (o antigo de 100 a 34 por cento em
// 180 ms, o novo de 34 a 100 por cento até 360 ms) e os rótulos vão para a posição do instante (até 450 ms);
// o número de quadros é o que o aparelho consegue desenhar nesse tempo. Cada quadro do miolo é um desenho
// completo recortado em faixas de uiOffscreen (<= 8 KB, sem memória extra) cuja cor é puxada para o fundo
// do LCD depois de pronta (inkFade). Os rótulos brancos de fora deslizam para o lado: o antigo sai pela
// esquerda e o novo entra pela direita, redesenhados depois de cada quadro do miolo (antes, com 5 degraus
// de 90 ms e 10 passos de 45 ms, os passos dos rótulos esperavam o miolo e saíam aos saltos). Nenhum pixel
// da moldura é redesenhado.
void (*uiStepHook)() = nullptr;  // fim de cada quadro da troca (o simulador guarda os quadros)
struct LcdCtx { SlideCtx s; const UiState *st; int16_t a, dxOld, dxNew; uint8_t kOld, kNew; };
// tinta (qualquer cor da faixa que não seja o preto de fora do vidro) a a/256 do caminho até o fundo do LCD
static void inkFade(int a) {
  const uint16_t bg = uiRgb(166, 180, 140);
  const int r0 = bg >> 11, g0 = (bg >> 5) & 63, b0 = bg & 31;
  uint16_t *p = bufGfx.buf;
  for (int i = 0, n = bufGfx.bw * bufGfx.bh; i < n; i++) {
    uint16_t c = p[i];
    if (c == BG) continue;
    int r = r0 + (((c >> 11) - r0) * a >> 8), g = g0 + ((((c >> 5) & 63) - g0) * a >> 8), b = b0 + (((c & 31) - b0) * a >> 8);
    p[i] = r << 11 | g << 5 | b;
  }
}
static void lcdFadeStrip(void *p) {
  LcdCtx *c = (LcdCtx *)p;
  slideStrip(&c->s);
  if (c->a < 256) inkFade(c->a);
}
static uint8_t lcdKind(int8_t t) { return t == THEME_FORECAST_LCD ? 1 : t == THEME_WORLD ? 2 : t == THEME_WORLD_WATCH ? 3 : 0; }  // índice do rótulo (lcdLabel)
static void lcdLabels(const UiState &s, uint8_t kind, int dx) {
  const uint16_t gray = uiRgb(170, 170, 182);
  textC(120 + dx, 9, 1, gray, lcdLabel(kind));
  if (kind == 1) {
    textC(119 + dx, 216, 1, gray, "MAX");
    textC(161 + dx, 216, 1, gray, "MIN");
  } else textC(120 + dx, 220, 1, MUTED, s.ip ? s.ip : "");
}
static void lcdLabelStrip(void *p) {
  LcdCtx *c = (LcdCtx *)p;
  G->fillScreen(BG);
  lcdLabels(*c->st, c->kOld, c->dxOld);
  lcdLabels(*c->st, c->kNew, c->dxNew);
}
static bool isLcd(int8_t t) { return t == THEME_LCD || t == THEME_FORECAST_LCD || t == THEME_WORLD || t == THEME_WORLD_WATCH; }
static bool lcdPair(int8_t a, int8_t b) { return a != b && isLcd(a) && isLcd(b); }
static bool lcdFade(const UiState &s, uint8_t from, uint8_t t) {
  const int32_t HALF = 180, INK_END = 360, END = 450, INK_MIN = 88;  // ms; tinta mínima 88/256 (34 por cento)
  LcdCtx c = {{&s, from}, &s, 256, 0, 240, lcdKind(from), lcdKind(t)};
  uint32_t t0 = slideNow();
  int16_t drawnA = 256, drawnP = 0;  // tinta e posição dos rótulos na tela: no início, o mostrador antigo inteiro (já desenhado)
  for (;;) {
    int32_t e = slideNow() - t0;
    if (e > END) e = END;
    uint8_t face = e < HALF ? from : t;
    int16_t a = e < HALF ? 256 - (256 - INK_MIN) * e / HALF : e < INK_END ? INK_MIN + (256 - INK_MIN) * (e - HALF) / (INK_END - HALF) : 256;
    bool step = false;
    if (face != c.s.t || a != drawnA) {
      c.s.t = face;
      c.a = drawnA = a;
      if (!uiOffscreen(10, 28, 220, 180, lcdFadeStrip, &c)) return false;
      step = true;
      e = slideNow() - t0;  // os rótulos vão para o instante de agora, depois do miolo
      if (e > END) e = END;
    }
    int x = e * 1024 / END;
    int16_t p = 240 * (x * x * (3072 - 2 * x) >> 20) / 1024;  // suaviza início e fim
    if (p != drawnP) {
      c.dxOld = -p;
      c.dxNew = 240 - p;
      drawnP = p;
      // rótulo de cima desde y 6: o sinal de PREVISÃO e PRONÓSTICO fica 3 linhas acima do texto (y 9)
      if (!uiOffscreen(0, 6, 240, 12, lcdLabelStrip, &c) || !uiOffscreen(0, 214, 240, 16, lcdLabelStrip, &c)) return false;
      step = true;
    }
    if (step) {
      if (uiStepHook) uiStepHook();
    } else if (e >= END) break;  // fim: miolo novo com a tinta toda e rótulos no lugar, já desenhados
    else if (uiFrameHook) uiFrameHook();
  }
  return true;
}

void uiRenderClock(const UiState &s) {
  notifyLcdView(isLcd(s.theme));
  if (s.theme == THEME_PACK) {  // mostrador instalado como pacote (facepack.cpp)
    slideOn = false;
    bool full = enter(SCR_PACK);
    facePackRender(s, full);
    return;
  }
  uint8_t t = s.theme < THEME_COUNT ? s.theme : 0;
  if (slideOn) {
    slideOn = false;
    bool lcd = screen == -1 && lcdPair(slidePrev, t);
    if (lcd && lcdFade(s, slidePrev, t)) {  // sem memória para as faixas: desenha o novo do jeito normal, abaixo
      screen = t;
      return;
    }
    if (screen == -1 && !lcd && slideTo(s, t)) {
      screen = t;
      return;
    }
  }
  bool full = enter(t);
  ((FaceFn)pgm_read_ptr(&FACE_FN[t]))(s, full);
}

static void notifyClean(const char *in, char out[49]) {
  char *q = out;
  for (const unsigned char *p = (const unsigned char *)in; *p;) {
    const unsigned char *begin = p;
    uint16_t glyph = utf8ToCp437(p);
    if (!glyph) *q++ = '?';
    else while (begin < p) *q++ = *begin++;
  }
  *q = 0;
}

// Quebra em até maxRows linhas; devolve maxRows + 1 se não coube. No tamanho 2 cabem 16 caracteres por linha e 48 B chegam a 6 linhas.
static const int NOTIFY_ROWS = 6;
static int notifyWrap(const char *s, uint8_t sz, char line[NOTIFY_ROWS][49], int maxRows) {
  memset(line, 0, NOTIFY_ROWS * 49);
  int row = 0;
  const char *p = s;
  while (*p) {
    while (*p == ' ') p++;
    if (!*p) break;
    const char *word = p;
    while (*p && *p != ' ') p++;
    const char *end = p;

    size_t used = strlen(line[row]), wordLen = (size_t)(end - word);
    if (used) {
      char test[49];
      memcpy(test, line[row], used);
      test[used] = ' ';
      memcpy(test + used + 1, word, wordLen);
      test[used + 1 + wordLen] = 0;
      if (textW(test, sz) <= 192) {
        memcpy(line[row], test, used + 2 + wordLen);
        continue;
      }
      if (++row >= maxRows) return maxRows + 1;
    }

    const char *part = word;
    while (part < end) {
      used = strlen(line[row]);
      const unsigned char *next = (const unsigned char *)part;
      utf8ToCp437(next);
      size_t n = (size_t)(next - (const unsigned char *)part);
      memcpy(line[row] + used, part, n);
      line[row][used + n] = 0;
      if (textW(line[row], sz) > 192) {
        line[row][used] = 0;
        if (++row >= maxRows) return maxRows + 1;
        continue;
      }
      part += n;
    }
  }
  return row + 1;
}

void uiRenderNotify(const UiState &s, const char *message) {
  notifyLcdView(false);
  bool full = enter(SCR_NOTIFY);
  static int lastMinute = -2;
  if (full) {
    const uint16_t bg = uiRgb(11, 70, 84), card = uiRgb(24, 43, 58), ink = uiRgb(244, 246, 255);
    G->fillScreen(bg);
    G->fillRoundRect(10, 32, 220, 164, 14, card);
    G->fillCircle(28, 20, 8, uiRgb(95, 240, 224));
    G->fillTriangle(22, 25, 20, 31, 28, 26, uiRgb(95, 240, 224));
    char clean[49], line[NOTIFY_ROWS][49];
    notifyClean(message, clean);
    uint8_t sz = 3;
    int rows = notifyWrap(clean, sz, line, 3);
    if (rows > 3) { sz = 2; rows = notifyWrap(clean, sz, line, NOTIFY_ROWS); }  // nunca corta o texto
    int gap = sz == 3 ? 9 : 8;
    int total = rows * 8 * sz + (rows - 1) * gap;
    int y = 32 + (164 - total) / 2;
    for (int i = 0; i < rows; i++, y += 8 * sz + gap) textC(120, y, sz, ink, line[i]);
    lastMinute = -2;
  }
  int minute = s.timeOk ? s.now.tm_min : -1;
  if (minute != lastMinute) {
    char hm[8];
    if (s.timeOk) snprintf_P(hm, sizeof hm, PSTR("%02d:%02d"), displayHour(s), s.now.tm_min);
    else snprintf_P(hm, sizeof hm, PSTR("--:--"));
    G->fillRect(150, 210, 78, 18, uiRgb(11, 70, 84));
    textR(226, 212, 2, uiRgb(244, 246, 255), hm);
    lastMinute = minute;
  }
}

// ---------- Pomodoro: anel de progresso ----------
static const TimeLayout TL_POMO PROGMEM = {{44, 79, 132, 167}, 70, 6, 117};

static uint16_t phaseColor(uint8_t p) { return p == PH_WORK ? WORK : p == PH_SHORT ? SHORT : LONG; }

static const int AX = 120, AY = 120;  // centro do anel

static void ringDot(int deg, uint16_t c) {
  float a = (deg - 90) * K_PI / 180;
  G->fillCircle(AX + cosf(a) * 110, AY + sinf(a) * 110, 6, c);
}

// Trilho completo do anel em scanlines (substitui 360 círculos sobrepostos / ~4.600 transações SPI).
static void ringTrack(uint16_t c) {
  const int R = 110, W = 6, RO = R + W, RI = R - W;
  const int RO2 = RO * RO, RI2 = RI * RI;
  G->startWrite();
  for (int dy = -RO; dy <= RO; dy++) {
    int y = AY + dy;
    int ox = (int)sqrtf((float)(RO2 - dy * dy));
    if (dy >= -RI && dy <= RI) {
      int ix = (int)sqrtf((float)(RI2 - dy * dy));
      int lw = ox - ix;
      if (lw > 0) {
        G->writeFillRect(AX - ox, y, lw, 1, c);
        G->writeFillRect(AX + ix + 1, y, lw, 1, c);
      }
    } else {
      G->writeFillRect(AX - ox, y, 2 * ox + 1, 1, c);
    }
  }
  G->endWrite();
}

void uiRenderPomodoro(const UiState &s) {
  TimeLayout pomo;
  memcpy_P(&pomo, &TL_POMO, sizeof pomo);
  notifyLcdView(false);
  bool full = enter(SCR_POMO);
  uint16_t col = phaseColor(s.phase);
  // anel: trilho apagado + progresso na cor da fase, desenhado só no trecho novo (totalMs <= 99 min cabe em 32 bits x 360)
  int target = (s.totalMs && s.remainingMs < s.totalMs) ? (int)((uint32_t)(s.totalMs - s.remainingMs) * 360u / s.totalMs) : 0;
  if (full || target < lastRing) {
    ringTrack(DIM);
    lastRing = 0;
    ringDot(0, col);
  }
  for (int d = lastRing + 1; d <= target; d++) ringDot(d, col);
  if (target > lastRing) lastRing = target;

  uint8_t act = s.activity < ACT_COUNT ? s.activity : ACT_READ;
  const char *label = s.phase == PH_WORK ? activityLabel(act) : phaseLabel(s.phase);
  if (changed(cA, label)) {
    G->fillRect(50, 44, 140, 18, BG);  // dentro do anel (raio interno 104)
    textC(120, 46, 2, col, label);
  }

  uint32_t secs = (s.remainingMs + 999) / 1000;
  int m = secs / 60 > 99 ? 99 : secs / 60, sec = secs % 60;
  // pausado: mantém os dígitos legíveis (suavizados) enquanto os dois pontos piscam devagar
  bool colonOn = s.running || (s.timeOk ? s.now.tm_sec % 2 == 0 : true);
  uint16_t digitCol = s.running ? col : mix16(col, BG, 9);
  drawTime4(pomo, m / 10, m % 10, sec / 10, sec % 10, colonOn, digitCol, BG);

  int total = s.longEvery ? s.longEvery : 1;
  int done = s.phase == PH_LONG ? total : s.cycleDone % total;
  if (done != lastDots || total != lastGoal) {
    G->fillRect(40, 122, 160, 14, BG);
    int gap = 16, x0 = 120 - (total - 1) * gap / 2;
    for (int i = 0; i < total; i++) {
      if (i < done) G->fillCircle(x0 + i * gap, 129, 4, WORK);
      else G->drawCircle(x0 + i * gap, 129, 4, MUTED);
    }
    lastDots = done;
    lastGoal = total;
  }

  // tomate + objeto da atividade (foco) ou café (pausa); quando uma fase termina, a animação de fim
  int8_t key;  // rosto * 8 + objeto (0..ACT_COUNT-1 = atividade, 7 = café); 64+ = quadro da animação
  if (s.celebrate) key = 64 + uiSpriteFrame(&SPR_TOMATE_FIM, s.ms);
  else key = (!s.running ? FACE_SLEEP : s.phase == PH_WORK ? FACE_FOCUS : FACE_RELAX) * 8 + (s.phase == PH_WORK ? act : 7);
  if (key != lastFace) {
    if ((key >= 64) != (lastFace >= 64)) G->fillRect(84, 136, 72, 44, BG);  // troca de layout
    if (key >= 64) uiSprite(&SPR_TOMATE_FIM, 104, 138, 2, key - 64, BG);    // bg repinta o quadro anterior
    else {
      mascot(86, 144, 2, key / 8, BG);
      uiSprite(key % 8 == 7 ? &SPR_CAFE : (const UiSprite *)pgm_read_ptr(&ACTIVITY_SPRITE[key % 8]), 122, 144, 2, 0, BG);
    }
    lastFace = key;
  }

  char st[32], sess[10] = "";
  if (s.sessionCycles) {
    uint8_t cur = s.sessionFoci + (s.phase == PH_WORK ? 1 : 0);
    if (cur > s.sessionCycles) cur = s.sessionCycles;
    snprintf_P(sess, sizeof sess, PSTR("%u/%u - "), cur, s.sessionCycles);
  }
  if (!s.running) snprintf_P(st, sizeof st, PSTR("%s%s"), sess, tr("PAUSADO", "PAUSED", "PAUSADO"));
  else if (s.timeOk) {
    struct tm t = s.now, e;
    time_t end = mktime(&t) + secs;
    localtime_r(&end, &e);
    char endTxt[20];
    trFmtHHMM(endTxt, sizeof endTxt, tr("termina %02d:%02d", "ends %02d:%02d", "termina %02d:%02d"), e.tm_hour, e.tm_min);
    snprintf_P(st, sizeof st, PSTR("%s%s"), sess, endTxt);
  } else if (sess[0]) {
    sess[strlen(sess) - 3] = 0;  // remove " - " sem hora
    snprintf_P(st, sizeof st, PSTR("%s"), sess);
  } else st[0] = 0;
  if (changed(cB, st)) {
    G->fillRect(50, 184, 140, 10, BG);
    textC(120, 186, 1, s.running ? MUTED : TEXT, st);
  }
}

// ---------- telas avulsas ----------
static int8_t bootLast = -1;  // posição desenhada da barra do início (-1: tela nova, desenha a moldura)
void uiMessage(const char *title, const char *l1, const char *l2, const char *l3) {
  notifyLcdView(false);
  uiScrollEnd();
  screen = SCR_MSG;
  bootLast = -1;
  G->fillScreen(BG);
  mascot(96, 34, 3, FACE_HAPPY);  // conjunto (tomate, textos e a barra do início) centralizado na altura
  textC(120, 98, 2, TEXT, title);
  textC(120, 126, 2, WORK, l1);
  textC(120, 158, 1, MUTED, l2);
  textC(120, 172, 1, MUTED, l3);
}

// Identidade do Pomodoro: mascote, fonte em pixels, coral e cartões do mesmo kit dos mostradores.
// A referência orienta a disposição: QR à esquerda, senha/instrução à direita.
// QR com credenciais reais e margem branca de quatro módulos, sem texto ou ornamento sobre o código.
void uiWifiSetup(const char *ssid, const char *pass, const char *ip, bool connected, bool recovery) {
  uiScrollEnd();
  screen = SCR_MSG;
  bootLast = -1;
  G->fillScreen(BG);
  const uint16_t status = connected ? SHORT : WORK;
  textC(120, 12, 1, recovery ? WORK : status, recovery ? tr("MODO DE RECUPERAÇÃO", "RECOVERY MODE", "MODO DE RECUPERACIÓN")
      : connected ? tr("CELULAR CONECTADO", "PHONE CONNECTED", "CELULAR CONECTADO")
      : tr("CONFIGURE O WI-FI", "SET UP WI-FI", "CONFIGURA EL WI-FI"));
  mascot(50, 32, 2, FACE_HAPPY);
  text(95, 32, 2, TEXT, "SmallTV");
  text(95, 51, 2, WORK, "Pomodoro");
  textC(120, 77, 1, MUTED, ip);
  G->fillRoundRect(6, 92, 228, 132, 8, CARD);

  char payload[SETUP_WIFI_TEXT];
  bool ok;
  if (connected) {
    int n = snprintf_P(payload, sizeof payload, PSTR("http://%s/"), ip);
    ok = n > 0 && (size_t)n < sizeof payload;
  } else ok = setupWifiPayload(payload, sizeof payload, ssid, pass);
  uint8_t qr[SETUP_QR_BYTES];
  ok = ok && setupQrEncode(payload, qr);
  if (ok) {
    const int box = 123, scale = 3, quiet = 4, modules = qrcodegen_getSize(qr);
    int side = (modules + 2 * quiet) * scale, x0 = 10 + (box - side) / 2, y0 = 96 + (box - side) / 2;
    G->fillRect(x0, y0, side, side, 0xFFFF);
    G->startWrite();
    for (int y = 0; y < modules; y++)
      for (int x = 0; x < modules; ) {
        if (!qrcodegen_getModule(qr, x, y)) { x++; continue; }
        int run = 1;
        while (x + run < modules && qrcodegen_getModule(qr, x + run, y)) run++;
        G->writeFillRect(x0 + (x + quiet) * scale, y0 + (y + quiet) * scale, run * scale, scale, 0);
        x += run;
      }
    G->endWrite();
  } else {
    textC(71, 140, 1, MUTED, tr("Use os dados", "Use the details", "Usa los datos"));
    textC(71, 152, 1, MUTED, tr("ao lado", "on the right", "de al lado"));
  }
  text(141, 105, 1, MUTED, tr("ETAPA", "STEP", "PASO"));
  text(177, 105, 1, status, connected ? "2/2" : "1/2");
  if (connected) {
    if (recovery) {  // a recuperação não tem portal cativo (sem DNS): o QR é o caminho
      text(141, 125, 1, TEXT, tr("Escaneie o QR", "Scan this QR", "Escanea el QR"));
      text(141, 137, 1, TEXT, tr("para abrir", "to open", "para abrir"));
      text(141, 149, 1, TEXT, tr("o painel", "the panel", "el panel"));
    } else {
      text(141, 125, 1, TEXT, tr("Se o portal", "If the portal", "Si el portal"));
      text(141, 137, 1, TEXT, tr("não abrir,", "stays closed,", "no se abre,"));
      text(141, 149, 1, TEXT, tr("escaneie o QR", "scan this QR", "escanea el QR"));
    }
    text(141, 176, 2, TEXT, tr("Abrir", "Open", "Abrir"));
    text(141, 195, 2, TEXT, tr("painel", "panel", "panel"));
    textC(120, 230, 1, MUTED, recovery ? tr("Envie o firmware pelo painel", "Upload firmware in the panel", "Envía firmware desde el panel")
        : tr("Escolha o Wi-Fi de casa", "Choose your home Wi-Fi", "Elige tu Wi-Fi de casa"));
  } else {
    text(141, 125, 1, TEXT, tr("Escaneie para", "Scan to join", "Escanea para"));
    text(141, 137, 1, TEXT, tr("conectar", "this network", "conectarte"));
    text(141, 165, 1, MUTED, tr("Senha Wi-Fi", "Wi-Fi password", "Clave Wi-Fi"));
    text(136, 184, strlen(pass) <= 8 ? 2 : 1, TEXT, pass);
    textC(120, 230, 1, MUTED, ssid);
  }
}

// Troca só a linha de destaque da mensagem na tela (ex.: "Iniciando" -> "Conectando Wi-Fi"), sem redesenhar o resto
void uiMessageLine(const char *l1) {
  if (screen != SCR_MSG) return;
  G->fillRect(0, 124, 240, 20, BG);
  textC(120, 126, 2, WORK, l1);
}

// Tela de início: barra em pixel art (moldura de cantos recortados e 16 blocos de 8x8). Enquanto falta alguma
// etapa (Wi-Fi, hora), 4 blocos acesos vão e voltam aos saltos, de bloco em bloco (não há como saber quanto
// falta); done >= 2: todos acendem. Só redesenha quando a posição muda, sem refazer a tela.
void uiBootProgress(uint32_t ms, uint8_t done) {
  if (screen != SCR_MSG) return;
  const int N = 16, B = 8, GAP = 2, LIT = 4, w = N * (B + GAP) - GAP + 8, h = B + 8, x0 = 120 - w / 2, y0 = 192;
  int pos = done >= 2 ? N : (int)(ms / 90 % (2 * (N - LIT)));
  if (pos < N && pos > N - LIT) pos = 2 * (N - LIT) - pos;
  if (pos == bootLast) return;
  if (bootLast < 0) {  // moldura: 2 px, sem os cantos
    G->fillRect(x0 + 2, y0, w - 4, 2, MUTED);
    G->fillRect(x0 + 2, y0 + h - 2, w - 4, 2, MUTED);
    G->fillRect(x0, y0 + 2, 2, h - 4, MUTED);
    G->fillRect(x0 + w - 2, y0 + 2, 2, h - 4, MUTED);
  }
  bootLast = pos;
  for (int i = 0; i < N; i++) {
    bool on = pos == N || (i >= pos && i < pos + LIT);
    G->fillRect(x0 + 4 + i * (B + GAP), y0 + 4, B, B, on ? WORK : CARD2);
  }
}

// Enquanto o relógio não tem hora: quatro pontinhos no alto, um aceso que vai e volta, por cima do mostrador
void uiSyncHint(uint32_t ms) {
  int p = ms / 200 % 6, on = p < 4 ? p : 6 - p;
  for (int i = 0; i < 4; i++) G->fillCircle(108 + i * 8, 5, 2, i == on ? WORK : MUTED);
}

void uiColorTest() {
  notifyLcdView(false);
  uiScrollEnd();
  screen = SCR_COLOR;
  G->fillScreen(BG);
  textC(120, 8, 1, TEXT, tr("TESTE DE CORES", "COLOR TEST", "PRUEBA DE COLOR"));
  const uint16_t c[4] = {0xF800, 0x07E0, 0x001F, 0xFFFF};
  const char *n[4] = {tr("VERMELHO", "RED", "ROJO"), tr("VERDE", "GREEN", "VERDE"), tr("AZUL", "BLUE", "AZUL"), tr("BRANCO", "WHITE", "BLANCO")};
  for (int i = 0; i < 4; i++) {
    G->fillRect(i * 60 + 4, 26, 52, 160, c[i]);
    textC(i * 60 + 30, 194, 1, TEXT, n[i]);
  }
  textC(120, 218, 1, MUTED, tr("o 1º deve ser vermelho e o", "the 1st should be red and the", "la 1.ª debe ser roja y el"));
  textC(120, 228, 1, MUTED, tr("fundo preto", "background black", "fondo negro"));
}

// Teste anti-fantasma: cinza médio alternado com preto pixel a pixel. Com o VCOM (tensão comum do
// painel) fora do ponto, os pixels "positivos" e "negativos" de cada quadro ficam com brilhos
// diferentes e a estampa tremula; no ponto certo ela fica parada, e a imagem fantasma é a menor.
// Quatro estampas porque o painel pode inverter a polaridade por ponto, por linha ou por coluna.
void uiVcomTest(uint8_t vcom, bool full) {
  notifyLcdView(false);
  static const uint16_t GRAY = uiRgb(128, 128, 128);
  if (full) {
    uiScrollEnd();
    screen = SCR_VCOM;
    G->fillScreen(BG);
    textC(120, 6, 1, TEXT, tr("ANTI-FANTASMA", "ANTI-GHOSTING", "ANTIFANTASMA"));
    uint16_t *row = uiRowBuf();
    for (int q = 0; q < 4; q++) {
      const int x0 = 8 + (q % 2) * 116, y0 = 40 + (q / 2) * 92;
      for (int y = 0; y < 84; y++) {
        for (int x = 0; x < 108; x++) {
          bool on = q == 0 ? ((x + y) & 1) : q == 1 ? (y & 1) : q == 2 ? (x & 1) : true;
          row[x] = on ? GRAY : BG;
        }
        blit(x0, y0 + y, row, 108, 1);
      }
    }
    textC(120, 218, 1, MUTED, tr("mova até a estampa parar", "move until the pattern stops", "mueve hasta que no tiemble"));
    textC(120, 228, 1, MUTED, tr("de tremer", "flickering", "el patrón"));
  }
  int mv = 100 + 25 * vcom;  // registrador VCOMS do ST7789: 0,100 V + 25 mV por passo
  char v[20];
  snprintf_P(v, sizeof v, PSTR("VCOM %d%c%03d V"), mv / 1000, uiLang == 1 ? '.' : ',', mv % 1000);
  G->fillRect(0, 18, 240, 18, BG);
  textC(120, 20, 2, vcom == UI_VCOM_DEFAULT ? TEXT : SUN, v);
}

// ---------- atualização pela rede (ota_update.cpp) ----------
// Desenho direto no painel, sem buffer: a tela inteira uma vez no começo e, depois, só os blocos da barra que
// mudaram e o número, quando a porcentagem muda (no máximo 100 redesenhos pequenos, sem atrasar o envio).
// Barra no estilo da tela de início: moldura de cantos recortados e 20 blocos de 8x8 que enchem da esquerda.
static const int OTA_N = 20, OTA_B = 8, OTA_W = OTA_N * (OTA_B + 2) - 2 + 8, OTA_X = 120 - OTA_W / 2, OTA_Y = 122;
static int16_t otaPx = -1;  // pixels da barra acesos; -1: a barra não está na tela (outra tela ou a de falha)
static uint8_t otaPct;      // porcentagem escrita na tela

static void otaBar(int px) {  // acende até px (0..OTA_N * OTA_B), redesenhando só os blocos que mudam
  for (int i = 0; i < OTA_N; i++) {
    int was = otaPx - i * OTA_B, now = px - i * OTA_B;
    was = was < 0 ? 0 : was > OTA_B ? OTA_B : was;
    now = now < 0 ? 0 : now > OTA_B ? OTA_B : now;
    if (was == now && otaPx >= 0) continue;
    int x = OTA_X + 4 + i * (OTA_B + 2);
    if (now) G->fillRect(x, OTA_Y + 4, now, OTA_B, WORK);
    if (now < OTA_B) G->fillRect(x + now, OTA_Y + 4, OTA_B - now, OTA_B, CARD2);
  }
  otaPx = px;
}

static void otaFrame(uint8_t face, const char *title, uint16_t c) {
  notifyLcdView(false);
  uiScrollEnd();
  screen = SCR_OTA;
  otaPx = -1;
  G->fillScreen(BG);
  mascot(96, 18, 3, face);
  textC(120, 76, 2, c, title);
}

void uiUpdateBegin() {
  otaFrame(FACE_FOCUS, tr("Atualizando", "Updating", "Actualizando"), TEXT);
  const int h = OTA_B + 8;
  G->fillRect(OTA_X + 2, OTA_Y, OTA_W - 4, 2, MUTED);
  G->fillRect(OTA_X + 2, OTA_Y + h - 2, OTA_W - 4, 2, MUTED);
  G->fillRect(OTA_X, OTA_Y + 2, 2, h - 4, MUTED);
  G->fillRect(OTA_X + OTA_W - 2, OTA_Y + 2, 2, h - 4, MUTED);
  otaBar(0);
  textC(120, 100, 1, MUTED, tr("recebendo o firmware", "receiving the firmware", "recibiendo el firmware"));
  textC(120, 196, 2, SUN, tr("Não desligue", "Do not unplug", "No lo desconectes"));
  uiUpdateProgress(0, true);
}

void uiUpdateProgress(uint8_t pct, bool force) {
  if (screen != SCR_OTA || otaPx < 0) return;
  if (pct > 100) pct = 100;
  if (pct == otaPct && !force) return;
  otaPct = pct;
  otaBar(pct * OTA_N * OTA_B / 100);
  char b[6];
  snprintf_P(b, sizeof b, PSTR("%u%%"), pct);
  G->fillRect(60, 148, 120, 24, BG);
  textC(120, 148, 3, TEXT, b);
}

void uiUpdateDone() {
  if (screen != SCR_OTA || otaPx < 0) return;
  uiUpdateProgress(100);
  mascot(96, 18, 3, FACE_HAPPY, BG);
  G->fillRect(0, 72, 240, 40, BG);
  textC(120, 76, 2, SHORT, tr("Reiniciando", "Restarting", "Reiniciando"));
  textC(120, 100, 1, MUTED, tr("a versão nova já vai abrir", "the new version opens next", "la versión nueva ya abre"));
  textC(120, 220, 1, MUTED, tr("até o relógio voltar", "until the clock is back", "hasta que el reloj vuelva"));
}

void uiUpdateFail() {
  if (screen == SCR_OTA && otaPx < 0) return;  // a falha já está na tela
  otaFrame(FACE_RELAX, tr("Não atualizou", "Update failed", "No se actualizó"), WORK);
  textC(120, 112, 2, TEXT, tr("Nada mudou", "Nothing changed", "Nada cambió"));
  textC(120, 146, 1, MUTED, tr("O relógio segue na versão atual.", "The clock keeps its version.", "El reloj sigue en su versión."));
  textC(120, 160, 1, MUTED, tr("O motivo aparece no navegador.", "The reason is in the browser.", "El motivo sale en el navegador."));
  textC(120, 196, 2, SUN, tr("Tente de novo", "Try again", "Intenta de nuevo"));
}

void uiError(const char *msg) {
  notifyLcdView(false);
  uiScrollEnd();
  screen = SCR_ERROR;
  G->fillScreen(BG);
  textC(120, 112, 2, MUTED, msg);
}
