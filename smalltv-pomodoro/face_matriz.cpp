// Mostrador Matriz: dígitos em pixel art e cartões de clima e focos.
// Registrado em faces_list.h; usa o kit de desenho de ui_kit.h.
#include "ui_kit.h"
#include "assets.h"

// ---------- tema 0: MATRIZ ----------
static const TimeLayout TL_CLOCK PROGMEM = {{20, 66, 136, 182}, 30, 8, 116};

// Cartão do clima em (8, 112): ícone em pixel art 2x (wxPixIcon), grade de 24 x 24 com o canto em (IC_GX, IC_GY).
// Só a caixa do ícone é redesenhada, fora da tela, a cada passo de 150 ms da animação.
static const int WC_X = 8, WC_Y = 112, IC_GX = WC_X + 54 - 23, IC_GY = WC_Y + 20, IC_X = IC_GX - 2, IC_W = 52, IC_H = 48;
static uint16_t iconStep(const UiState &s) { return uiAnimPaused ? WX_STILL : (uint16_t)(s.ms / 150); }
static void paintIcon(void *c) {
  const UiState &s = *(const UiState *)c;
  G->fillRect(IC_X, IC_GY, IC_W, IC_H, CARD);
  wxPixIcon(IC_GX, IC_GY, 2, s.wx.code, s.wx.day, iconStep(s));
}

static void weatherCard(const UiState &s, int x, int y) {
  const int w = 108, h = 120, cx = x + w / 2;
  G->fillRoundRect(x, y, w, h, 12, CARD);
  char label[16];
  snprintf_P(label, sizeof label, PSTR("%.15s"), s.city && s.city[0] ? s.city : tr("CLIMA", "WEATHER", "CLIMA"));
  text(x + 12, y + 10, 1, MUTED, label);
  if (s.weatherOn && s.wx.ok) {
    wxPixIcon(IC_GX, IC_GY, 2, s.wx.code, s.wx.day, iconStep(s));
    tempText(cx, y + 70, 3, TEXT, s.wx.t);
    char mm[20];
    snprintf_P(mm, sizeof mm, PSTR("%d / %d"), (int)lroundf(s.wx.tmin), (int)lroundf(s.wx.tmax));
    textC(cx, y + 102, 1, MUTED, mm);
  } else {
    textC(cx, y + 50, 3, DIM, "--");
    textC(cx, y + 92, 1, MUTED, !s.weatherOn ? tr("desligado", "off", "apagado")
                                : s.wx.fail  ? tr("indisponivel", "unavailable", "no disponible")
                                             : tr("buscando...", "loading...", "buscando..."));
  }
}

static void focusCard(const UiState &s, int x, int y) {
  const int w = 108, h = 120, cx = x + w / 2;
  G->fillRoundRect(x, y, w, h, 12, CARD);
  if (uiFocusHide) {  // chave dos focos desligada: cartão da umidade, no mesmo desenho
    text(x + 12, y + 10, 1, MUTED, tr("UMIDADE", "HUMIDITY", "HUMEDAD"));
    char hv[8];
    humText(s, hv, sizeof hv);
    const uint8_t sz = textW(hv, 5) <= w - 12 ? 5 : 4;
    textC(cx, y + 30 + (5 - sz) * 4, sz, s.weatherOn && s.wx.ok ? TEXT : DIM, hv);
    const int bx = x + 12, bw = w - 24, by = y + 92;
    G->fillRoundRect(bx, by, bw, 8, 4, CARD2);
    const int fill = s.weatherOn && s.wx.ok ? s.wx.hum * bw / 100 : 0;
    if (fill > 0) G->fillRoundRect(bx, by, fill < 8 ? 8 : fill, 8, 4, uiRgb(100, 210, 255));
    return;
  }
  text(x + 12, y + 10, 1, MUTED, tr("FOCOS HOJE", "FOCUS TODAY", "FOCOS HOY"));
  int goal = s.dailyGoal ? s.dailyGoal : 1;
  bool done = s.today >= goal;
  char n[8];
  snprintf_P(n, sizeof n, PSTR("%u"), s.today);
  if (done) {  // meta batida: o número vai para a esquerda e o tomate comemora ao lado
    textC(x + 36, y + 30, 5, TEXT, n);
    mascot(x + 68, y + 34, 2, FACE_CHEER);
  } else {
    mascot(x + w - 22, y + 6, 1, FACE_HAPPY);
    textC(cx, y + 30, 5, TEXT, n);
  }
  char g[20];
  snprintf(g, sizeof g, tr("meta %d", "goal %d", "meta %d"), goal);
  textC(cx, y + 76, 1, MUTED, g);
  const int bx = x + 12, bw = w - 24, by = y + 92;
  G->fillRoundRect(bx, by, bw, 8, 4, CARD2);
  int fill = (done ? goal : s.today) * bw / goal;
  if (fill > 0) G->fillRoundRect(bx, by, fill < 8 ? 8 : fill, 8, 4, done ? SHORT : WORK);
  if (done) textC(cx, y + 106, 1, SHORT, tr("meta batida!", "goal met!", "meta lograda!"));
  else {
    snprintf(g, sizeof g, tr("faltam %d", "%d to go", "faltan %d"), goal - s.today);
    textC(cx, y + 106, 1, MUTED, g);
  }
}

void themeMatrix(const UiState &s, bool full) {
  TimeLayout clock;
  memcpy_P(&clock, &TL_CLOCK, sizeof clock);
  statusBar(s, s.ip ? s.ip : "", BG);
  if (!s.timeOk) {
    drawTime4(clock, -1, -1, -1, -1, true, s.accent, BG);
  } else {
    int h = displayHour(s);
    drawTime4(clock, h / 10, h % 10, s.now.tm_min / 10, s.now.tm_min % 10, s.now.tm_sec % 2 == 0, s.accent, BG);
    // barra de segundos: anda um pouco a cada segundo e zera na virada do minuto
    int w = (s.now.tm_sec + 1) * 200 / 60;
    if (w < lastSecW || lastSecW < 0) {
      G->fillRect(20, 96, 200, 3, DIM);
      lastSecW = 0;
    }
    if (w > lastSecW) {
      G->fillRect(20 + lastSecW, 96, w - lastSecW, 3, s.accent);
      lastSecW = w;
    }
  }
  if (full || lastWx != s.wx.version || lastWxOn != (int)s.weatherOn) {
    weatherCard(s, WC_X, WC_Y);
    lastWx = s.wx.version;
    lastWxOn = s.weatherOn;
  } else if (s.weatherOn && s.wx.ok && wxAnimTick(s.ms, 150))
    uiOffscreen(IC_X, IC_GY, IC_W, IC_H, paintIcon, (void *)&s);  // sem memória: pula o passo
  static int fk = -(1 << 30);
  if (full || fk != focusKey(s)) {
    fk = focusKey(s);
    focusCard(s, 124, 112);
    lastToday = s.today;
    lastGoal = s.dailyGoal;
  }
}

