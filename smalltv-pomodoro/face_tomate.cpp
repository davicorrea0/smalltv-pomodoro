// Mostrador Tomate: cena em pixel art que muda com a hora e o clima.
// Registrado em faces_list.h; usa o kit de desenho de ui_kit.h.
#include "ui_kit.h"
#include "assets.h"

// ---------- tema 1: TOMATE (cena em pixel art) ----------
// Céu de 0 a GROUND_Y; chão (grama + terra) de GROUND_Y até o fim. Relógio grande no topo.
static const int GROUND_Y = 196;
struct Rgb { uint8_t r, g, b; };
static void skyColors(int hour, Rgb &top, Rgb &bot) {
  if (hour >= 6 && hour < 8) { top = {59, 74, 140}; bot = {244, 162, 97}; }        // amanhecer
  else if (hour >= 8 && hour < 17) { top = {46, 134, 222}; bot = {154, 208, 245}; } // dia
  else if (hour >= 17 && hour < 19) { top = {91, 58, 140}; bot = {242, 120, 92}; }  // entardecer
  else { top = {7, 11, 31}; bot = {27, 37, 80}; }                                   // noite
}
static bool isNight(int hour) { return hour >= 19 || hour < 6; }
static uint16_t skyAt(int y, int hour) {
  Rgb t, b;
  skyColors(hour, t, b);
  int band = y / 10;
  float f = band / (GROUND_Y / 10 - 1.0f);
  if (f > 1) f = 1;
  return uiRgb(t.r + (b.r - t.r) * f, t.g + (b.g - t.g) * f, t.b + (b.b - t.b) * f);
}
// Pinta o céu (faixas de 10 px) num retângulo, com estrelas se for noite.
static void skyRect(int x, int y, int w, int h, int hour) {
  for (int by = y; by < y + h;) {
    int end = (by / 10 + 1) * 10;
    if (end > y + h) end = y + h;
    G->fillRect(x, by, w, end - by, skyAt(by, hour));
    by = end;
  }
  if (isNight(hour))
    for (int i = 0; i < 28; i++) {
      int sx = (i * 97 + 13) % 240, sy = (i * 53 + 7) % (GROUND_Y - 30);
      if (sx >= x && sx < x + w && sy >= y && sy < y + h) {
        G->drawPixel(sx, sy, i % 3 ? uiRgb(200, 200, 230) : TEXT);
        if (i % 5 == 0 && sx + 1 < x + w) G->drawPixel(sx + 1, sy, uiRgb(150, 150, 190));
      }
    }
}

static bool isRain(const UiState &s) {
  int c = s.wx.code;
  return s.weatherOn && s.wx.ok && ((c >= 51 && c <= 67) || (c >= 80 && c <= 82) || c >= 95);
}
static bool isSnow(const UiState &s) {
  int c = s.wx.code;
  return s.weatherOn && s.wx.ok && ((c >= 71 && c <= 77) || c == 85 || c == 86);
}

// Expressão do tomate na cena: dorme à noite; de dia reage à chuva, à meta e à temperatura.
static uint8_t sceneFace(const UiState &s, bool night, bool rain, bool snow) {
  bool show = s.weatherOn && s.wx.ok;
  if (night) return FACE_SLEEP;
  if (rain || (show && s.wx.rainIn)) return FACE_UMBRELLA;  // chovendo ou chuva chegando: já abre o guarda-chuva
  if (s.dailyGoal && s.today >= s.dailyGoal) return FACE_CHEER;
  if (snow || (show && uiTempC(s, s.wx.t) <= 12)) return FACE_SCARF;
  if (show && uiTempC(s, s.wx.t) >= 30) return FACE_SHADES;
  return FACE_HAPPY;
}
static uint8_t tomatoFace(const UiState &s) {
  int hour = s.timeOk ? s.now.tm_hour : 12;
  return sceneFace(s, isNight(hour), isRain(s), isSnow(s));
}

