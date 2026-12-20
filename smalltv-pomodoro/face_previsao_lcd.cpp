// Mostrador Previsão LCD: a previsão de 4 dias no visor do LCD retrô, com dígitos DSEG7 (segmentos
// apagados à mostra), pictogramas monocromáticos de relógio de pulso e o dia de hoje invertido.
// Registrado em faces_list.h; usa o kit de desenho de ui_kit.h.
#include "ui_kit.h"
#include "utf8_pixel.h"

// mesmas cores do LCD retrô (face_lcd.cpp)
static const uint16_t LCD_BG = uiRgb(166, 180, 140), LCD_ON = uiRgb(18, 24, 16), LCD_GHOST = uiRgb(161, 175, 136);
static const int ROW_Y = 66, ROW_H = 36, PIC_X = 62;

// Pictogramas de 14 x 10 (desenhados com pixels de 2 x 2), como os segmentos fixos de um LCD de verdade:
// '.' apagado, '#' sempre aceso, '1' a '6' = em quais das três fases da animação o segmento acende (bit 0 = fase 0).
// A fase 0 é o quadro fixo (animação desligada) e já se lê sozinha: sol com raios, gotas, raio aceso.
// Sol: raios retos e diagonais respiram; nublado: a nuvem de trás vai e volta; chuva: as gotas descem;
// neve: os flocos giram; neblina: as faixas deslizam.
static const char PIC[7][10][15] PROGMEM = {
  {"..6...55...6..", "...#......#...", ".....####.....", "....######....", "5#..######..#5",  // sol
   "5#..######..#5", "....######....", ".....####.....", "...#......#...", "..6...55...6.."},
  {".6..5..6......", "...###........", "5.#####.......", "5.#####.####..", "...###.######.",  // poucas
   "......########", "....##########", "...###########", "....#########.", ".............."},
  {".......1###6..", "......1#####6.", ".....1#######6", "..............", "....####......",  // nublado
   "..########....", ".##########...", "############..", ".##########...", ".............."},
  {".....####.....", "...########...", "..##########..", ".############.", "..##########..",  // chuva
   "..............", "....1...1...1.", "...3...3...3..", "..6...6...6...", ".4...4...4...."},
  {".....####.....", "...########...", "..##########..", ".############.", "..##########..",  // tempestade
   ".......##.....", "...1...#....1.", "..3...##...3..", ".6...##...6...", "4.....#..4...."},
  {".....####.....", "...########...", "..##########..", ".############.", "..##########..",  // neve
   "..............", "..252.....252.", "..5#5.252.5#5.", "..252.5#5.252.", "......252....."},
  {"..............", "13#########64.", "..............", ".46#######31..", "..............",  // neblina
   "13#########64.", "..............", ".46#######31..", "..............", "13#########64."},
};

static int picFor(int c) {
  if (c == 0) return 0;
  if (c <= 2) return 1;
  if (c == 45 || c == 48) return 6;
  if (c >= 95) return 4;
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return 5;
  if ((c >= 51 && c <= 67) || (c >= 80 && c <= 82)) return 3;
  return 2;
}

// pictograma na fase ph (0 a 2): acesos em LCD_ON e apagados em fantasma, como os ícones fixos de um LCD real.
// Cada célula recebe a cor final: dá para redesenhar direto na tela, sem piscar.
static void picto(int x, int y, int p, uint8_t ph) {
  for (int r = 0; r < 10; r++)
    for (int c = 0; c < 14; c++) {
      const char k = pgm_read_byte(&PIC[p][r][c]);
      const bool on = k == '#' || (k >= '1' && k <= '7' && ((k - '0') >> ph & 1));
      G->fillRect(x + c * 2, y + r * 2, 2, 2, on ? LCD_ON : LCD_GHOST);
    }
}
// fase da animação: muda a cada 400 ms (cada segmento acende e apaga no máximo uma vez a cada 1,2 s)
static uint8_t picPhase(const UiState &s) { return uiAnimPaused ? 0 : s.ms / 400 % 3; }

// número de 2 dígitos em DSEG7 e grau; negativo leva o "-" na casa da dezena, como num LCD real
// (vai até -9). y = topo, h = altura
static void dsegTemp(int x, int y, int h, int v) {
  if (v < -9) v = -9;
  if (v > 199) v = 199;
  if (v >= 100) {  // °F em dia quente: o "1" das centenas e dígitos 3/4 menores, um pouco à esquerda
    y += h / 4;    // mesma linha de base
    h = h * 3 / 4;
    x -= h / 3;
  }
  const int w = h * 618 / 1000, gap = h / 8 + 1;
  if (v >= 100) {
    dsegDigit(x, y, h, 1, LCD_ON, LCD_GHOST);
    x += w + gap;
    v -= 100;
    dsegDigit(x, y, h, v / 10, LCD_ON, LCD_GHOST);  // 104: o zero do meio aparece
  } else
    dsegDigit(x, y, h, v < 0 ? 10 : v >= 10 ? v / 10 : -1, LCD_ON, LCD_GHOST);
  dsegDigit(x + w + gap, y, h, (v < 0 ? -v : v) % 10, LCD_ON, LCD_GHOST);
  int dx = x + 2 * w + gap + 4, r = h > 20 ? 3 : 2;
  G->drawCircle(dx, y + r, r, LCD_ON);
}

