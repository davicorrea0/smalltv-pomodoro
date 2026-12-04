// Mostrador Previsão: hoje e os próximos dias, com ícone, chance de chuva e uma barra de
// mínima a máxima na mesma escala para todos os dias (dá para comparar de relance).
// Registrado em faces_list.h; usa o kit de desenho de ui_kit.h.
#include "ui_kit.h"
#include "assets.h"

static const int ROW_Y = 46, ROW_H = 38;     // primeira linha e altura de cada dia
static const int BAR_X = 156, BAR_W = 44;    // barra de temperatura
// coluna dos ícones (x 72-99, entre o nome do dia e a chance de chuva), redesenhada fora da tela a cada passo
// da animação; o nome do dia e as linhas entre os dias vão por cima, recortados pela faixa
static const int ICON_X = 72, ICON_W = 28;

// cor da temperatura: azul no frio, verde ameno, amarelo quente, vermelho no calor
static uint16_t tempColor(int t) {
  if (t <= 8) return RAIN;
  if (t <= 18) return mix(RAIN, SHORT, (t - 8) / 10.0f);
  if (t <= 26) return mix(SHORT, SUN, (t - 18) / 8.0f);
  if (t <= 34) return mix(SUN, WORK, (t - 26) / 8.0f);
  return WORK;
}

// Ícone do dia em pixel art de 24 x 24 (1x, sprites em assets/clima_*.txt), na caixa (x, y). step anda a cada
// 150 ms e já vem defasado por linha, para as cinco linhas não se mexerem juntas. Movimentos de 1 px: os raios
// do sol respiram, a nuvem desliza, gotas e flocos caem em ciclo e o raio aparece raramente. Tudo fica dentro
// de x - 1 a x + 23 e de y a y + 23. WX_STILL = quadro fixo (não animar): sol com raios, nuvem centrada, gotas e
// flocos espalhados e o raio aceso.
static void dayIcon(int x, int y, int c, uint16_t step) {
  const bool still = step == WX_STILL;
  if (still) step = 0;
  const bool rain = (c >= 51 && c <= 67) || (c >= 80 && c <= 82), snow = (c >= 71 && c <= 77) || c == 85 || c == 86;
  const bool storm = c >= 95, fog = c == 45 || c == 48, drizzle = c >= 51 && c <= 57;
  static const int8_t DRIFT[8] PROGMEM = {0, 0, 1, 1, 0, 0, -1, -1};  // nuvem: 1 px para cada lado, devagar
  const int dx = still ? 0 : (int8_t)pgm_read_byte(&DRIFT[step / 4 % 8]);
  const uint8_t sunF = still ? 0 : step / 2 % 4;
  if (c == 0) {
    uiSprite(&SPR_CLIMA_SOL, x, y, 1, sunF);
    return;
  }
  if (c <= 2) {  // poucas nuvens: sol atrás, nuvem na frente
    uiSprite(&SPR_CLIMA_SOL_P, x, y, 1, sunF);
    uiSprite(&SPR_CLIMA_NUVEM, x + 3 + dx, y + 12, 1);
    return;
  }
  if (fog) {  // nuvem clara e três faixas de neblina indo e vindo, cada uma no seu tempo
    uiSprite(&SPR_CLIMA_NUVEM, x + 2, y + 1, 1);
    for (int k = 0; k < 3; k++) {
      const int o = still ? 0 : (int8_t)pgm_read_byte(&DRIFT[(step / 3 + k * 3) % 8]) * (k == 1 ? -2 : 2);
      const int bx = x + 1 + k * 2 + o, w = 20 - k * 3;
      G->drawFastHLine(bx + 1, y + 14 + k * 4, w - 2, CLOUD);
      G->drawFastHLine(bx, y + 15 + k * 4, w, DCLOUD);
    }
    return;
  }
  if (!rain && !snow && !storm) {  // nublado: nuvem carregada atrás, clara na frente, deslizando ao contrário
    uiSprite(&SPR_CLIMA_NUVEM_ESCURA, x + 4 - dx, y + 3, 1);
    uiSprite(&SPR_CLIMA_NUVEM, x + dx, y + 10, 1);
    return;
  }
  // chuva, garoa, neve e tempestade: gotas ou flocos nascem sob a nuvem e caem 10 px em ciclo
  const int top = y + 9;
  if (rain || storm) {
    const int n = drizzle ? 3 : 4;
    for (int k = 0; k < n; k++) {
      const int col = x + 4 + k * (drizzle ? 6 : 5), fall = (step + k * 3) % 10;
      const int len = drizzle ? 2 : 3, yy = top + fall;
      if (storm && k == 2) continue;  // lugar do raio
      G->drawFastVLine(col - fall / 3, yy, len, RAIN);
      G->drawPixel(col - fall / 3, yy + len, uiRgb(170, 214, 255));  // ponta mais clara
    }
  }
  if (snow)
    for (int k = 0; k < 3; k++) {
      const int fall = (step / 2 + k * 4) % 11, fx = x + 5 + k * 6 + (((step / 4 + k) & 2) ? 1 : 0), fy = top + 1 + fall;
      G->drawFastHLine(fx - 1, fy, 3, TEXT);
      G->drawFastVLine(fx, fy - 1, 3, TEXT);
    }
  uiSprite(snow ? &SPR_CLIMA_NUVEM : &SPR_CLIMA_NUVEM_ESCURA, x + 2 + dx, y, 1);
  if (storm && (still || step % 24 < 3)) uiSprite(&SPR_CLIMA_RAIO, x + 12, y + 13, 1);  // ~0,45 s a cada 3,6 s
}

