// sim_wasm.cpp — ponte WebAssembly (wasm32-wasi) para o renderizador real do SmallTV Pomodoro.
// Compila exatamente os mesmos arquivos C++ do firmware (ui.cpp, face_*.cpp, facepack.cpp,
// appdata.cpp, fonts.cpp, trig.cpp, qrcodegen.cpp) sem alterar nenhum comportamento da tela.
#include <stdint.h>
#include <string.h>
#include "ui.h"
#include "facepack.h"
#include "appdata.h"
#include "warm.h"

class WasmFrame : public Adafruit_GFX {
 public:
  uint16_t px[240 * 240];
  uint32_t rgba[240 * 240];
  WasmFrame() : Adafruit_GFX(240, 240) {
    memset(px, 0, sizeof px);
    memset(rgba, 0, sizeof rgba);
  }
  void drawPixel(int16_t x, int16_t y, uint16_t c) override {
    if (x >= 0 && y >= 0 && x < 240 && y < 240) px[y * 240 + x] = c;
  }
  void writePixel(int16_t x, int16_t y, uint16_t c) override {
    if (x >= 0 && y >= 0 && x < 240 && y < 240) px[y * 240 + x] = c;
  }
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) override {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > 240) w = 240 - x;
    if (y + h > 240) h = 240 - y;
    if (w <= 0 || h <= 0) return;
    for (int r = 0; r < h; r++) {
      uint16_t *dst = px + (y + r) * 240 + x;
      for (int i = 0; i < w; i++) dst[i] = c;
    }
  }
  void writeFillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) override {
    fillRect(x, y, w, h, c);
  }
  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t c) override {
    fillRect(x, y, w, 1, c);
  }
  void writeFastHLine(int16_t x, int16_t y, int16_t w, uint16_t c) override {
    fillRect(x, y, w, 1, c);
  }
  void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t c) override {
    fillRect(x, y, 1, h, c);
  }
  void writeFastVLine(int16_t x, int16_t y, int16_t h, uint16_t c) override {
    fillRect(x, y, 1, h, c);
  }
};

static WasmFrame F;
static UiState gState;
static bool gLcdView = false;
static uint8_t gWarmPct = 0;
static bool gLcdGreen = false;
static uint8_t gBrightness = 100;

static char gJsonBuf[32768];
static char gCity[64] = "Florianopolis";
static char gIp[32] = "192.168.1.101";
static char gPcHint[48] = "";
static char gErr[160] = "";
static char gFields[128] = "";

static void wasmBlit(int16_t x, int16_t y, uint16_t *src, int16_t w, int16_t h) {
  if (!src || w <= 0 || h <= 0) return;
  for (int r = 0; r < h; r++) {
    int yy = y + r;
    if (yy < 0 || yy >= 240) continue;
    int x0 = x < 0 ? 0 : x;
    int x1 = x + w > 240 ? 240 : x + w;
    if (x1 > x0) {
      memcpy(F.px + yy * 240 + x0, src + r * w + (x0 - x), (size_t)(x1 - x0) * 2);
    }
  }
}

static void wasmLcdView(bool lcd) {
  gLcdView = lcd;
}

static void flushRgba() {
  uint8_t st = warmState(gLcdGreen && gLcdView, gWarmPct);
  bool lutOn = false;
  uint8_t lutR[64], lutB[64];
  if (st) {
    warmApplyState([&](uint8_t cmd, uint8_t *d, uint8_t n) {
      if (cmd == WARM_LUT_R && n >= 64) memcpy(lutR, d, 64);
      else if (cmd == WARM_LUT_B && n >= 64) memcpy(lutB, d, 64);
      else if (cmd == WARM_DGMEN && n >= 1) lutOn = (d[0] & 0x04) != 0;
    }, st, false);
  }

  // Mantém piso legível no navegador mesmo em brilho baixo
  uint16_t bri = gBrightness;
  if (bri > 100) bri = 100;
  uint16_t scale = bri == 100 ? 256 : (uint16_t)(38 + bri * 218 / 100);  // ~15%..100%

  for (int i = 0; i < 240 * 240; i++) {
    uint16_t c = F.px[i];
    uint8_t r5 = (uint8_t)((c >> 11) & 31);
    uint8_t g6 = (uint8_t)((c >> 5) & 63);
    uint8_t b5 = (uint8_t)(c & 31);
    uint8_t r8, g8, b8;
    if (lutOn) {
      uint8_t r6 = (uint8_t)((r5 << 1) | (r5 >> 4));
      uint8_t b6 = (uint8_t)((b5 << 1) | (b5 >> 4));
      r8 = lutR[r6];
      g8 = (uint8_t)((g6 << 2) | (g6 >> 4));
      b8 = lutB[b6];
    } else {
      r8 = (uint8_t)((r5 << 3) | (r5 >> 2));
      g8 = (uint8_t)((g6 << 2) | (g6 >> 4));
      b8 = (uint8_t)((b5 << 3) | (b5 >> 2));
    }
    if (scale != 256) {
      r8 = (uint8_t)((r8 * scale) >> 8);
      g8 = (uint8_t)((g8 * scale) >> 8);
      b8 = (uint8_t)((b8 * scale) >> 8);
    }
    F.rgba[i] = (0xFFu << 24) | ((uint32_t)b8 << 16) | ((uint32_t)g8 << 8) | (uint32_t)r8;
  }
}