// ---------- Tomatinho animado ----------
// Um sprite por estado (assets/tomate_anim_*.txt, gerado por sim/gerar_tomate_anim.py). O quadro 0 é o sprite
// parado canônico, no mesmo lugar de antes (88, 140 em escala 4); os outros só mudam o corpo por squash-and-stretch.
// Exceção: na chuva o tomate fica do tamanho normal segurando o guarda-chuva (o sprite parado tem um tomate menor).
// Cada passo da sequência é um byte: quadro (4 bits de baixo) e um deslocamento -8..7 (4 bits de cima, +8),
// em kx/ky pixels: o pulo da meta (ky = 4) e o tremor do frio (kx = 1).
#define P(q, d) (uint8_t)((((d) + 8) << 4) | (q))
static const uint8_t SEQ_DIA[] PROGMEM = {P(0, 0), P(0, 0), P(1, 0), P(1, 0), P(0, 0), P(0, 0), P(0, 0), P(1, 0),
                                          P(1, 0), P(0, 0), P(0, 0), P(3, 0), P(0, 0), P(0, 0), P(1, 0), P(1, 0),
                                          P(0, 0), P(0, 0), P(2, 0), P(0, 0), P(1, 0), P(1, 0), P(0, 0), P(0, 0)};
static const uint8_t SEQ_NOITE[] PROGMEM = {P(0, 0), P(0, 0), P(1, 0), P(1, 0)};
static const uint8_t SEQ_META[] PROGMEM = {P(0, 0), P(0, 0), P(0, 0), P(0, 0), P(0, 0), P(0, 0), P(0, 0), P(0, 0),
                                           P(0, 0), P(0, 0), P(0, 0), P(0, 0), P(0, 0), P(0, 0), P(0, 0), P(1, 0),
                                           P(1, 0), P(2, -2), P(2, -4), P(2, -5), P(2, -5), P(2, -4), P(2, -2), P(1, 0)};
static const uint8_t SEQ_CHUVA[] PROGMEM = {P(0, 0), P(1, 0), P(1, 0), P(0, 0), P(2, 0), P(2, 0), P(0, 0), P(1, 0),
                                            P(1, 0), P(0, 0), P(2, 0), P(2, 0), P(0, 0), P(3, 0), P(0, 0), P(0, 0)};
static const uint8_t SEQ_FRIO[] PROGMEM = {P(0, 0), P(0, 1), P(2, -1), P(2, 1), P(2, -1), P(0, 1), P(0, -1), P(0, 0),
                                           P(0, 0), P(0, 0), P(1, 0), P(1, 0), P(1, 0), P(0, 0), P(0, 0), P(0, 0),
                                           P(1, 0), P(1, 0), P(1, 0), P(0, 0), P(0, 0), P(0, 0), P(0, 0), P(0, 0)};
static const uint8_t SEQ_CALOR[] PROGMEM = {P(0, 0), P(0, 0), P(1, 0), P(1, 0), P(0, 0), P(0, 0), P(0, 0), P(2, 0),
                                            P(3, 0), P(0, 0), P(0, 0), P(1, 0), P(1, 0), P(0, 0), P(0, 0), P(0, 0)};