// passo da animação: 150 ms, defasado por linha
static uint16_t iconStep(const UiState &s, int i) { return uiAnimPaused ? WX_STILL : (uint16_t)(s.ms / 150 + i * 7); }

static void paintDays(void *c) {
  const UiState &s = *(const UiState *)c;
  G->fillRect(0, ROW_Y - 4, 240, 240 - ROW_Y + 4, BG);
  int lo = 99, hi = -99;
  for (int i = 0; i < s.wx.nd; i++) {
    if (s.wx.d[i].tmin < lo) lo = s.wx.d[i].tmin;
    if (s.wx.d[i].tmax > hi) hi = s.wx.d[i].tmax;
  }
  if (hi <= lo) hi = lo + 1;
  auto bx = [&](int t) { return BAR_X + (t - lo) * (BAR_W - 1) / (hi - lo); };
  for (int i = 0; i < s.wx.nd; i++) {
    const UiDay &d = s.wx.d[i];
    const int y = ROW_Y + i * ROW_H, cy = y + ROW_H / 2 - 1;
    if (i) G->drawFastHLine(10, y - 1, 220, CARD);
    const char *name = i ? WD[(s.now.tm_wday + i) % 7] : tr("HOJE", "TODAY", "HOY");
    text(10, cy - 7, 2, i ? TEXT : s.accent, name);
    dayIcon(ICON_X + 1, cy - 12, d.code, iconStep(s, i));
    if (d.rain != 255 && d.rain >= 10) {
      char r[6];
      snprintf(r, sizeof r, "%d%%", d.rain);
      text(100, cy - 3, 1, RAIN, r);
    }
    char a[6], b[6];
    snprintf(a, sizeof a, "%d", d.tmin);
    snprintf(b, sizeof b, "%d", d.tmax);
    textR(BAR_X - 6, cy - 7, 2, MUTED, a);
    text(BAR_X + BAR_W + 6, cy - 7, 2, TEXT, b);
    // trilho e o trecho do dia, colorido pela temperatura de cada ponto
    G->fillRoundRect(BAR_X, cy - 2, BAR_W, 5, 2, CARD2);
    int x0 = bx(d.tmin), x1 = bx(d.tmax);
    for (int x = x0; x <= x1; x++) G->drawFastVLine(x, cy - 2, 5, tempColor(lo + (x - BAR_X) * (hi - lo) / (BAR_W - 1)));
    if (x1 > x0) {
      G->drawPixel(x0, cy - 2, CARD2);
      G->drawPixel(x0, cy + 2, CARD2);
      G->drawPixel(x1, cy - 2, CARD2);
      G->drawPixel(x1, cy + 2, CARD2);
    }
    // hoje: um ponto na temperatura de agora
    if (!i) {
      int t = (int)lroundf(s.wx.t);
      t = t < lo ? lo : t > hi ? hi : t;
      G->fillCircle(bx(t), cy, 3, TEXT);
      G->drawCircle(bx(t), cy, 4, BG);
    }
  }
}