static void paintRows(void *c) {
  const UiState &s = *(const UiState *)c;
  G->fillRect(14, ROW_Y - 4, 212, 4 * ROW_H + 2, LCD_BG);
  for (int i = 0; i < 4 && i < s.wx.nd; i++) {
    const UiDay &d = s.wx.d[i];
    const int y = ROW_Y + i * ROW_H, cy = y + ROW_H / 2 - 2;
    const char *name = WD[(s.now.tm_wday + i) % 7];
    if (!i) {  // hoje: o nome em negativo, como o dia marcado num relógio de pulso
      const int acima = textSinalAcima(name) ? UTF8_SINAL_ACIMA * 2 : 0;  // SÁB: a tarja sobe com o sinal
      G->fillRect(16, cy - 10 - acima, 40, 20 + acima, LCD_ON);
      textC(36, cy - 7, 2, LCD_BG, name);
    } else textC(36, cy - 7, 2, LCD_ON, name);
    picto(PIC_X, cy - 10, picFor(d.code), picPhase(s));
    dsegTemp(104, cy - 12, 24, d.tmax);
    dsegTemp(152, cy - 6, 14, d.tmin);
    if (d.rain != 255) {
      char r[6];
      snprintf(r, sizeof r, "%d%%", d.rain);
      G->fillCircle(186, cy + 2, 2, LCD_ON);
      G->fillTriangle(184, cy + 1, 188, cy + 1, 186, cy - 3, LCD_ON);
      text(192, cy - 3, 1, d.rain >= 10 ? LCD_ON : uiRgb(110, 122, 94), r);
    }
    if (i < 3) G->drawFastHLine(18, y + ROW_H - 2, 204, uiRgb(140, 154, 116));
  }
}

const char *lcdLabel(uint8_t kind) {
  if (kind == 2) return "TOMATE   WORLD   CHRONO";
  if (kind == 3) return "TOMATE   CITY   CHRONO";
  return kind ? tr("TOMATE   PREVISÃO   4 DIAS", "TOMATE   FORECAST   4 DAYS", "TOMATE   PRONÓSTICO   4 DÍAS") : "TOMATE   ALARM   CHRONO";
}

void themeForecastLcd(const UiState &s, bool full) {
  if (full) {
    textC(120, 9, 1, uiRgb(170, 170, 182), lcdLabel(1));
    G->fillRoundRect(8, 24, 224, 186, 14, LCD_BG);
    G->drawFastHLine(22, 25, 196, uiRgb(140, 154, 116));  // sombra interna
    G->drawFastHLine(22, 26, 196, uiRgb(152, 165, 128));
    textC(119, 216, 1, uiRgb(170, 170, 182), "MAX");
    textC(161, 216, 1, uiRgb(170, 170, 182), "MIN");
  }
  // linha de cima: cidade e hora em DSEG7 (segmentos fantasma: troca sem apagar)
  char t[24];
  snprintf(t, sizeof t, "%.13s", s.city && s.city[0] ? s.city : tr("PREVISÃO", "FORECAST", "PRONÓSTICO"));
  for (char *p = t; *p; p++)
    if (*p >= 'a' && *p <= 'z') *p -= 32;
  if (changed(cB, t)) {
    G->fillRect(16, 34, 132, 16, LCD_BG);
    text(20, 38, 1, LCD_ON, t);
  }
  int v[4] = {-1, -1, -1, -1};
  if (s.timeOk) {
    int h = displayHour(s);
    v[0] = h >= 10 ? h / 10 : -1; v[1] = h % 10; v[2] = s.now.tm_min / 10; v[3] = s.now.tm_min % 10;
  }
  const int X[4] = {144, 161, 186, 203};  // dígitos de 22 px (13,6 de largura); dois-pontos em x=181
  for (int i = 0; i < 4; i++)
    if (full || lastDig[i] != v[i]) {
      dsegDigit(X[i], 32, 22, v[i], LCD_ON, LCD_GHOST);
      lastDig[i] = v[i];
    }
  if (full) {
    G->fillRect(181, 37, 2, 2, LCD_ON);
    G->fillRect(181, 46, 2, 2, LCD_ON);
    G->drawFastHLine(18, 58, 204, LCD_ON);
  }
  char key[24];
  snprintf(key, sizeof key, "%u %d %d %d", (unsigned)s.wx.version, s.weatherOn, s.wx.ok, s.timeOk ? s.now.tm_wday : -1);
  if (!changed(cA, key) && !full) {
    if (s.weatherOn && s.wx.ok && s.wx.nd && wxAnimTick(s.ms, 400))
      for (int i = 0; i < 4 && i < s.wx.nd; i++) picto(PIC_X, ROW_Y + i * ROW_H + ROW_H / 2 - 12, picFor(s.wx.d[i].code), picPhase(s));
    return;
  }
  if (!(s.weatherOn && s.wx.ok && s.wx.nd)) {
    G->fillRect(14, ROW_Y - 4, 212, 4 * ROW_H + 2, LCD_BG);
    textC(120, 120, 2, LCD_ON, !s.weatherOn ? tr("SEM CLIMA", "NO WEATHER", "SIN CLIMA")
                               : s.wx.fail  ? tr("INDISPONÍVEL", "UNAVAILABLE", "NO DISPONIBLE")
                                            : tr("BUSCANDO", "FETCHING", "BUSCANDO"));
    return;
  }
  uiPaint(full, 14, ROW_Y - 4, 212, 4 * ROW_H + 2, paintRows, (void *)&s);
}