#undef P
struct TomAnim {
  const UiSprite *spr;
  const uint8_t *seq;
  uint8_t n, step10;  // passos; duração de cada passo em centésimos de segundo
  uint8_t x, y;       // canto da caixa do sprite na tela (escala 4)
  uint8_t kx, ky;     // pixels por unidade de deslocamento
};
static const TomAnim ANIM[] PROGMEM = {
    {&SPR_TOMATE_ANIM_DIA, SEQ_DIA, sizeof SEQ_DIA, 25, 84, 136, 0, 0},           // FACE_HAPPY
    {&SPR_TOMATE_ANIM_NOITE, SEQ_NOITE, sizeof SEQ_NOITE, 60, 84, 136, 0, 0},     // FACE_SLEEP
    {nullptr, nullptr, 0, 0, 0, 0, 0, 0},                                         // FACE_FOCUS (a cena não usa)
    {nullptr, nullptr, 0, 0, 0, 0, 0, 0},                                         // FACE_RELAX (a cena não usa)
    {&SPR_TOMATE_ANIM_META, SEQ_META, sizeof SEQ_META, 10, 80, 136, 0, 4},        // FACE_CHEER
    {&SPR_TOMATE_ANIM_CHUVA, SEQ_CHUVA, sizeof SEQ_CHUVA, 30, 80, 100, 0, 0},    // FACE_UMBRELLA (tamanho normal + guarda-chuva)
    {&SPR_TOMATE_ANIM_FRIO, SEQ_FRIO, sizeof SEQ_FRIO, 10, 84, 140, 1, 0},        // FACE_SCARF
    {&SPR_TOMATE_ANIM_CALOR, SEQ_CALOR, sizeof SEQ_CALOR, 20, 84, 136, 0, 0},     // FACE_SHADES
};

// Passo da sequência no instante ms (0xFF = sem animação: o sprite parado de sempre).
static uint8_t tomatoPose(uint8_t face, uint32_t ms) {
  TomAnim a;
  memcpy_P(&a, &ANIM[face], sizeof a);
  if (!a.spr) return 0xFF;
  return pgm_read_byte(a.seq + ms / (a.step10 * 10u) % a.n);
}

static void drawTomato(uint8_t face, uint8_t pose) {
  TomAnim a;
  memcpy_P(&a, &ANIM[face], sizeof a);
  if (!a.spr || pose == 0xFF) {
    mascot(88, GROUND_Y + 8 - 64, 4, face);
    return;
  }
  int d = (pose >> 4) - 8;
  uiSprite(a.spr, a.x + d * a.kx, a.y + d * a.ky, 4, pose & 15);
}

// Área que cobre todos os passos do estado (caixa do sprite mais o maior deslocamento): é só ela que se redesenha.
static void tomatoArea(uint8_t face, int &x, int &y, int &w, int &h) {
  TomAnim a;
  memcpy_P(&a, &ANIM[face], sizeof a);
  UiSprite sp;
  memcpy_P(&sp, a.spr, sizeof sp);
  int lo = 0, hi = 0;
  for (int i = 0; i < a.n; i++) {
    int d = (pgm_read_byte(a.seq + i) >> 4) - 8;
    if (d < lo) lo = d;
    if (d > hi) hi = d;
  }
  x = a.x + lo * a.kx;
  y = a.y + lo * a.ky;
  w = sp.w * 4 + (hi - lo) * a.kx;
  h = sp.h * 4 + (hi - lo) * a.ky;
}

