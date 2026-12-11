// Prévia em GIF dos mostradores de clima animados: roda o uiRenderClock do firmware quadro a quadro, com o relógio
// andando de 50 em 50 ms, e grava os quadros em out/previa_<nome>.bin (uint32 quantos, depois 240x240 RGB565 cada).
// O sim/previa_clima.py junta em GIF. Com o argumento "parado", desenha cada cenário com a animação desligada.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <vector>
#include "../smalltv-pomodoro/ui_kit.h"

class Frame : public Adafruit_GFX {
 public:
  uint16_t px[240 * 240];
  Frame() : Adafruit_GFX(240, 240) { memset(px, 0, sizeof px); }
  void drawPixel(int16_t x, int16_t y, uint16_t c) override {
    if (x < 0 || y < 0 || x >= 240 || y >= 240) return;
    px[y * 240 + x] = c;
  }
};

static UiState base() {
  UiState st;
  memset(&st, 0, sizeof st);
  st.timeOk = true;
  st.now.tm_year = 126; st.now.tm_mon = 9; st.now.tm_mday = 20; st.now.tm_wday = 2;
  st.now.tm_hour = 14; st.now.tm_min = 37;
  st.now.tm_isdst = -1;
  st.utcOff = -3 * 3600;
  st.longEvery = 4;
  st.weatherOn = true;
  st.wx = {true, 23.4f, 14.2f, 27.1f, 44, 2, true, 1, 5, {{2, 14, 27, 10}, {61, 15, 21, 80}, {95, 13, 19, 100}, {3, -2, 22, 20}, {0, 12, 29, 0}}};
  st.city = "Florianopolis";
  st.accent = uiRgb(242, 242, 242);
  return st;
}

struct Cena { int code; bool day; int t; uint8_t d[4]; };

extern bool uiAnimPaused;

int main(int argc, char **argv) {
  const bool parado = argc > 1 && !strcmp(argv[1], "parado");
  uiAnimPaused = parado;
  struct Face { const char *nome; uint8_t theme; std::vector<Cena> cenas; int quadros; };
  // Clima: uma condição por cena; Cartões e LCD: quatro dias por cena (todas as condições em duas cenas)
  std::vector<Face> faces = {
    {"clima", THEME_WEATHER, {{0, true, 27, {}}, {2, true, 24, {}}, {3, true, 21, {}}, {45, true, 16, {}}, {51, true, 18, {}},
                              {61, true, 19, {}}, {95, true, 22, {}}, {71, true, -2, {}}, {0, false, 15, {}}, {2, false, 14, {}}}, 48},
    {"matriz", THEME_MATRIX, {{0, true, 27, {}}, {2, true, 24, {}}, {3, true, 21, {}}, {45, true, 16, {}}, {51, true, 18, {}},
                              {61, true, 19, {}}, {95, true, 22, {}}, {71, true, -2, {}}, {0, false, 15, {}}, {2, false, 14, {}}}, 48},
    {"cartoes", THEME_FORECAST_CARDS, {{0, true, 0, {0, 2, 3, 45}}, {0, true, 0, {61, 95, 71, 51}}}, 96},
    {"lcd", THEME_FORECAST_LCD, {{0, true, 0, {0, 2, 3, 45}}, {0, true, 0, {61, 95, 71, 51}}}, 96},
  };
  Frame *f = new Frame();
  for (auto &fc : faces) {
    char path[96];
    snprintf(path, sizeof path, "out/previa_%s%s.bin", fc.nome, parado ? "_parado" : "");
    FILE *fp = fopen(path, "wb");
    if (!fp) { perror(path); return 1; }
    uint32_t n = parado ? fc.cenas.size() : fc.cenas.size() * fc.quadros;
    fwrite(&n, 4, 1, fp);
    UiState s = base();
    s.theme = fc.theme;
    uint32_t ms = 0;
    uint16_t ver = 1;
    for (size_t k = 0; k < fc.cenas.size(); k++) {
      const Cena &c = fc.cenas[k];
      s.wx.code = c.code;
      s.wx.day = c.day;
      if (c.t) s.wx.t = c.t;
      for (int i = 0; i < 4; i++) if (c.d[0] || c.d[1]) s.wx.d[i].code = c.d[i];
      s.wx.version = ++ver;  // clima novo: o mostrador redesenha tudo
      for (int q = 0; q < (parado ? 1 : fc.quadros); q++, ms += 50) {
        s.ms = ms;
        uiBegin(f);
        uiRenderClock(s);
        fwrite(f->px, 2, 240 * 240, fp);
      }
    }
    fclose(fp);
    printf("%s: %u quadros\n", path, n);
  }
  return 0;
}