static void paintIcons(void *c) {
  const UiState &s = *(const UiState *)c;
  G->fillRect(ICON_X, ROW_Y, ICON_W, s.wx.nd * ROW_H - 1, BG);
  for (int i = 0; i < s.wx.nd; i++) {
    const int y = ROW_Y + i * ROW_H, cy = y + ROW_H / 2 - 1;
    if (i) G->drawFastHLine(ICON_X, y - 1, ICON_W, CARD);
    text(10, cy - 7, 2, i ? TEXT : s.accent, i ? WD[(s.now.tm_wday + i) % 7] : tr("HOJE", "TODAY", "HOY"));
    dayIcon(ICON_X + 1, cy - 12, s.wx.d[i].code, iconStep(s, i));
  }
}

void themeForecast(const UiState &s, bool full) {
  char hm[8] = "--:--";
  if (s.timeOk) snprintf(hm, sizeof hm, "%02d:%02d", displayHour(s), s.now.tm_min);
  char l[24];
  dateLabel(s, l, sizeof l);
  if (changed(cStatL, l)) {
    G->fillRect(0, 4, 140, 10, BG);
    text(10, 7, 1, MUTED, l);
  }
  if (changed(cC, hm)) {
    G->fillRect(150, 0, 90, 22, BG);
    textR(230, 4, 2, s.accent, hm);
  }
  // título: cidade (ou "Previsão") e as colunas
  char t[28];
  snprintf(t, sizeof t, "%.20s", s.city && s.city[0] ? s.city : tr("Previsao", "Forecast", "Pronostico"));
  if (changed(cB, t)) {
    G->fillRect(0, 26, 240, 12, BG);
    text(10, 28, 1, TEXT, t);
    textR(BAR_X - 6, 28, 1, MUTED, tr("MIN", "LOW", "MIN"));
    text(BAR_X + BAR_W + 6, 28, 1, MUTED, tr("MAX", "HIGH", "MAX"));
  }
  // dias: só quando o clima muda, o dia vira ou o clima liga/desliga
  char key[24];
  snprintf(key, sizeof key, "%u %d %d %d", (unsigned)s.wx.version, s.weatherOn, s.wx.ok, s.timeOk ? s.now.tm_wday : -1);
  if (!changed(cA, key) && !full) {
    if (s.weatherOn && s.wx.ok && s.wx.nd && wxAnimTick(s.ms, 150))
      uiOffscreen(ICON_X, ROW_Y, ICON_W, s.wx.nd * ROW_H - 1, paintIcons, (void *)&s);  // sem memória: pula o passo
    return;
  }
  if (!(s.weatherOn && s.wx.ok && s.wx.nd)) {
    G->fillRect(0, ROW_Y - 4, 240, 240 - ROW_Y + 4, BG);
    const char *m = !s.weatherOn ? tr("Clima desligado", "Weather off", "Clima apagado")
                    : s.wx.fail  ? tr("Clima indisponivel", "Weather unavailable", "Clima no disponible")
                                 : tr("Buscando clima", "Fetching weather", "Buscando clima");
    textC(120, 112, textW(m, 2) <= 236 ? 2 : 1, MUTED, m);
    if (!s.weatherOn) textC(120, 140, 1, MUTED, tr("defina a cidade no painel", "set the city in the panel", "elige la ciudad en el panel"));
    else if (s.wx.fail) textC(120, 140, 1, MUTED, tr("tentando de novo", "retrying", "reintentando"));
    return;
  }
  uiPaint(full, 0, ROW_Y - 4, 240, 240 - ROW_Y + 4, paintDays, (void *)&s);
}