static void tomatoScene(const UiState &s) {
  int hour = s.timeOk ? s.now.tm_hour : 12;
  skyRect(0, 0, 240, GROUND_Y, hour);
  // sol ou lua num arco que acompanha a hora (fica abaixo da área do relógio)
  float hf = hour + 0.5f;  // meio da hora: a cena só é redesenhada quando a hora muda
  bool night = isNight(hour);
  float f = night ? fmodf(hf - 19 + 24, 24) / 11.0f : (hf - 6) / 13.0f;
  if (f < 0) f = 0;
  if (f > 1) f = 1;
  int bx = 24 + f * 192, by = 178 - sinf(f * K_PI) * 66;  // arco abaixo do relógio (topo do astro >= 95)
  uiSprite(night ? &SPR_LUA : &SPR_SOL, bx - 16, by - 16, 2);
  // clima no céu
  int c = s.wx.code;
  bool show = s.weatherOn && s.wx.ok;
  bool cloudy = show && c >= 2 && c != 45 && c != 48;
  bool rain = isRain(s), snow = isSnow(s);
  if (cloudy) {
    const UiSprite *cl = rain ? &SPR_NUVEM_CHUVA : &SPR_NUVEM;
    uiSprite(cl, 16, 100, 3);
    uiSprite(cl, 172, 106, 3);
  }
  uint8_t face = sceneFace(s, night, rain, snow);
  if (rain)
    for (int i = 0; i < 16; i++) {
      int x = (i * 37 + 20) % 220 + 10;
      if (face == FACE_UMBRELLA && x >= 82 && x < 164) continue;  // embaixo da cúpula não chove
      G->fillRect(x, 126 + (i * 23) % 60, 2, 6, RAIN);
    }
  if (snow)
    for (int i = 0; i < 18; i++) G->fillRect((i * 41 + 9) % 228 + 6, 124 + (i * 29) % 64, 3, 3, TEXT);
  if (show && (c == 45 || c == 48))
    for (int i = 0; i < 4; i++) G->fillRect(0, 124 + i * 16, 240, 4, uiRgb(190, 196, 206));
  // chão: grama + faixa fina de terra com textura de pixels
  G->fillRect(0, GROUND_Y, 240, 6, uiRgb(76, 175, 80));
  G->fillRect(0, GROUND_Y + 6, 240, 4, uiRgb(46, 125, 50));
  G->fillRect(0, GROUND_Y + 10, 240, 240 - GROUND_Y - 10, uiRgb(92, 60, 42));
  for (int i = 0; i < 12; i++) G->fillRect((i * 53 + 21) % 230, GROUND_Y - 4, 2, 4, uiRgb(76, 175, 80));  // tufos
  // mascote em pé na grama e, à esquerda, a planta que cresce com a sequência de dias com a meta batida
  drawTomato(face, tomatoPose(face, s.ms));
  uiSprite(plantSprite(s.streak), 18, GROUND_Y + 6 - 48, 3);
  if (night) {
    text(150, GROUND_Y - 58, 2, uiRgb(220, 220, 255), "z");
    text(164, GROUND_Y - 72, 1, uiRgb(220, 220, 255), "z");
  }
  // balão com a temperatura
  if (show) {
    const uint16_t bub = uiRgb(250, 250, 250);
    const int by0 = GROUND_Y - 52;
    G->fillRoundRect(166, by0, 62, 30, 9, bub);
    G->fillTriangle(168, by0 + 10, 168, by0 + 22, 156, by0 + 20, bub);
    tempText(197, by0 + 8, 2, uiRgb(40, 40, 46), s.wx.t);
    if (s.wx.rainIn) {  // aviso embaixo do balão, com contorno para ler sobre o céu
      textC(198, by0 + 37, 1, uiRgb(20, 30, 50), rainSoonText(s.wx.rainIn));
      textC(197, by0 + 36, 1, uiRgb(230, 242, 255), rainSoonText(s.wx.rainIn));
    }
  }
}

static void tomatoBottom(const UiState &s) {
  const uint16_t soil = uiRgb(92, 60, 42);
  G->fillRect(0, GROUND_Y + 10, 240, 240 - GROUND_Y - 10, soil);
  for (int i = 0; i < 14; i++) G->fillRect((i * 29 + 7) % 236, GROUND_Y + 12 + (i * 7) % 24, 3, 3, uiRgb(74, 47, 33));
  char b[40];
  snprintf(b, sizeof b, tr("%u %s hoje  %s", "%u %s today  %s", "%u %s hoy  %s"), s.today, s.today == 1 ? tr("foco", "session", "foco") : tr("focos", "sessions", "focos"), s.ip ? s.ip : "");
  // texto com contorno escuro para ler por cima da textura da terra; a chama da sequência à esquerda
  int cx = s.streak ? 132 : 120;
  textC(cx + 1, GROUND_Y + 22, 1, uiRgb(50, 30, 20), b);
  textC(cx, GROUND_Y + 21, 1, uiRgb(255, 226, 190), b);
  streakBadge(4, GROUND_Y + 17, s.streak, uiRgb(255, 226, 190));
}

