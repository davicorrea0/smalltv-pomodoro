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
    if (*p == 0xC3 && p[1] >= 0x80 && p[1] <= 0xBF) { p += 2; continue; }  // Latin-1: o Outfit mostra a letra base
    uint16_t ch = utf8ToCp437(p);
    if (!ch || ch >= 0x100) return true;
    if (ch > 0x7F && ch != 0x84 && ch != 0x94 && ch != 0x81 && ch != 0x8E &&
        ch != 0x99 && ch != 0x9A && ch != 0xE1) return true;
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

// Tempo em pixel art (pixels de 2x2), centrado em (cx, cy), numa área de ~40 x 36. Com step > 0 anima em
// passos de pixel art (2 px; ideia do fork FPV-dB/WeatherClock, GPL-3.0): o sol sobe e desce, a nuvem vai e
// vem, gotas e flocos caem, a neblina desliza e o raio pisca. Tudo dentro de cy - 22 a cy + 24.
static void pixelWeather(int cx, int cy, int c, uint32_t step = 0) {
  const bool rain = (c >= 51 && c <= 67) || (c >= 80 && c <= 82), snow = (c >= 71 && c <= 77) || c == 85 || c == 86;
  const bool storm = c >= 95, fog = c == 45 || c == 48;
  auto px = [](int x, int y, uint16_t col) { G->fillRect(x, y, 2, 2, col); };
  const int ph = step % 4;
  const int bob = !step ? 0 : ph == 1 ? -2 : ph == 3 ? 2 : 0;  // ida e volta de 2 px
  const int fall = step ? ph * 2 : 0;                            // 0, 2, 4, 6 px para baixo
  if (c == 0) {
    uiSprite(&SPR_SOL, cx - 16, cy - 16 + bob, 2);
    return;
  }
  if (c <= 2) {  // poucas nuvens: sol atrás, nuvem na frente
    uiSprite(&SPR_SOL, cx - 20, cy - 20, 2);
    uiSprite(&SPR_NUVEM, cx - 10 + bob, cy - 2, 2);
    return;
  }
  const UiSprite *cloud = rain || storm ? &SPR_NUVEM_CHUVA : &SPR_NUVEM;
  const int top = rain || snow || storm || fog ? cy - 16 : cy - 9;
  const int y0 = top + 20;
  if (rain || storm)  // gotas em diagonal, como na cena Tomate
    for (int i = 0; i < 4; i++) {
      if (storm && i == 2) continue;  // lugar do raio
      const int x = cx - 12 + i * 8, d = step ? (fall + i * 2) % 8 : 0;
      px(x - d / 2, y0 + d, RAIN);
      px(x - 2 - d / 2, y0 + 4 + d, RAIN);
      px(x - 4 - d / 2, y0 + 8 + d, RAIN);
    }
  if (snow)
    for (int i = 0; i < 3; i++) {
      const int d = step ? (fall + i * 2) % 8 : 0, w = d & 2 ? 2 : 0;
      px(cx - 10 + i * 10 + w, y0 + 1 + d, TEXT);
      px(cx - 5 + i * 10 - w, y0 + 8 + d, TEXT);
    }
  uiSprite(cloud, cx - 16 + (fog ? 0 : bob), top, 2);  // a nuvem por cima das gotas
  if (fog)
    for (int i = 0; i < 2; i++) G->fillRect(cx - 14 + i * 6 + (i ? -bob : bob), y0 + 2 + i * 6, 24, 2, DCLOUD);
  if (storm && (!step || ph < 2)) {  // raio em degraus de pixel (pisca)
    static const int8_t B[][2] = {{2, 0}, {1, 1}, {0, 2}, {1, 2}, {2, 2}, {1, 3}, {0, 4}};
    for (auto &b : B) G->fillRect(cx + 2 + b[0] * 3, y0 - 2 + b[1] * 3, 3, 3, SUN);
  }
}

// Faixa do ícone de um cartão (por dentro da borda), redesenhada fora da tela a cada passo da animação
static const int ICON_Y = CARD_Y + 28, ICON_H = 62, ANIM_MS = 200;
struct IconCtx { const UiState *s; int i; };
static void paintIcon(void *c) {
  const UiState &s = *((const IconCtx *)c)->s;
  const int i = ((const IconCtx *)c)->i, x = 6 + i * (CARD_W + CARD_GAP);
  G->fillRect(x + 1, ICON_Y, CARD_W - 2, ICON_H, CARD_BG);
  pixelWeather(x + CARD_W / 2, CARD_Y + 54, s.wx.d[i].code, s.ms / ANIM_MS + 1);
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
    pixelWeather(cx, y + 54, d.code, s.ms / ANIM_MS + 1);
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

// cidade: a maior altura (até 24 px) em que o nome cabe ao lado da hora
static void paintCity(void *c) {
  const char *t = (const char *)c;
  G->fillRect(0, 2, 160, 30, BG);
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
  snprintf(t, sizeof t, "%.23s", s.city && s.city[0] ? s.city : tr("Previsao", "Forecast", "Pronostico"));
  if (changed(cB, t)) uiPaint(full, 0, 2, 160, 30, paintCity, t);
  char hm[8] = "--:--";
  if (s.timeOk) snprintf(hm, sizeof hm, "%d:%02d", displayHour(s), s.now.tm_min);
  if (changed(cC, hm)) uiPaint(full, 160, 2, 80, 30, paintTime, hm);
  // cartões: só quando o clima muda, o dia vira ou o clima liga/desliga
  char key[24];
  snprintf(key, sizeof key, "%u %d %d %d", (unsigned)s.wx.version, s.weatherOn, s.wx.ok, s.timeOk ? s.now.tm_wday : -1);
  if (!changed(cA, key) && !full) {
    if (s.weatherOn && s.wx.ok && s.wx.nd && wxAnimTick(s.ms, ANIM_MS))
      for (int i = 0; i < 4 && i < s.wx.nd; i++) {
        IconCtx k = {&s, i};
        uiOffscreen(6 + i * (CARD_W + CARD_GAP) + 1, ICON_Y, CARD_W - 2, ICON_H, paintIcon, &k);  // sem memória: pula
      }
    return;
  }
  if (!(s.weatherOn && s.wx.ok && s.wx.nd)) {
    G->fillRect(0, CARD_Y, 240, CARD_H, BG);
    otxC(120, 104, 20, MUTED, !s.weatherOn ? tr("Clima desligado", "Weather off", "Clima apagado")
                              : s.wx.fail  ? tr("Clima indisponivel", "Weather unavailable", "Clima no disponible")
                                           : tr("Buscando clima", "Fetching weather", "Buscando clima"), BG);
    if (!s.weatherOn) otxC(120, 132, 14, MUTED, tr("defina a cidade no painel", "set the city in the panel", "elige la ciudad en el panel"), BG);
    else if (s.wx.fail) otxC(120, 132, 14, MUTED, tr("tentando de novo", "retrying", "reintentando"), BG);
    return;
  }
  uiPaint(full, 0, CARD_Y, 240, CARD_H, paintCards, (void *)&s);
}