static void resetDefaults() {
  memset(&gState, 0, sizeof gState);
  gState.timeOk = true;
  gState.now.tm_year = 126;
  gState.now.tm_mon = 9;
  gState.now.tm_mday = 20;
  gState.now.tm_wday = 2;
  gState.now.tm_yday = 292;
  gState.now.tm_hour = 14;
  gState.now.tm_min = 37;
  gState.now.tm_sec = 9;
  gState.now.tm_isdst = -1;
  gState.utcOff = -3 * 3600;
  gState.lat10 = -276;
  gState.lon10 = -485;
  gState.hasLoc = true;
  gState.longEvery = 4;
  gState.dailyGoal = 8;
  gState.today = 3;
  gState.streak = 5;
  gState.best = 9;
  gState.weatherOn = true;
  gState.wx = {
    true, 23.4f, 14.2f, 27.1f, 44, 2, true, 1, 5,
    {{2, 14, 27, 10}, {61, 15, 21, 80}, {95, 13, 19, 100}, {3, -2, 22, 20}, {0, 12, 29, 0}},
    0, false
  };
  strcpy(gCity, "Florianopolis");
  strcpy(gIp, "smalltv.local");  // sem IP na tela do site
  gPcHint[0] = 0;
  gState.city = gCity;
  gState.ip = gIp;
  gState.accent = uiRgb(255, 90, 71);
  gWarmPct = 0;
  gLcdGreen = false;
  gBrightness = 100;
}

