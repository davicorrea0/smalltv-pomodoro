// Mostrador Previsão em cartões: cidade e hora em cima e quatro cartões (hoje e os próximos 3 dias)
// com ícone, máxima grande, mínima e chance de chuva. Todo o texto na fonte vetorial Outfit
// (suavizada) e o tempo nos sprites em pixel art da cena Tomate (sol, nuvem, nuvem de chuva).
// Registrado em faces_list.h; usa o kit de desenho de ui_kit.h.
#include "ui_kit.h"
#include "assets.h"
#include "utf8_pixel.h"

static const int CARD_Y = 34, CARD_W = 54, CARD_H = 200, CARD_GAP = 4;
static const uint16_t CARD_BG = uiRgb(24, 24, 28), CARD_LINE = uiRgb(48, 48, 54);

static bool otxNeedsPixel(const char *s) {
  for (const unsigned char *p = (const unsigned char *)s; *p;) {
    if (*p < 0x80) { p++; continue; }
    if (*p == 0xC3 && p[1] >= 0x80 && p[1] <= 0xBF) { p += 2; continue; }  // Latin-1: o Outfit desenha a letra base com o sinal
    uint16_t ch = utf8ToCp437(p);
    if (ch >= UTF8_LAT + 22 && ch <= UTF8_LAT + 24) continue;  // A, O, U com trema combinante: o Outfit tem a letra
    if (!ch || ch >= 0x100) return true;
    if (ch > 0x7F && ch != 0x84 && ch != 0x94 && ch != 0x81 && ch != 0xE1) return true;
  }
  return false;
}

// texto Outfit centralizado em cx (h = altura da linha, com as descendentes)
static void otxC(int cx, int y, int h, uint16_t c, const char *s, uint16_t bg) {
  if (otxNeedsPixel(s)) {
    int sz = textW(s, 2) <= 220 ? 2 : 1;
    int w = textW(s, sz);
    G->fillRect(cx - w / 2, y, w, h, bg);
    textC(cx, y + (h - 8 * sz) / 2, sz, c, s);
    return;
  }
  vecText(VF_OUTFIT_TXT, cx - vecWidth(VF_OUTFIT_TXT, s, h) / 2, y, h, s, c, bg);
}

// Temperatura centralizada em cx: sinal de menos e grau desenhados (a fonte dos números só tem dígitos)
static void cardTemp(int cx, int y, int h, int v, uint16_t fg) {
  if (v >= 100) {  // °F em dia quente: três dígitos menores para caber no cartão, na mesma linha de base
    y += h * 3 / 10;
    h = h * 7 / 10;
  }
  char d[4];
  snprintf(d, sizeof d, "%d", v < 0 ? -v : v);
  const int minus = v < 0 ? h * 3 / 8 : 0, r = h > 20 ? 3 : 2;
  const int w = minus + vecWidth(VF_OUTFIT, d, h) + 2 * r + 2;
  int x = cx - w / 2;
  if (minus) G->fillRect(x, y + h / 2 - 1, minus - 2, h > 20 ? 3 : 2, fg);
  vecText(VF_OUTFIT, x + minus, y, h, d, fg, CARD_BG);
  int dx = x + w - r - 1, dy = y + h / 8 + r;
  G->drawCircle(dx, dy, r, fg);
  if (h > 20) G->drawCircle(dx, dy, r - 1, fg);
}

// gota de chuva: bico em cima, fundo redondo
static void drop(int x, int y, uint16_t c) {
  G->fillCircle(x, y + 4, 3, c);
  G->fillTriangle(x - 3, y + 3, x + 3, y + 3, x, y - 2, c);
}

// Ícone do dia em pixel art 2x (wxPixIcon): grade de 24 x 24 (48 x 48 px) centrada no cartão, logo abaixo do nome.
// Só essa caixa é redesenhada, fora da tela, a cada passo de 150 ms; cada cartão defasado, para não andarem juntos.
static const int IC_DY = 30, IC_W = 52, IC_H = 48;
static int iconGx(int i) { return 6 + i * (CARD_W + CARD_GAP) + CARD_W / 2 - 23; }
static uint16_t iconStep(const UiState &s, int i) { return uiAnimPaused ? WX_STILL : (uint16_t)(s.ms / 150 + i * 7); }

struct CardIcon { const UiState *s; int i; };
static void paintCardIcon(void *c) {
  const CardIcon &k = *(const CardIcon *)c;
  G->fillRect(iconGx(k.i) - 2, CARD_Y + IC_DY, IC_W, IC_H, CARD_BG);
  wxPixIcon(iconGx(k.i), CARD_Y + IC_DY, 2, k.s->wx.d[k.i].code, true, iconStep(*k.s, k.i));
}