static void tomatoClock(const UiState &s) {
  int hour = s.timeOk ? s.now.tm_hour : 12;
  skyRect(10, 2, 222, 92, hour);
  // dígitos grandes (mesmo tamanho do tema Matriz) com sombra; o céu aparece em volta
  const int X[4] = {20, 66, 136, 182}, Y = 8, P = 8;
  const uint16_t shadow = uiRgb(10, 16, 36);
  int v[4] = {-1, -1, -1, -1};
  if (s.timeOk) {
    int h = displayHour(s);
    v[0] = h / 10; v[1] = h % 10; v[2] = s.now.tm_min / 10; v[3] = s.now.tm_min % 10;
  }
  for (int i = 0; i < 4; i++) dmDigit(X[i] + 2, Y + 2, v[i], P, shadow, 0, false);
  for (int i = 0; i < 4; i++) dmDigit(X[i], Y, v[i], P, TEXT, 0, false);
  for (int k = 0; k < 2; k++) {
    G->fillRect(118, Y + 2 * P + k * 2 * P + 2, P, P, shadow);
    G->fillRect(116, Y + 2 * P + k * 2 * P, P, P, TEXT);
  }
  char d[24];
  dateLabel(s, d, sizeof d);
  textC(122, 74, 2, shadow, d);
  textC(120, 72, 2, TEXT, d);
}

// Partes da cena para uiPaint (desenhadas fora da tela e mandadas prontas: sem piscar).
static void paintAll(void *c) {
  const UiState &s = *(const UiState *)c;
  tomatoScene(s);
  tomatoClock(s);
  tomatoBottom(s);
}
static void paintClock(void *c) { tomatoClock(*(const UiState *)c); }
static void paintBottom(void *c) { tomatoBottom(*(const UiState *)c); }
static void paintScene(void *c) { tomatoScene(*(const UiState *)c); }  // recortada para a área do tomate

void themeTomato(const UiState &s, bool full) {
  int hour = s.timeOk ? s.now.tm_hour : -1;
  int minute = s.timeOk ? s.now.tm_min : -1;
  int goalDone = s.dailyGoal && s.today >= s.dailyGoal;  // o tomate comemora a meta batida
  static uint16_t lastStreak = 0xFFFF;
  static uint8_t lastPose = 0xFF;  // passo do Tomatinho já na tela
  uint8_t face = tomatoFace(s), pose = tomatoPose(face, s.ms);
  bool scene = full || hour != lastHour || lastWx != s.wx.version || lastWxOn != (int)s.weatherOn || goalDone != lastGoal || s.streak != lastStreak;
  if (scene) {
    uiPaint(full, 0, 0, 240, 240, paintAll, (void *)&s);
    lastMin = minute;
    lastToday = s.today;
    lastHour = hour;
    lastWx = s.wx.version;
    lastWxOn = s.weatherOn;
    lastGoal = goalDone;
    lastStreak = s.streak;
    lastPose = pose;
  }
  // Tomatinho: só a área dele, fora da tela (sem piscar), e nada com a tela apagada. Sem memória para a faixa, fica
  // para o próximo passo (desenhar direto na tela apagaria o resto da cena).
  if (pose != lastPose && !s.dark) {
    int x, y, w, h;
    tomatoArea(face, x, y, w, h);
    if (uiOffscreen(x, y, w, h, paintScene, (void *)&s)) lastPose = pose;
  }
  if (minute != lastMin) {
    uiPaint(false, 10, 2, 222, 92, paintClock, (void *)&s);
    lastMin = minute;
  }
  if (lastToday != s.today) {
    uiPaint(false, 0, GROUND_Y + 10, 240, 240 - GROUND_Y - 10, paintBottom, (void *)&s);
    lastToday = s.today;
  }
}