// Capa de exemplo para a camada "$live" dos miniapps de música (a mesma do sim/previa_miniapp.cpp: degradê com sol, sem foto real)
static bool capaComVidro = false;
static int limita(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

static bool desenharCapaDemo(const char *arq, int x0, int y0) {
  if (strcmp(arq, "$live") != 0) return false;
  static uint16_t capaLimpa[240 * 240], capaVidro[240 * 240];
  static uint8_t rgb[240 * 240 * 3];
  static bool pronta = false;
  if (!pronta) {
    for (int y = 0; y < 240; y++) {
      for (int x = 0; x < 240; x++) {
        // degrade diagonal (vermelho em cima, azul embaixo), uma lombada verde no meio e um sol claro em (120, 98)
        int r = 34 + 135 * (239 - y) / 239 + 45 * x / 239;
        int g = 26 + 52 * 4 * x * (239 - x) / (239 * 239) + 84 - 84 * (y > 132 ? y - 132 : 132 - y) / 240;
        int b = 72 + 128 * y / 239 + 40 * (239 - x) / 239;
        int dx = x - 120, dy = y - 98, d2 = dx * dx + dy * dy;
        if (d2 < 72 * 72) {
          int sol = 72 * 72 - d2;  // 0..5184
          r += 110 * sol / 5184;
          g += 68 * sol / 5184 * (1000 - dy * 1000 / 240) / 1000;
          b += 18 * sol / 5184;
        }
        r = limita(r); g = limita(g); b = limita(b);
        int o = (y * 240 + x) * 3;
        rgb[o] = (uint8_t)r; rgb[o + 1] = (uint8_t)g; rgb[o + 2] = (uint8_t)b;
        capaLimpa[y * 240 + x] = capaVidro[y * 240 + x] = uiRgb((uint8_t)r, (uint8_t)g, (uint8_t)b);
      }
    }
    // vinheta escura no topo (42 linhas): opacidade de 115/255 na borda caindo com o quadrado da distancia
    for (int y = 0; y < 42; y++) {
      int t = 41 - y, a = 115 * t * t / (41 * 41);  // 0..115 de 255
      for (int x = 0; x < 240; x++) {
        int o = (y * 240 + x) * 3;
        capaVidro[y * 240 + x] = uiRgb((uint8_t)((rgb[o] * (255 - a) + 6 * a) / 255), (uint8_t)((rgb[o + 1] * (255 - a) + 8 * a) / 255),
                                       (uint8_t)((rgb[o + 2] * (255 - a) + 14 * a) / 255));
      }
    }
    // de y = 148 para baixo: mistura com a media de uma janela 9 x 9 (passo 2) e escurece, cada vez mais forte
    for (int y = 148; y < 240; y++) {
      int t = y - 148;                                  // 0..91
      int aBlur = t * 256 * 115 / (91 * 100);           // ate 1,15 (de 256), cortado em 256
      if (aBlur > 256) aBlur = 256;
      int aDark = 205 * (t * t + t * 91) / (2 * 91 * 91);  // ate 205 de 255
      for (int x = 0; x < 240; x++) {
        int sr = 0, sg = 0, sb = 0, cnt = 0;
        for (int ddy = -8; ddy <= 8; ddy += 2) {
          int yy = y + ddy < 0 ? 0 : y + ddy > 239 ? 239 : y + ddy;
          for (int ddx = -8; ddx <= 8; ddx += 2) {
            int xx = x + ddx < 0 ? 0 : x + ddx > 239 ? 239 : x + ddx;
            int o = (yy * 240 + xx) * 3;
            sr += rgb[o]; sg += rgb[o + 1]; sb += rgb[o + 2]; cnt++;
          }
        }
        int o = (y * 240 + x) * 3;
        int mr = (rgb[o] * (256 - aBlur) + sr / cnt * aBlur) / 256;
        int mg = (rgb[o + 1] * (256 - aBlur) + sg / cnt * aBlur) / 256;
        int mb = (rgb[o + 2] * (256 - aBlur) + sb / cnt * aBlur) / 256;
        capaVidro[y * 240 + x] = uiRgb((uint8_t)((mr * (255 - aDark) + 6 * aDark) / 255), (uint8_t)((mg * (255 - aDark) + 8 * aDark) / 255),
                                       (uint8_t)((mb * (255 - aDark) + 14 * aDark) / 255));
      }
    }
    pronta = true;
  }
  wasmBlit((int16_t)x0, (int16_t)y0, capaComVidro ? capaVidro : capaLimpa, 240, 240);
  return true;
}

// Quadros intermediários de animações que rodam dentro de um só render (o giro das plaquinhas do Flip):
// com a captura ligada, cada chamada de uiFrameHook guarda a tela, e o site mostra os quadros um a um.
static const int CAP_MAX = 24;
static uint16_t gCap[CAP_MAX][240 * 240];
static uint16_t gCapTmp[240 * 240];
static int gCapN = 0;
static bool gCapOn = false;
static void wasmCapHook() {
  if (gCapOn && gCapN < CAP_MAX) memcpy(gCap[gCapN++], F.px, sizeof F.px);
}

extern "C" {

__attribute__((export_name("sim_init")))
void sim_init() {
  // uiMillis e uiScrollHw ficam nulos: animações avançam em passos determinísticos de 20 ms sem travar;
  // uiFrameHook só guarda quadros quando o site liga a captura (sim_cap)
  uiMillis = nullptr;
  uiFrameHook = wasmCapHook;
  uiScrollHw = nullptr;
  uiBlit = wasmBlit;
  uiDrawImage = desenharCapaDemo;
  uiLcdViewHook = wasmLcdView;
  appDataClear();
  facePackUnload();
  resetDefaults();
  uiBegin(&F);
  uiSetLang(0);
  uiInvalidate();
}

__attribute__((export_name("sim_fb_rgba")))
uint8_t *sim_fb_rgba() { return (uint8_t *)F.rgba; }

__attribute__((export_name("sim_json_buf")))
char *sim_json_buf() { return gJsonBuf; }

__attribute__((export_name("sim_json_cap")))
int sim_json_cap() { return (int)sizeof gJsonBuf; }

__attribute__((export_name("sim_err_ptr")))
const char *sim_err_ptr() { return gErr; }

__attribute__((export_name("sim_fields_ptr")))
const char *sim_fields_ptr() { return gFields; }

__attribute__((export_name("sim_face_count")))
int sim_face_count() { return THEME_COUNT; }

__attribute__((export_name("sim_face_name")))
const char *sim_face_name(uint8_t i) { return uiFaceName(i); }

__attribute__((export_name("sim_face_desc")))
const char *sim_face_desc(uint8_t i) { return uiFaceDesc(i); }

__attribute__((export_name("sim_set_lang")))
void sim_set_lang(uint8_t lang) { uiSetLang(lang); }

__attribute__((export_name("sim_set_time")))
void sim_set_time(int year, int mon, int mday, int wday, int yday,
                  int hour, int min, int sec, int utcOff, uint8_t hour12) {
  gState.timeOk = true;
  gState.now.tm_year = year;
  gState.now.tm_mon = mon;
  gState.now.tm_mday = mday;
  gState.now.tm_wday = wday;
  gState.now.tm_yday = yday;
  gState.now.tm_hour = hour;
  gState.now.tm_min = min;
  gState.now.tm_sec = sec;
  gState.utcOff = utcOff;
  gState.hour12 = hour12 != 0;
}

__attribute__((export_name("sim_set_ms")))
void sim_set_ms(uint32_t ms) { gState.ms = ms; }

__attribute__((export_name("sim_set_theme")))
void sim_set_theme(uint8_t theme) {
  if (gState.theme != theme) {
    gState.theme = theme;
    uiInvalidate();
  }
}

__attribute__((export_name("sim_set_accent")))
void sim_set_accent(uint8_t r, uint8_t g, uint8_t b) {
  uint16_t next = uiRgb(r, g, b);
  if (gState.accent != next) {
    gState.accent = next;
    uiInvalidate();
  }
}

__attribute__((export_name("sim_set_weather")))
void sim_set_weather(uint8_t on, int temp10, int tmin10, int tmax10,
                     int hum, int code, uint8_t day, uint8_t rainIn, uint8_t fahr) {
  bool newOn = on != 0;
  bool newDay = day != 0;
  bool newFahr = fahr != 0;
  float newT = temp10 / 10.0f;
  float newMin = tmin10 / 10.0f;
  float newMax = tmax10 / 10.0f;
  bool changed = gState.weatherOn != newOn || gState.wx.t != newT || gState.wx.tmin != newMin ||
                 gState.wx.tmax != newMax || gState.wx.hum != hum || gState.wx.code != code ||
                 gState.wx.day != newDay || gState.wx.rainIn != rainIn || gState.fahr != newFahr;
  gState.weatherOn = newOn;
  gState.wx.ok = true;
  gState.wx.fail = false;
  gState.wx.t = newT;
  gState.wx.tmin = newMin;
  gState.wx.tmax = newMax;
  gState.wx.hum = hum;
  gState.wx.code = code;
  gState.wx.day = newDay;
  gState.wx.rainIn = rainIn;
  gState.fahr = newFahr;
  if (gState.wx.nd < 1) gState.wx.nd = 5;
  gState.wx.d[0].code = (uint8_t)(code >= 0 && code <= 255 ? code : 0);
  int mn = (int)(newMin + (newMin >= 0 ? 0.5f : -0.5f));
  int mx = (int)(newMax + (newMax >= 0 ? 0.5f : -0.5f));
  gState.wx.d[0].tmin = (int8_t)(mn < -128 ? -128 : mn > 127 ? 127 : mn);
  gState.wx.d[0].tmax = (int8_t)(mx < -128 ? -128 : mx > 127 ? 127 : mx);
  gState.wx.d[0].rain = (code >= 51 && code <= 67) || (code >= 80 && code <= 82) || code >= 95
                          ? 85
                          : (rainIn ? 70 : (code >= 2 ? 20 : 5));
  if (changed) {
    gState.wx.version++;
    uiInvalidate();
  }
}

__attribute__((export_name("sim_set_city")))
void sim_set_city(int len) {
  if (len < 0) len = 0;
  if (len >= (int)sizeof gCity) len = sizeof gCity - 1;
  memcpy(gCity, gJsonBuf, (size_t)len);
  gCity[len] = 0;
  gState.city = gCity;
  uiInvalidate();
}

__attribute__((export_name("sim_set_loc")))
void sim_set_loc(int lat10, int lon10, uint8_t hasLoc) {
  gState.lat10 = (int16_t)lat10;
  gState.lon10 = (int16_t)lon10;
  gState.hasLoc = hasLoc != 0;
  uiInvalidate();
}

__attribute__((export_name("sim_set_pomo")))
void sim_set_pomo(uint8_t phase, uint8_t running, uint32_t remainingMs, uint32_t totalMs,
                  uint8_t cycleDone, uint8_t longEvery, uint16_t today, uint8_t dailyGoal,
                  uint8_t activity, uint16_t streak, uint16_t best, uint8_t celebrate) {
  bool phaseSwitch = gState.phase != phase;
  gState.phase = phase;
  gState.running = running != 0;
  gState.remainingMs = remainingMs;
  gState.totalMs = totalMs;
  gState.cycleDone = cycleDone;
  gState.longEvery = longEvery ? longEvery : 4;
  gState.today = today;
  gState.dailyGoal = dailyGoal;
  gState.activity = activity;
  gState.streak = streak;
  gState.best = best < streak ? streak : best;
  gState.celebrate = celebrate != 0;
  if (phaseSwitch) uiInvalidate();
}

__attribute__((export_name("sim_set_pc")))
void sim_set_pc(uint8_t mood, uint8_t prog, uint8_t nightMode, int hintLen) {
  (void)nightMode;
  if (hintLen < 0) hintLen = 0;
  if (hintLen >= (int)sizeof gPcHint) hintLen = sizeof gPcHint - 1;
  memcpy(gPcHint, gJsonBuf, (size_t)hintLen);
  gPcHint[hintLen] = 0;
  (void)mood;
  (void)prog;
}

__attribute__((export_name("sim_set_display")))
void sim_set_display(uint8_t warmPct, uint8_t lcdGreen, uint8_t brightness) {
  gWarmPct = warmPct > 100 ? 100 : warmPct;
  gLcdGreen = lcdGreen != 0;
  gBrightness = brightness > 100 ? 100 : brightness;
}

__attribute__((export_name("sim_set_cover_glass")))
void sim_set_cover_glass(uint8_t on) { capaComVidro = on != 0; }

__attribute__((export_name("sim_invalidate")))
void sim_invalidate() { uiInvalidate(); }

__attribute__((export_name("sim_load_pack")))
int sim_load_pack(int len) {
  if (len <= 0 || len >= (int)sizeof gJsonBuf) {
    strcpy(gErr, "pacote vazio ou maior que 32 KB");
    return 0;
  }
  gJsonBuf[len] = 0;
  gErr[0] = 0;
  gFields[0] = 0;
  if (!facePackLoad(gJsonBuf, (size_t)len, gErr, sizeof gErr)) {
    return 0;
  }
  facePackFields(gFields, sizeof gFields);
  gState.theme = THEME_PACK;
  uiInvalidate();
  return 1;
}

__attribute__((export_name("sim_unload_pack")))
void sim_unload_pack() {
  facePackUnload();
  gFields[0] = 0;
}

__attribute__((export_name("sim_pack_sprite_bytes")))
int sim_pack_sprite_bytes() { return (int)facePackSpriteBytes(); }

__attribute__((export_name("sim_appdata_put")))
int sim_appdata_put(int len) {
  if (len <= 0 || len >= (int)sizeof gJsonBuf) {
    strcpy(gErr, "corpo vazio ou muito grande");
    return 0;
  }
  gJsonBuf[len] = 0;
  gErr[0] = 0;
  const char *err = appDataPut(gJsonBuf, (size_t)len, gState.ms);
  if (err) {
    strncpy(gErr, err, sizeof gErr - 1);
    gErr[sizeof gErr - 1] = 0;
    return 0;
  }
  return 1;
}

__attribute__((export_name("sim_appdata_clear")))
void sim_appdata_clear() { appDataClear(); }

__attribute__((export_name("sim_cap")))
void sim_cap(uint8_t on) { gCapOn = on != 0; gCapN = 0; }

__attribute__((export_name("sim_cap_count")))
int sim_cap_count() { return gCapN; }

// Põe o quadro i em sim_fb_rgba (com o mesmo tom e brilho da tela) sem mexer na tela de verdade
__attribute__((export_name("sim_cap_frame")))
void sim_cap_frame(int i) {
  if (i < 0 || i >= gCapN) { flushRgba(); return; }
  memcpy(gCapTmp, F.px, sizeof F.px);
  memcpy(F.px, gCap[i], sizeof F.px);
  flushRgba();
  memcpy(F.px, gCapTmp, sizeof F.px);
}

__attribute__((export_name("sim_render")))
void sim_render(uint8_t forceFull) {
  if (forceFull) uiInvalidate();
  appDataExpire(gState.ms);
  if (gState.phase != PH_IDLE) uiRenderPomodoro(gState);
  else uiRenderClock(gState);
  flushRgba();
}

}  // extern "C"