static void paintCards(void *c) {
  const UiState &s = *(const UiState *)c;
  G->fillRect(0, CARD_Y, 240, CARD_H, BG);
  for (int i = 0; i < 4 && i < s.wx.nd; i++) {
    const UiDay &d = s.wx.d[i];
    const int x = 6 + i * (CARD_W + CARD_GAP), cx = x + CARD_W / 2, y = CARD_Y;
    G->fillRoundRect(x, y, CARD_W, CARD_H, 10, CARD_BG);
    G->drawRoundRect(x, y, CARD_W, CARD_H, 10, CARD_LINE);
    otxC(cx, y + 8, 15, i ? MUTED : RAIN, i ? WD[(s.now.tm_wday + i) % 7] : tr("HOJE", "TODAY", "HOY"), CARD_BG);
    wxPixIcon(iconGx(i), y + IC_DY, 2, d.code, true, iconStep(s, i));
    cardTemp(cx, y + 96, 24, d.tmax, TEXT);
    cardTemp(cx, y + 132, 15, d.tmin, MUTED);
    if (d.rain != 255 && d.rain >= 10) {
      char r[6];
      snprintf(r, sizeof r, "%d%%", d.rain);
      const int h = 14, w = 9 + vecWidth(VF_OUTFIT_TXT, r, h), rx = cx - w / 2;
      drop(rx + 3, y + 170, RAIN);
      vecText(VF_OUTFIT_TXT, rx + 9, y + 167, h, r, RAIN, CARD_BG);
    }
  }
}

// cidade: a maior altura (até 24 px) em que o nome cabe ao lado da hora. A faixa começa no topo da tela porque o
// sinal de uma maiúscula (Évora, Île) sobe até 5 px acima do texto.
static void paintCity(void *c) {
  const char *t = (const char *)c;
  G->fillRect(0, 0, 160, 32, BG);
  int h = 24;
  while (h > 12 && vecWidth(VF_OUTFIT_TXT, t, h) > 150) h--;
  vecText(VF_OUTFIT_TXT, 8, 6 + (24 - h) / 2, h, t, TEXT, BG);
}
static void paintTime(void *c) {
  const char *hm = (const char *)c;
  G->fillRect(160, 2, 80, 30, BG);
  vecText(VF_OUTFIT, 232 - vecWidth(VF_OUTFIT, hm, 18), 9, 18, hm, MUTED, BG);
}

void themeForecastCards(const UiState &s, bool full) {
  char t[24];
  snprintf(t, sizeof t, "%.23s", s.city && s.city[0] ? s.city : tr("Previsão", "Forecast", "Pronóstico"));
  if (changed(cB, t)) uiPaint(full, 0, 0, 160, 32, paintCity, t);
  char hm[8] = "--:--";
  if (s.timeOk) snprintf(hm, sizeof hm, "%d:%02d", displayHour(s), s.now.tm_min);
  if (changed(cC, hm)) uiPaint(full, 160, 2, 80, 30, paintTime, hm);
  // cartões: só quando o clima muda, o dia vira ou o clima liga/desliga
  char key[24];
  snprintf(key, sizeof key, "%u %d %d %d", (unsigned)s.wx.version, s.weatherOn, s.wx.ok, s.timeOk ? s.now.tm_wday : -1);
  if (!changed(cA, key) && !full) {
    if (s.weatherOn && s.wx.ok && s.wx.nd && wxAnimTick(s.ms, 150))
      for (int i = 0; i < 4 && i < s.wx.nd; i++) {
        CardIcon k = {&s, i};
        if (!uiOffscreen(iconGx(i) - 2, CARD_Y + IC_DY, IC_W, IC_H, paintCardIcon, &k)) break;  // sem memória: pula o passo
      }
    return;
  }
  if (!(s.weatherOn && s.wx.ok && s.wx.nd)) {
    G->fillRect(0, CARD_Y, 240, CARD_H, BG);
    otxC(120, 104, 20, MUTED, !s.weatherOn ? tr("Clima desligado", "Weather off", "Clima apagado")
                              : s.wx.fail  ? tr("Clima indisponível", "Weather unavailable", "Clima no disponible")
                                           : tr("Buscando clima", "Fetching weather", "Buscando clima"), BG);
    if (!s.weatherOn) otxC(120, 132, 14, MUTED, tr("defina a cidade no painel", "set the city in the panel", "elige la ciudad en el panel"), BG);
    else if (s.wx.fail) otxC(120, 132, 14, MUTED, tr("tentando de novo", "retrying", "reintentando"), BG);
    return;
  }
  uiPaint(full, 0, CARD_Y, 240, CARD_H, paintCards, (void *)&s);
}
