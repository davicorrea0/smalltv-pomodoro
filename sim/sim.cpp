// Simulador das telas do SmallTV: roda o ui.cpp do firmware num framebuffer 240x240
// e grava cada tela em out/<nome>.raw (RGB565). png.js converte para PNG.
//
// Também testa o redesenho incremental: desenha uma sequência de estados (segundos
// passando, virada de minuto, clima novo, foco concluído) e compara o resultado final
// com um desenho feito do zero. Qualquer pixel diferente = sobra de desenho na tela.

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define UI_ASSET_LIST  // assets.h inclui a lista com o nome de cada asset (para a folha de prévia)
#include "../smalltv-pomodoro/ui_kit.h"
#include "../smalltv-pomodoro/lang_pack.h"
#include "../smalltv-pomodoro/utf8_pixel.h"
#include "../smalltv-pomodoro/assets.h"
#include "../smalltv-pomodoro/facepack.h"
#include "../smalltv-pomodoro/setup_qr.h"
#include "../smalltv-pomodoro/warm.h"
#include <chrono>
#include <dirent.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
static void simMkdir(const char *p) { _mkdir(p); }
#else
static void simMkdir(const char *p) { mkdir(p, 0755); }
#endif
#include <vector>
#include <string>
#include <set>

class Frame : public Adafruit_GFX {
 public:
  uint16_t px[240 * 240];
  // piscada: durante um redesenho, um pixel que mostrou uma cor que não é nem a de antes nem a de
  // depois (ex.: o fundo entre apagar e redesenhar o ponteiro). log guarda (posição << 16 | cor).
  std::vector<uint32_t> *log = nullptr;
  Frame() : Adafruit_GFX(240, 240) { memset(px, 0, sizeof px); }
  void drawPixel(int16_t x, int16_t y, uint16_t c) override {
    if (x < 0 || y < 0 || x >= 240 || y >= 240) return;
    px[y * 240 + x] = c;
    if (log) log->push_back((uint32_t)(y * 240 + x) << 16 | c);
  }
};

static void save(const Frame &f, const char *name) {
  char path[128];
  snprintf(path, sizeof path, "out/%s.raw", name);
  FILE *fp = fopen(path, "wb");
  if (!fp) {  // sem a pasta out/ (o build.sh cria)
    perror(path);
    exit(1);
  }
  fwrite(f.px, 2, 240 * 240, fp);
  fclose(fp);
}

static UiState base(int h, int m, int s) {
  UiState st;
  memset(&st, 0, sizeof st);
  st.timeOk = true;
  st.now.tm_year = 126; st.now.tm_mon = 9; st.now.tm_mday = 20; st.now.tm_wday = 2;
  st.now.tm_hour = h; st.now.tm_min = m; st.now.tm_sec = s;
  st.now.tm_yday = 292;  // 20 de outubro
  st.now.tm_isdst = -1;
  st.utcOff = -3 * 3600;  // Florianópolis: UTC-3, -27,6° -48,5°
  st.lat10 = -276; st.lon10 = -485; st.hasLoc = true;
  st.longEvery = 4;
  st.dailyGoal = 8;
  st.today = 3;
  st.streak = 5;  // planta com tomate verde e chama na prévia
  st.best = 9;
  st.weatherOn = true;
  st.wx = {true, 23.4f, 14.2f, 27.1f, 44, 2, true, 1, 5, {{2, 14, 27, 10}, {61, 15, 21, 80}, {95, 13, 19, 100}, {3, -2, 22, 20}, {0, 12, 29, 0}}};
  st.city = "Florianopolis";
  st.accent = uiRgb(242, 242, 242);
  st.ip = "192.168.1.101";
  return st;
}

// Tela de tamanho livre (folha de prévia dos assets)
class Canvas : public Adafruit_GFX {
 public:
  int w, h;
  uint16_t *px;
  Canvas(int w_, int h_, uint16_t bg) : Adafruit_GFX(w_, h_), w(w_), h(h_), px(new uint16_t[w_ * h_]) {
    for (int i = 0; i < w * h; i++) px[i] = bg;
  }
  ~Canvas() { delete[] px; }
  void drawPixel(int16_t x, int16_t y, uint16_t c) override {
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    px[y * w + x] = c;
  }
};

// Folha com todos os assets (cada quadro das animações lado a lado) -> out/assets.bin
// (cabeçalho: largura e altura em uint16; depois os pixels RGB565). png.js gera out/assets.png.
static void assetSheet() {
  const int SC = 4, CW = 124, CH = 112, COLS = 6;
  const int n = sizeof UI_ASSETS / sizeof UI_ASSETS[0];
  // primeiro os sprites parados; cada animação começa numa linha nova
  for (int draw = 0, cells = 0; draw < 2; draw++) {
    Canvas *c = nullptr;
    if (draw) {
      c = new Canvas(COLS * CW + 8, (cells + COLS - 1) / COLS * CH + 8, BG);
      uiBegin(c);
    }
    int k = 0;
    for (int anim = 0; anim < 2; anim++)
      for (int i = 0; i < n; i++) {
        const UiSprite *sp = UI_ASSETS[i].sprite;
        if ((sp->frames > 1) != (anim == 1)) continue;
        if (anim && k % COLS) k += COLS - k % COLS;
        for (int f = 0; f < sp->frames; f++, k++) {
          if (!c) continue;
          int x = 8 + k % COLS * CW, y = 8 + k / COLS * CH;
          c->fillRoundRect(x, y, CW - 8, CH - 8, 8, UI_ASSETS[i].bg >= 0 ? UI_ASSETS[i].bg : CARD);
          uiSprite(sp, x + (CW - 8 - sp->w * SC) / 2, y + 6 + (80 - sp->h * SC) / 2, SC, f);
          char label[32];
          if (f == 0) snprintf(label, sizeof label, "%s", UI_ASSETS[i].name);
          else snprintf(label, sizeof label, "quadro %d", f + 1);
          textC(x + (CW - 8) / 2, y + CH - 22, 1, f ? MUTED : TEXT, label);
        }
      }
    cells = k;
    if (!c) continue;
    FILE *fp = fopen("out/assets.bin", "wb");
    uint16_t wh[2] = {(uint16_t)c->w, (uint16_t)c->h};
    fwrite(wh, 2, 2, fp);
    fwrite(c->px, 2, (size_t)c->w * (size_t)c->h, fp);
    fclose(fp);
    delete c;
  }
}

static Frame *F;
static Frame *animFrame = nullptr;
static int animN = 0;
static void saveAnimFrame() {
  char n[32];
  snprintf(n, sizeof n, "flip_anim_%02d", animN++);
  save(*animFrame, n);
}

static void shot(const char *name, const UiState &s, bool pomo) {
  Frame *f = new Frame();
  uiBegin(f);
  if (pomo) uiRenderPomodoro(s);
  else uiRenderClock(s);
  save(*f, name);
  delete f;
}

// ---- painel ST7789 modelado: RAM de 320 linhas + rolagem por hardware ----
// Modela o que main.cpp (tftScroll/tftClearMargin) assume do chip, nas duas orientações: endereço de linha =
// y (+80 girado), o MY espelha a RAM (319 - endereço) e a linha lida n mostra a linha de RAM n + VSCSAD.
// O VSCSAD vem de uiScrollSad (o mesmo do firmware). A cada comando de rolagem confere a vista inteira.
struct Panel : public Adafruit_GFX {
  uint16_t ram[320 * 240];  // por endereço de linha
  bool flip = false;
  int sad = 0;
  long blitBytes = 0, cmds = 0, bad = 0, badAt = -1;
  const Frame *A = nullptr, *B = nullptr;
  bool mid = false, finished = false;
  Panel() : Adafruit_GFX(240, 240) {}
  void put(int x, int y, uint16_t c) {  // y como a biblioteca recebe (0..239); o offset de linha é dela
    int a = y + (flip ? 80 : 0);
    if (x >= 0 && x < 240 && y >= 0 && y < 240) ram[a * 240 + x] = c;
  }
  void drawPixel(int16_t x, int16_t y, uint16_t c) override { put(x, y, c); }
  uint16_t view(int x, int v) const {
    int n = flip ? 239 - v : v, ring = (n + sad) % 320, a = flip ? 319 - ring : ring;
    return ram[a * 240 + x];
  }
  // margem = endereços fora das 240 linhas da biblioteca; preta uma vez, como tftClearMargin
  void clearMargin() { for (int a = flip ? 0 : 240; a < (flip ? 80 : 320); a++) for (int x = 0; x < 240; x++) ram[a * 240 + x] = 0; }
  // vista esperada com o conteúdo L linhas acima: antigo, vão preto, novo
  void check(int L, bool wantB) {
    long d = 0;
    for (int v = 0; v < 240; v++)
      for (int x = 0; x < 240; x++) {
        int y = v + L;
        uint16_t e = wantB ? B->px[v * 240 + x] : y < 240 ? A->px[y * 240 + x] : y < 320 ? 0 : B->px[(y - 320) * 240 + x];
        d += view(x, v) != e;
      }
    if (d) { bad += d; if (badAt < 0) badAt = L; }
  }
};
static Panel *PN;
static void simBlit(int16_t x, int16_t y, uint16_t *px, int16_t w, int16_t h) {  // = tftBitmap
  for (int r = 0; r < h; r++)
    for (int i = 0; i < w; i++) PN->put(x + i, y + r, px[r * w + i]);
  PN->blitBytes += (long)w * h * 2;
}
static void simScroll(int16_t rows, int16_t off) {
  int r = rows ? rows : 320;
  PN->sad = uiScrollSad(PN->flip, r, off);
  PN->cmds++;
  if (!rows) { PN->check(0, PN->finished = true); return; }
  if (off) PN->mid = true;
  PN->check(off, PN->mid && !off);  // offset 0 depois de ter rolado = já voltou ao início, com o novo
}

// Troca animada por rolagem de hardware: cada mostrador -> o seguinte, nas duas orientações. Em todo
// comando de rolagem, a vista tem que ser antigo / vão preto / novo; no fim, offset 0 e exatamente a
// tela que um desenho completo do mostrador novo daria. Mede o custo em relação a um desenho completo.
static int checkSlide() {
  int fails = 0;
  long cmds = 0, bytes = 0;
  double tSlide = 0, tFull = 0;
  Panel *p = new Panel();
  Frame *a = new Frame(), *b = new Frame();
  PN = p;
  // entre dois mostradores LCD a troca é a da tinta (checkLcdCurtain), não a rolagem
  auto lcd = [](int t) { return t == THEME_LCD || t == THEME_FORECAST_LCD || t == THEME_WORLD || t == THEME_WORLD_WATCH; };
  int n = 0;
  for (int flip = 0; flip < 2; flip++)
    for (int t = 0; t < THEME_COUNT; t++) {
      int u = (t + 1) % THEME_COUNT;
      if (lcd(t) && lcd(u)) continue;
      n++;
      UiState sa = base(14, 58, 50), sb = base(14, 58, 50);
      sa.theme = t;
      sb.theme = u;
      uiScrollHw = nullptr;
      uiBlit = nullptr;
      uiBegin(a); uiRenderClock(sa);
      auto t0 = std::chrono::steady_clock::now();
      uiBegin(b); uiRenderClock(sb);
      tFull += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
      for (auto &px : p->ram) px = 0xA5A5;  // lixo, como a RAM do painel ao ligar
      p->flip = flip; p->sad = 0; p->blitBytes = p->cmds = p->bad = 0; p->badAt = -1; p->mid = p->finished = false;
      p->A = a; p->B = b;
      p->clearMargin();
      uiScrollHw = simScroll;
      uiBlit = simBlit;
      uiBegin(p);
      uiRenderClock(sa);
      bool okA = true;
      for (int v = 0; v < 240; v++) for (int x = 0; x < 240; x++) okA &= p->view(x, v) == a->px[v * 240 + x];
      uiInvalidateSlide();
      t0 = std::chrono::steady_clock::now();
      uiRenderClock(sb);
      tSlide += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
      p->check(0, true);
      uiRenderClock(sb);  // quadro incremental depois da troca: nada muda
      p->check(0, true);
      cmds += p->cmds; bytes += p->blitBytes;
      if (!okA || p->bad || !p->finished || p->sad || uiScrollActive() || p->cmds < 20) {
        printf("rolagem %s%s -> %s: %ld pixels errados (1o em offset %ld), %ld comandos, antes ok=%d, fim=%d, sad=%d, ativa=%d\n", flip ? "girado " : "", uiFaceName(t), uiFaceName(u), p->bad, p->badAt, p->cmds, okA, p->finished, p->sad, uiScrollActive());
        fails++;
      }
    }
  uiScrollHw = nullptr;
  uiBlit = nullptr;
  if (!fails) printf("troca por rolagem de hardware: ok (%d trocas, as duas orientações); em media %ld comandos de rolagem e %ld KB no SPI por troca; CPU de desenho %ld,%ld vezes um desenho completo\n", n, cmds / n, bytes / n / 1024, (long)(tSlide / tFull * 10) / 10, (long)(tSlide / tFull * 10) % 10);
  delete p; delete a; delete b;
  return fails;
}

// Rodízio entre pacotes (globo e gato-soneca têm texto overlay, koi e odisseia não): ao trocar de pacote o motor recarrega e
// o primeiro quadro é completo; os incrementais seguintes (cada área suja desenhada em faixas, com as camadas fora da faixa
// puladas, e o texto da hora com troca de minuto no meio) têm que dar o mesmo desenho completo, sem rastro do anterior.
static bool carregaPacote(const char *id) {
  char path[96], err[96];
  snprintf(path, sizeof path, "../faces/%s.json", id);
  FILE *fp = fopen(path, "rb");
  if (!fp) return false;
  std::string j;
  char b[4096];
  size_t n;
  while ((n = fread(b, 1, sizeof b, fp)) > 0) j.append(b, n);
  fclose(fp);
  return !j.empty() && facePackLoad((char *)j.c_str(), j.size(), err, sizeof err);
}
static int checkRodizioPacotes() {
  static const char *ids[] = {"globo", "koi", "odisseia-estelar", "gato-soneca", "globo", "koi"};
  int fails = 0, trocas = 0;
  Frame *inc = new Frame(), *fresh = new Frame();
  UiState s = base(14, 37, 0);
  s.theme = THEME_PACK;
  uiBlit = nullptr;
  for (const char *id : ids) {
    if (!carregaPacote(id)) { printf("rodizio de pacotes: %s não carregou\n", id); fails++; continue; }
    trocas++;
    s.ms = 0;
    s.now.tm_min = 37;
    uiBegin(inc);
    facePackRender(s, true);
    int diff = 0;
    for (int k = 1; k <= 60; k++) {
      s.ms = k * 100;
      if (k == 30) s.now.tm_min = 38;
      uiBegin(inc);
      facePackRender(s, false);
      uiBegin(fresh);
      facePackRender(s, true);
      diff += memcmp(inc->px, fresh->px, sizeof inc->px) != 0;
    }
    if (diff) { printf("rodizio de pacotes: %s: %d de 60 quadros incrementais diferentes do completo\n", id, diff); fails++; }
  }
  facePackUnload();
  if (!fails) printf("rodizio de pacotes (globo, koi, odisseia, gato-soneca, globo, koi): ok (%d trocas, incremental igual ao completo em 60 quadros cada, troca de minuto no 30o)\n", trocas);
  delete inc; delete fresh;
  return fails;
}

// Troca LCD retrô <-> Previsão LCD (ui.cpp, lcdFade): a moldura tem que ficar parada. Em todo quadro da
// transição, os pixels fora do miolo (x 10..229, y 28..207) e dos rótulos de fora (y < 24 e y >= 210) são os
// de antes (que são os mesmos do mostrador novo: a moldura é idêntica nos dois); no fim, a tela é igual a
// um desenho do zero do mostrador novo (nada sobra do anterior). Grava os quadros em out/inc_segmentos_*.raw.
static std::vector<std::vector<uint16_t>> segmentos;
static Frame *segmentosF, *segmentosA;
static long segmentosBad;  // pixels da moldura diferentes do início, em qualquer faixa desenhada
static bool lcdMoldura(int x, int y);
static void segmentosFaixa() {
  for (int i = 0; i < 240 * 240; i++) segmentosBad += lcdMoldura(i % 240, i / 240) && segmentosF->px[i] != segmentosA->px[i];
}
static void segmentosHook() {
  if (segmentos.empty() || memcmp(segmentos.back().data(), segmentosF->px, sizeof segmentosF->px))
    segmentos.emplace_back(segmentosF->px, segmentosF->px + 240 * 240);  // quadros repetidos (espera) não contam
}
static bool lcdMoldura(int x, int y) {
  return !(y < 24 || y >= 210 || (x >= 10 && x < 230 && y >= 28 && y < 208));
}
static int checkLcdCurtain() {
  int fails = 0;
  Frame *f = new Frame(), *a = new Frame(), *b = new Frame();
  segmentosF = f;
  segmentosA = a;
  // os dois sentidos entre LCD retrô e Previsão LCD (as prévias da troca), o Mundo com cada um deles e o Mundo relógio
  static const int8_t PAR[5][2] = {{THEME_LCD, THEME_FORECAST_LCD}, {THEME_FORECAST_LCD, THEME_LCD}, {THEME_LCD, THEME_WORLD}, {THEME_WORLD, THEME_FORECAST_LCD}, {THEME_WORLD, THEME_WORLD_WATCH}};
  static const char *const NOME[5] = {"lcd_previsao-lcd", "previsao-lcd_lcd", "lcd_mundo", "mundo_previsao-lcd", "mundo_mundo-relogio"};
  for (int dir = 0; dir < 5; dir++) {
    int from = PAR[dir][0], to = PAR[dir][1];
    UiState sa = base(14, 58, 50), sb = sa;
    sa.theme = from;
    sb.theme = to;
    uiBegin(a); uiRenderClock(sa);
    uiBegin(b); uiRenderClock(sb);
    uiBegin(f); uiRenderClock(sa);
    segmentos.clear();
    segmentosHook();
    segmentosBad = 0;
    uiFrameHook = segmentosFaixa;  // a cada faixa desenhada
    uiStepHook = segmentosHook;    // a cada quadro da troca
    uiInvalidateSlide();
    uiRenderClock(sb);
    uiFrameHook = nullptr;
    uiStepHook = nullptr;
    long moldura = segmentosBad, sobra = 0;
    for (int i = 0; i < 240 * 240; i++) {
      sobra += f->px[i] != b->px[i];
      moldura += lcdMoldura(i % 240, i / 240) && a->px[i] != b->px[i];  // moldura dos dois mostradores idêntica
    }
    bool ok = !moldura && !sobra && segmentos.size() >= 12;
    printf("segmentos %s -> %s: %s (%zu quadros, %ld pixels da moldura mudaram, %ld pixels sobrando)\n", uiFaceName(from), uiFaceName(to), ok ? "ok" : "FALHOU", segmentos.size(), moldura, sobra);
    fails += !ok;
    for (size_t k = 0; k < segmentos.size(); k++) {
      Frame q;
      memcpy(q.px, segmentos[k].data(), sizeof q.px);
      char n[64];
      snprintf(n, sizeof n, "inc_segmentos_%s_%02zu", NOME[dir], k);
      save(q, n);
    }
    uiRenderClock(sb);  // quadro incremental depois da troca: nada muda
    long depois = 0;
    for (int i = 0; i < 240 * 240; i++) depois += f->px[i] != b->px[i];
    if (depois) printf("segmentos %s -> %s: FALHOU no quadro seguinte à troca (%ld pixels diferentes)\n", uiFaceName(from), uiFaceName(to), depois);
    fails += depois != 0;
  }
  delete f; delete a; delete b;
  return fails;
}

// Troca de tela: cada mostrador -> Pomodoro e Pomodoro -> cada mostrador tem que dar o mesmo que desenhar
// a tela nova numa tela limpa. Até a 1.19 o Pomodoro e o 11º mostrador tinham o mesmo número de tela e a
// troca entre eles não limpava: um aparecia por cima do outro.
static int checkTransitions(const UiState &pomo) {
  int fails = 0;
  Frame *a = new Frame(), *b = new Frame();
  for (int t = 0; t < THEME_COUNT; t++) {
    UiState c = base(14, 58, 50);
    c.theme = t;
    for (int dir = 0; dir < 2; dir++) {  // 0: mostrador -> Pomodoro; 1: Pomodoro -> mostrador
      uiBegin(a);
      if (dir == 0) { uiRenderClock(c); uiRenderPomodoro(pomo); } else { uiRenderPomodoro(pomo); uiRenderClock(c); }
      uiBegin(b);
      if (dir == 0) uiRenderPomodoro(pomo); else uiRenderClock(c);
      int diff = 0;
      for (int i = 0; i < 240 * 240; i++) diff += a->px[i] != b->px[i];
      if (diff) {
        printf("troca %-22s %s: %d pixels sobrando da tela anterior\n", uiFaceName(t), dir ? "<- Pomodoro" : "-> Pomodoro", diff);
        fails++;
      }
    }
  }
  if (!fails) printf("troca mostrador <-> Pomodoro: ok (%d mostradores, nos dois sentidos)\n", THEME_COUNT);
  delete a;
  delete b;
  return fails;
}

// Sequência incremental vs. desenho do zero
static int checkIncremental(const char *name, UiState s, bool pomo) {
  Frame *inc = new Frame();
  uiBegin(inc);
  std::vector<uint32_t> log;
  std::vector<uint16_t> before(240 * 240);
  long flicker = 0;
  for (int step = 0; step < 140; step++) {
    memcpy(before.data(), inc->px, sizeof inc->px);
    log.clear();
    inc->log = step ? &log : nullptr;  // o primeiro desenho é a tela inteira: não conta
    if (pomo) {
      s.remainingMs = s.remainingMs > 1000 ? s.remainingMs - 1000 : 0;
      s.ms += 100;
      if (step == 20) s.celebrate = true;          // fase terminou: animação de fim
      if (step == 47) s.celebrate = false;
      if (step == 55) s.activity = ACT_CODE;       // troca de atividade no meio do foco
      if (step == 70) s.running = !s.running;      // pausa no meio
      if (step == 90) s.running = !s.running;
      if (step == 100) { s.cycleDone++; }          // ciclo avança
    } else {
      if (s.theme == THEME_PACK || s.theme == THEME_TOMATO) s.ms += 100;  // sprites animados (pacotes, Tomatinho) andam com o relógio em ms
      if (++s.now.tm_sec >= 60) { s.now.tm_sec = 0; if (++s.now.tm_min >= 60) { s.now.tm_min = 0; s.now.tm_hour = (s.now.tm_hour + 1) % 24; } }
      if (step == 50) { s.wx.t = 9.6f; s.wx.code = 63; s.wx.tmin = 7; s.wx.tmax = 12; s.wx.version++; }
      if (step == 80) s.today++;
      if (step == 100) { s.now.tm_wday = (s.now.tm_wday + 1) % 7; s.now.tm_mday++; }
      if (step == 110) { s.weatherOn = false; }
      if (step == 125) s.today = s.dailyGoal;      // meta batida: tomate comemorando
    }
    if (pomo) uiRenderPomodoro(s);
    else uiRenderClock(s);
    std::set<uint32_t> flash;
    for (uint32_t e : log) {
      uint32_t i = e >> 16;
      uint16_t c = e & 0xFFFF;
      if (c != before[i] && c != inc->px[i]) flash.insert(i);
    }
    flicker += flash.size();
  }
  inc->log = nullptr;
  Frame *fresh = new Frame();
  uiBegin(fresh);
  if (pomo) uiRenderPomodoro(s);
  else uiRenderClock(s);
  int diff = 0, x0 = 240, y0 = 240, x1 = -1, y1 = -1;
  for (int i = 0; i < 240 * 240; i++)
    if (inc->px[i] != fresh->px[i]) {
      diff++;
      int x = i % 240, y = i / 240;
      if (x < x0) x0 = x; if (y < y0) y0 = y; if (x > x1) x1 = x; if (y > y1) y1 = y;
    }
  printf("%-22s %s (%d pixels diferentes, %ld pixels piscando)", name, diff ? "FALHOU" : "ok", diff, flicker);
  if (diff) printf("  area x %d-%d, y %d-%d", x0, x1, y0, y1);
  printf("\n");
  char n[64];
  snprintf(n, sizeof n, "inc_%s", name);
  save(*inc, n);
  snprintf(n, sizeof n, "fresh_%s", name);
  save(*fresh, n);
  delete inc;
  delete fresh;
  return diff;
}

// Pacotes de mostrador (faces/*.json na raiz do repositório): prévia em out/pack-<id>.raw e
// o mesmo teste de redesenho dos mostradores embutidos.
// idioma das prévias traduzidas: 1 a 5 do firmware, 6 a 8 dos pacotes zh, ko e tr; 0 volta ao português e fecha o pacote
extern const char *langPackSimFile;
static const char *const PL[] = {"en", "es", "de", "ru", "fr", "zh", "ko", "tr"};
static void idiomaPrevia(uint8_t l) {
  langPackClose();
  langPackSimFile = l == 6 ? "out/lang-zh.pack" : l == 7 ? "out/lang-ko.pack" : l == 8 ? "out/lang-tr.pack" : nullptr;
  if (langPackSimFile && !langPackOpen()) printf("prévia: %s não abriu\n", langPackSimFile);
  uiSetLang(l > 5 ? LANG_PACK : l);
}
static int testPackages(const UiState &pomo) {
  int fails = 0, packs = 0;
  DIR *dir = opendir("../faces");
  struct dirent *e;
  while (dir && (e = readdir(dir))) {
    size_t n = strlen(e->d_name);
    if (n < 6 || strcmp(e->d_name + n - 5, ".json") || !strcmp(e->d_name, "catalog.json")) continue;
    char path[160];
    snprintf(path, sizeof path, "../faces/%s", e->d_name);
    FILE *fp = fopen(path, "rb");
    if (!fp) continue;
    static char buf[24577];
    size_t len = fread(buf, 1, sizeof buf - 1, fp);
    fclose(fp);
    buf[len] = 0;
    char err[96];
    if (!facePackLoad(buf, len, err, sizeof err)) {
      printf("%-22s ERRO: %s\n", e->d_name, err);
      fails++;
      continue;
    }
    char name[48];
    snprintf(name, sizeof name, "pack-%s", facePackId());
    UiState st = base(14, 37, 24);
    st.theme = THEME_PACK;
    shot(name, st, false);
    {  // prévias traduzidas do pacote: grava só quando os pixels diferem do padrão (pt)
      static Frame refP, langP;
      uiBegin(&refP);
      uiRenderClock(st);
      for (uint8_t l = 1; l <= sizeof PL / sizeof PL[0]; l++) {
        idiomaPrevia(l);
        uiBegin(&langP);
        uiRenderClock(st);
        if (memcmp(langP.px, refP.px, sizeof refP.px) != 0) {
          char dirP[64], outP[128];
          simMkdir("out/i18n");
          snprintf(dirP, sizeof dirP, "out/i18n/%s", PL[l - 1]);
          simMkdir(dirP);
          snprintf(outP, sizeof outP, "%s/%s.raw", dirP, name);
          FILE *of = fopen(outP, "wb");
          if (of) { fwrite(langP.px, 2, 240 * 240, of); fclose(of); }
        }
      }
      idiomaPrevia(0);
    }
    if (strstr(buf, "\"frames\"") || strstr(buf, "\"glow\"")) {  // sprite animado: alguns quadros da animação para conferir
      for (int k = 1; k <= 3; k++) {
        char fn[64];
        UiState a = st;
        a.ms = k * (strstr(buf, "\"glow\"") ? 600 : 170);
        snprintf(fn, sizeof fn, "%s-q%d", name, k);
        shot(fn, a, false);
      }
    }
    UiState t = base(14, 58, 50);
    t.theme = THEME_PACK;
    fails += checkIncremental(name, t, false) != 0;
    facePackUnload();
    packs++;
  }
  if (dir) closedir(dir);
  if (!packs) {  // pasta ilegível não pode passar como "nenhum pacote, nenhum erro"
    printf("pacotes: ERRO, nenhum lido de ../faces\n");
    fails++;
  }
  (void)pomo;
  return fails;
}


// Modelos do editor de mostrador do painel (web/editor.js): out/editor-modelos.txt (sim/editor_modelos.cjs) traz cada
// combinação de modelo, conteúdo e fonte com o texto mais largo. Desenhada pelo motor de verdade às 23:59 com -13°,
// nenhum pixel pode sair das vagas do modelo: é o que confere a tabela de tamanhos do editor.
static int testEditorModels() {
  FILE *fp = fopen("out/editor-modelos.txt", "rb");
  if (!fp) {
    printf("editor: ERRO, out/editor-modelos.txt ausente (node editor_modelos.cjs)\n");
    return 1;
  }
  int fails = 0, n = 0;
  static char line[8192];
  while (fgets(line, sizeof line, fp)) {
    char *tab = strchr(line, '\t');
    if (!tab) continue;
    *tab = 0;
    char *json = tab + 1;
    int box[4][4], nb = 0;
    for (char *p = line; p && nb < 4; p = strchr(p, ';') ? strchr(p, ';') + 1 : nullptr)
      if (sscanf(p, "%d,%d,%d,%d", &box[nb][0], &box[nb][1], &box[nb][2], &box[nb][3]) == 4) nb++;
    char err[96];
    if (!facePackLoad(json, strlen(json), err, sizeof err)) {
      printf("editor %-26s ERRO: %s\n", facePackId(), err);
      fails++;
      continue;
    }
    UiState st = base(23, 59, 0);
    st.wx.t = -12.6f;  // "-13°": a temperatura mais larga
    st.theme = THEME_PACK;
    Frame *f = new Frame();
    uiBegin(f);
    uiRenderClock(st);
    int out = 0, ox = 0, oy = 0, ink = 0;
    for (int y = 0; y < 240; y++)
      for (int x = 0; x < 240; x++) {
        if (!f->px[y * 240 + x]) continue;
        ink++;
        bool in = false;
        for (int b = 0; b < nb && !in; b++)
          in = x >= box[b][0] && y >= box[b][1] && x < box[b][0] + box[b][2] && y < box[b][1] + box[b][3];
        if (!in && !out++) { ox = x; oy = y; }
      }
    if (out || !ink) {
      printf("editor %-26s ERRO: %d pixels fora das vagas (o primeiro em %d,%d)%s\n", facePackId(), out, ox, oy, ink ? "" : ", tela vazia");
      fails++;
    }
    delete f;
    facePackUnload();
    n++;
  }
  fclose(fp);
  printf("editor: %d modelos desenhados dentro das vagas%s\n", n, fails ? " (com erros)" : "");
  return fails + !n;
}

// Limites dos sprites animados: cada JSON inválido precisa ser recusado com mensagem; os válidos, aceitos
static int testSpriteLimits() {
  int fails = 0;
  auto frames = [](int n, int w, int h) {
    std::string r = "[";
    for (int k = 0; k < n; k++) {
      r += k ? ",[" : "[";
      for (int y = 0; y < h; y++) r += (y ? ",\"" : "\"") + std::string(w, k & 1 ? 'a' : 'b') + "\"";
      r += "]";
    }
    return r + "]";
  };
  auto pack = [&](const std::string &spr, int fmt = 1) {
    return "{\"format\":" + std::to_string(fmt) + ",\"sprites\":{" + spr + "},\"layers\":[{\"type\":\"rect\",\"w\":10,\"h\":10}]}";
  };
  auto sp = [&](const char *name, const std::string &fr, const char *extra = "") {
    return std::string("\"") + name + "\":{\"pal\":{\"a\":\"#fff\",\"b\":\"#f00\"},\"frames\":" + fr + extra + "}";
  };
  auto textos = [](int n, int tam) {
    std::string r = "{\"format\":2,\"layers\":[";
    for (int i = 0; i < n; i++) {
      auto s = [&](int k) {
        char p[8];
        snprintf(p, sizeof p, "%03d_", i * 3 + k);
        return (std::string(p) + std::string(tam, 'a' + (i + k) % 26)).substr(0, tam);
      };
      r += std::string(i ? "," : "") + "{\"type\":\"text\",\"text\":{\"pt\":\"" + s(0) + "\",\"en\":\"" + s(1) + "\",\"es\":\"" + s(2) + "\"}}";
    }
    return r + "]}";
  };
  struct { const char *nome; std::string json; bool ok; } T[] = {
    {"8 quadros 32x32", pack(sp("s", frames(8, 32, 32))), true},
    {"9 quadros", pack(sp("s", frames(9, 8, 8))), false},
    {"fps 11", pack(sp("s", frames(2, 8, 8), ",\"fps\":11")), false},
    {"fps 0", pack(sp("s", frames(2, 8, 8), ",\"fps\":0")), false},
    {"fps 10", pack(sp("s", frames(2, 8, 8), ",\"fps\":10")), true},
    {"largura diferente", pack(sp("s", "[[\"aa\",\"bb\"],[\"aaa\",\"bbb\"]]")), false},
    {"altura diferente", pack(sp("s", "[[\"aa\",\"bb\"],[\"aa\"]]")), false},
    {"33x33", pack(sp("s", frames(2, 33, 33))), false},
    {"total > 6144 bytes", pack(sp("a", frames(8, 32, 32)) + "," + sp("b", frames(8, 32, 32))), false},
    {"frames vazio", pack(sp("s", "[]")), false},
    // formato 2 (1.26.0): até 16 quadros e 8.192 B crus; fps continua até 10 (o relógio desenha a 10 Hz)
    {"f2 16 quadros", pack(sp("s", frames(16, 8, 8)), 2), true},
    {"f2 17 quadros", pack(sp("s", frames(17, 8, 8)), 2), false},
    {"f2 fps 11", pack(sp("s", frames(2, 8, 8), ",\"fps\":11"), 2), false},
    {"f2 16 quadros 31x32", pack(sp("s", frames(16, 31, 32)), 2), true},
    {"f2 total > 8192 bytes", pack(sp("a", frames(16, 32, 32)) + "," + sp("b", frames(1, 8, 8)), 2), false},
    {"f2 sem novidade", pack(sp("s", frames(2, 8, 8)), 2), true},
    {"f1 16 quadros", pack(sp("s", frames(16, 8, 8))), false},
    {"f1 7 KB crus", pack(sp("a", frames(8, 32, 32)) + "," + sp("b", frames(8, 24, 24))), false},
    {"formato 3", pack(sp("s", frames(2, 8, 8)), 3), false},
    // arquivo acima de 16 KB (a 1.25.0 recusa): só no formato 2
    {"f1 arquivo 17 KB", "{\"format\":1,\"desc\":\"" + std::string(17000, 'x') + "\",\"layers\":[{\"type\":\"rect\",\"w\":10,\"h\":10}]}", false},
    {"f2 arquivo 17 KB", "{\"format\":2,\"desc\":\"" + std::string(17000, 'x') + "\",\"layers\":[{\"type\":\"rect\",\"w\":10,\"h\":10}]}", true},
    // textos: até 47 B por texto (cabe em char txt[48]) e 1.536 B no pool do pacote
    {"texto 47 B", "{\"format\":2,\"layers\":[{\"type\":\"text\",\"text\":\"" + std::string(47, 'x') + "\"}]}", true},
    {"texto 48 B", "{\"format\":2,\"layers\":[{\"type\":\"text\",\"text\":\"" + std::string(48, 'x') + "\"}]}", false},
    {"48 textos <= 1536 B", textos(48, 9), true},
    {"48 textos > 1536 B", textos(48, 11), false},
    {"48 textos 125 B", textos(48, 125), false},
  };
  for (auto &t : T) {
    char err[96] = "";
    bool ok = facePackLoad((char *)t.json.c_str(), t.json.size(), err, sizeof err);
    if (ok) facePackUnload();
    if (ok != t.ok) { printf("sprite %-20s FALHOU (%s)\n", t.nome, ok ? "aceito" : err); fails++; }
    else printf("sprite %-20s ok%s%s\n",t.nome, ok ? "" : ": ", ok ? "" : err);
  }
  // Fronteira do teto público (tamanho cru: 4 + 15 cores x 2 + quadros x (w x h + 1) / 2 por sprite): 6.144 B
  // passam, 6.145 B não. Três sprites com o total exato, achados por busca (com dois, 6.145 não tem combinação).
  static int quadros[4097][3];  // bytes dos quadros (nf x (w x h + 1) / 2) -> um nf, w, h que dá esse valor
  for (int nf = 1; nf <= 8; nf++)
    for (int h = 1; h <= 32; h++)
      for (int w = 1; w <= 32; w++) {
        int *q = quadros[nf * ((w * h + 1) / 2)];
        if (!q[0]) q[0] = nf, q[1] = w, q[2] = h;
      }
  auto um = [&](const char *nome, int b) { return sp(nome, frames(quadros[b][0], quadros[b][1], quadros[b][2])); };
  for (int alvo : {6144, 6145, 8192, 8193}) {
    const int fmt = alvo > 6145 ? 2 : 1, teto = fmt == 1 ? 6144 : 8192;
    std::string achado;
    for (int a = 4096; a >= 1 && achado.empty(); a--)
      for (int b = 1; b <= 4096 && quadros[a][0] && achado.empty(); b++) {
        int c = alvo - 3 * 34 - a - b;
        if (quadros[b][0] && c >= 1 && c <= 4096 && quadros[c][0]) achado = pack(um("a", a) + "," + um("b", b) + "," + um("c", c), fmt);
      }
    char err[96] = "";
    bool ok = !achado.empty() && facePackLoad((char *)achado.c_str(), achado.size(), err, sizeof err);
    if (ok) facePackUnload();
    if (achado.empty() || ok != (alvo == teto)) { printf("sprite teto %d B          FALHOU (%s)\n", alvo, achado.empty() ? "sem combinacao" : ok ? "aceito" : err); fails++; }
    else printf("sprite teto %d B          ok%s%s\n", alvo, ok ? "" : ": ", ok ? "" : err);
  }
  return fails;
}

// "when" sem clima (sem Wi-Fi, API fora, hora ainda não sincronizada): day/night caem no 6h-18h e rain/dry em "seco",
// sem ler dado ausente. Usa o quartinho da galeria, que muda a janela e o fundo conforme o clima.
// Chave Animação desligada (uiAnimPaused, também com a tela apagada): a Previsão desenha o quadro fixo e não muda
// mais nenhum pixel com o relógio andando; ligada de novo, os ícones voltam a se mexer.
static int testAnimacaoDesligada() {
  int fails = 0;
  Frame *a = new Frame(), *b = new Frame();
  UiState s = base(14, 37, 0);
  s.theme = THEME_FORECAST;
  s.wx.d[0].code = 0; s.wx.d[1].code = 61; s.wx.d[2].code = 95; s.wx.d[3].code = 71; s.wx.d[4].code = 45;
  uiAnimPaused = true;
  s.ms = 0;
  uiBegin(a); uiRenderClock(s);
  memcpy(b->px, a->px, sizeof a->px);
  int mudou = 0;
  for (int k = 1; k <= 60; k++) {  // 9 s
    s.ms = k * 150;
    uiBegin(a); uiRenderClock(s);
    mudou += memcmp(a->px, b->px, sizeof a->px) != 0;
  }
  if (mudou) { printf("animação desligada FALHOU: a Previsão mudou em %d de 60 passos\n", mudou); fails++; }
  s.wx.version++;  // desenho completo com a chave desligada: igual ao primeiro quadro fixo
  uiBegin(a); uiRenderClock(s);
  if (memcmp(a->px, b->px, sizeof a->px)) { printf("animação desligada FALHOU: o quadro fixo mudou num desenho completo\n"); fails++; }
  uiAnimPaused = false;
  int anda = 0;
  for (int k = 61; k <= 80; k++) {
    s.ms = k * 150;
    uiBegin(a); uiRenderClock(s);
    anda += memcmp(a->px, b->px, sizeof a->px) != 0;
  }
  if (!anda) { printf("animação desligada FALHOU: ligada de novo, os ícones não voltaram a se mexer\n"); fails++; }
  delete a; delete b;
  if (!fails) printf("animação desligada: Previsão parada no quadro fixo por 9 s e de volta ao ligar: ok\n");
  return fails;
}

static int testSemClima() {
  int fails = 0;
  FILE *fp = fopen("../faces/quartinho.json", "rb");
  if (!fp) { printf("sem clima: faces/quartinho.json ausente\n"); return 1; }
  static char orig[24577], buf[24577];
  size_t len = fread(orig, 1, sizeof orig - 1, fp);
  fclose(fp);
  orig[len] = 0;
  char err[96];
  auto render = [&](UiState st, Frame *f) {
    memcpy(buf, orig, len + 1);
    bool ok = facePackLoad(buf, len, err, sizeof err);
    if (ok) { uiBegin(f); facePackRender(st, true); }
    facePackUnload();
    return ok;
  };
  // compara só a cena (y < 180): a hora de baixo muda com o relógio de cada caso
  Frame *dia = new Frame(), *noite = new Frame(), *semHora = new Frame(), *apiFora = new Frame(), *chuva = new Frame(), *tmp = new Frame();
  UiState s = base(12, 0, 0);
  s.theme = THEME_PACK;
  s.ms = 500;
  s.weatherOn = false;  // sem clima: vale a hora
  s.wx.ok = false;
  bool ok = render(s, dia);
  s.now.tm_hour = 23;
  ok = ok && render(s, noite);
  UiState h = base(23, 0, 0);  // hora não sincronizada: day (padrão do firmware)
  h.theme = THEME_PACK; h.ms = 500; h.weatherOn = false; h.wx.ok = false; h.timeOk = false;
  ok = ok && render(h, semHora);
  UiState a = base(12, 0, 0);  // clima ligado mas a API não respondeu
  a.theme = THEME_PACK; a.ms = 500; a.weatherOn = true; a.wx.ok = false;
  ok = ok && render(a, apiFora);
  UiState c = base(12, 0, 0);  // clima ok, chovendo, de dia
  c.theme = THEME_PACK; c.ms = 500; c.weatherOn = true; c.wx.ok = true; c.wx.day = true; c.wx.code = 61;
  ok = ok && render(c, chuva);
  UiState d = c;  // clima ok, seco, de dia: igual ao sem clima ao meio-dia
  d.wx.code = 0;
  ok = ok && render(d, tmp);
  if (!ok) { printf("sem clima FALHOU: pacote recusado (%s)\n", err); fails++; }
  else {
    if (!memcmp(dia->px, noite->px, 180 * 240 * 2)) { printf("sem clima FALHOU: meio-dia e 23h iguais\n"); fails++; }
    if (memcmp(dia->px, apiFora->px, 180 * 240 * 2)) { printf("sem clima FALHOU: API fora deveria cair no horario (dia)\n"); fails++; }
    if (memcmp(dia->px, semHora->px, 180 * 240 * 2)) { printf("sem clima FALHOU: hora nao sincronizada deveria valer dia\n"); fails++; }
    if (!memcmp(dia->px, chuva->px, 180 * 240 * 2)) { printf("sem clima FALHOU: chuva nao mudou a janela\n"); fails++; }
    if (memcmp(dia->px, tmp->px, 180 * 240 * 2)) { printf("sem clima FALHOU: clima seco de dia deveria igualar o sem clima ao meio-dia\n"); fails++; }
  }
  if (!fails) printf("sem clima: ok (API fora e hora nao sincronizada caem no horario 6h-18h; chuva muda a janela; seco = sem clima)\n");
  delete dia; delete noite; delete semHora; delete apiFora; delete chuva; delete tmp;
  return fails;
}

// Texto que corre (fonte pixel com "scroll"): anda e volta, nunca sai da janela, texto que cabe fica parado e o desenho
// incremental é igual ao completo, com e sem as faixas do overlay e nos três alinhamentos.
static int testTextoCorre() {
  int fails = 0;
  char err[96];
  static const char *const AL[3] = {"left", "center", "right"};
  static const int X[3] = {40, 105, 170};  // a mesma janela: 40 a 169
  for (int ov = 0; ov < 2; ov++)
    for (int a = 0; a < 3; a++)
      for (int cabe = 0; cabe < 2; cabe++) {
        std::string js = std::string(R"({"format":2,"bg":"#102030","layers":[{"type":"rect","x":0,"y":96,"w":240,"h":30,"color":"#203040"},)") +
                         (ov ? R"({"type":"text","x":20,"y":20,"font":"outfit","size":50,"overlay":true,"text":"{HH}:{MM}"},)" : "") +
                         R"({"type":"text","y":100,"font":"pixel","size":2,"scroll":130,"color":"#ffffff","align":")" + AL[a] + R"(","x":)" + std::to_string(X[a]) +
                         R"(,"text":")" + (cabe ? "CURTO" : "UMA FRASE LONGA QUE NAO CABE") + R"("}]})";
        if (!facePackLoad((char *)js.c_str(), js.size(), err, sizeof err)) { printf("texto que corre: recusado (%s)\n", err); return 1; }
        Frame *inc = new Frame(), *fresh = new Frame();
        UiState s = base(14, 37, 0);
        s.theme = THEME_PACK;
        s.ms = 0;
        uiBegin(inc);
        facePackRender(s, true);
        int diff = 0, fora = 0, mudou = 0;
        uint16_t ini[240 * 30], fundo = uiRgb(0x20, 0x30, 0x40);
        memcpy(ini, inc->px + 96 * 240, sizeof ini);
        for (int k = 1; k <= 300; k++) {
          s.ms = k * 70;
          uiBegin(inc);
          facePackRender(s, false);
          uiBegin(fresh);
          facePackRender(s, true);
          if (memcmp(inc->px, fresh->px, sizeof inc->px)) diff++;
          if (memcmp(ini, inc->px + 96 * 240, sizeof ini)) mudou++;
          for (int y = 96; y < 126; y++)
            for (int x = 0; x < 240; x++)
              if ((x < 40 || x >= 170) && inc->px[y * 240 + x] != fundo) fora++;
        }
        if (diff || fora || (cabe ? mudou != 0 : mudou < 100 || mudou == 300)) {
          printf("texto que corre FALHOU (%s, overlay %d, cabe %d): %d diferentes, %d px fora, mudou em %d de 300\n", AL[a], ov, cabe, diff, fora, mudou);
          fails++;
        }
        facePackUnload();
        delete inc;
        delete fresh;
      }
  for (const char *ruim : {R"("font":"outfit","scroll":100)", R"("font":"pixel","scroll":7)", R"("font":"pixel","scroll":241)", R"("font":"pixel","scroll":"x")"}) {
    std::string js = std::string(R"({"format":1,"layers":[{"type":"text","text":"A",)") + ruim + "}]}";
    err[0] = 0;
    if (facePackLoad((char *)js.c_str(), js.size(), err, sizeof err) || !strstr(err, "scroll")) { printf("texto que corre: %s devia ser recusado (%s)\n", ruim, err); fails++; }
    facePackUnload();
  }
  if (!fails) printf("texto que corre: ok (ida e volta dentro da janela, texto curto parado, incremental igual ao completo em 12 casos)\n");
  return fails;
}

// Texto "overlay" sobre sprites (formato 2): o desenho incremental (só o que mudou, em faixas) fica igual ao completo quadro
// a quadro, e os dígitos misturam a borda com o fundo. "world3d" (retirado da 1.26.0) é recusado com mensagem: um pacote
// de terceiros com cena 3D não pode ser aceito pela metade.
// Temperatura negativa nas fontes dos pacotes: o sinal de menos tem que aparecer (#243). Bebas, outfit e righteous só
// têm dígitos e ":" (o menos é um traço, com e sem overlay); geo desenha um traço e dseg acende o segmento do meio.
static int testMenosFontes() {
  int fails = 0;
  char err[96];
  static const char *const FONTE[5] = {"bebas", "outfit", "righteous", "geo", "dseg"};
  for (int f = 0; f < 5; f++)
    for (int ov = 0; ov < (f < 3 ? 2 : 1); ov++) {  // overlay só nas fontes suaves
      std::string js = std::string(R"({"format":2,"bg":"#000000","layers":[{"type":"text","x":120,"y":90,"font":")") + FONTE[f] +
                       R"(","size":60,"align":"center","color":"#ffffff","overlay":)" + (ov ? "true" : "false") + R"(,"text":"{TEMP}°"}]})";
      int branco[2] = {0, 0};
      for (int neg = 0; neg < 2; neg++) {
        UiState st = base(14, 37, 0);
        st.theme = THEME_PACK;
        st.wx.t = neg ? -5 : 5;
        Frame *fr = new Frame();
        if (!facePackLoad((char *)js.c_str(), js.size(), err, sizeof err)) { printf("menos %s: pacote recusado: %s\n", FONTE[f], err); delete fr; return 1; }
        uiBegin(fr);
        facePackRender(st, true);
        facePackUnload();
        for (int i = 0; i < 240 * 240; i++) branco[neg] += fr->px[i] == 0xFFFF;
        if (neg && ov == (f < 3)) {
          char n[32];
          snprintf(n, sizeof n, "menos_%s", FONTE[f]);
          save(*fr, n);
        }
        delete fr;
      }
      if (branco[1] - branco[0] < 40) {
        printf("menos %s (overlay %d) FALHOU: -5 tem %d pixels brancos e 5 tem %d (sem o traço do menos)\n", FONTE[f], ov, branco[1], branco[0]);
        fails++;
      }
    }
  if (!fails) printf("menos nas fontes dos pacotes (bebas, outfit e righteous com e sem overlay, geo, dseg): ok\n");
  return fails;
}

static int testOverlay() {
  int fails = 0;
  char err[96];
  const std::string fundo = R"({"format":2,"bg":"#102040","sprites":{"s":{"fps":4,"pal":{"a":"#e0a030","b":"#30a0e0"},"frames":[["aab","aab","bbb"],["baa","baa","bbb"]]}},"layers":[{"type":"circle","x":120,"y":120,"r":90,"color":"#2a5a8a"},{"type":"sprite","sprite":"s","size":8,"motion":{"period":4000,"keys":[{"t":0,"x":20,"y":40},{"t":2000,"x":180,"y":90},{"t":4000,"x":20,"y":40}]}})";
  const std::string texto = R"(,{"type":"text","x":120,"y":72,"font":"bebas","size":96,"align":"center","color":"#ecffff","overlay":true,"text":"{HH}:{MM}"}]})";
  {
    std::string j = fundo + texto;
    if (!facePackLoad((char *)j.c_str(), j.size(), err, sizeof err)) { printf("overlay sobre sprites FALHOU: %s\n", err); return 1; }
    Frame *inc = new Frame(), *fresh = new Frame();
    UiState s = base(14, 37, 0);
    s.theme = THEME_PACK;
    uiBegin(inc);
    facePackRender(s, true);
    int diff = 0;
    for (int k = 1; k <= 40; k++) {
      s.ms = k * 125;
      if (k == 20) s.now.tm_min = 38;
      uiBegin(inc);
      facePackRender(s, false);
      uiBegin(fresh);
      facePackRender(s, true);
      if (memcmp(inc->px, fresh->px, sizeof inc->px)) diff++;
    }
    facePackUnload();
    delete inc;
    delete fresh;
    if (diff) { printf("overlay incremental FALHOU: %d de 40 quadros diferentes do completo\n", diff); fails++; }
  }
  // fora dos dígitos o fundo fica igual; nos dígitos há tinta e borda misturada
  {
    std::string sem = fundo + "]}", com = fundo + texto;
    Frame *a = new Frame(), *b = new Frame();
    UiState st = base(14, 37, 0);
    st.theme = THEME_PACK;
    st.ms = 125;
    auto render = [&](const std::string &js, Frame *f) {
      bool ok = facePackLoad((char *)js.c_str(), js.size(), err, sizeof err);
      if (ok) { uiBegin(f); facePackRender(st, true); }
      facePackUnload();
      return ok;
    };
    int same = 0, changed = 0, blended = 0;
    uint16_t fg = uiRgb(236, 255, 255);
    if (render(sem, a) && render(com, b))
      for (int y = 72; y < 168; y++)
        for (int x = 15; x < 225; x++) {
          int i = y * 240 + x;
          if (a->px[i] == b->px[i]) same++;
          else { changed++; if (b->px[i] != fg) blended++; }
        }
    if (same < 100 || changed < 100 || blended < 10) { printf("overlay FALHOU: %d preservados, %d tinta, %d bordas (%s)\n", same, changed, blended, err); fails++; }
    delete a;
    delete b;
  }
  // "world3d" saiu do formato: recusado, com mensagem (túnel e corredor)
  const char *velhos[] = {
    R"({"format":2,"layers":[{"type":"world3d","geometry":"tunnel","fps":8,"speed":16,"colors":["#1188aa","#443399","#aa3366","#00bbaa"],"accent":"#ccffff"}]})",
    R"({"format":2,"layers":[{"type":"world3d","geometry":"grid","fps":8,"map":["########","#......#","#......#","#......#","#......#","#......#","#......#","########"],"period":4000,"camera":[{"t":0,"x":150,"y":150,"yaw":0},{"t":4000,"x":150,"y":150,"yaw":0}]}]})",
    R"({"format":1,"layers":[{"type":"world3d"}]})"};
  int n = 0;
  for (const char *js : velhos) {
    std::string j = js;
    err[0] = 0;
    bool ok = facePackLoad((char *)j.c_str(), j.size(), err, sizeof err);
    if (ok) facePackUnload();
    if (ok || !err[0]) { printf("world3d recusa %d FALHOU (%s)\n", n, ok ? "aceito" : "sem mensagem"); fails++; }
    n++;
  }
  if (!fails) printf("overlay: ok (incremental igual ao completo em 40 quadros, borda misturada, world3d recusado com mensagem)\n");
  return fails;
}

// Metadados longos ("name", "desc", "author", "id" no topo, acima de 64 B crus) são encurtados, nunca trocados por 'x',
// nos dois formatos; o corte não parte um escape \uXXXX nem um caractere UTF-8. Um texto longo continua recusado.
static int testMetaLonga() {
  int fails = 0;
  char err[96];
  const std::string camada = R"("layers":[{"type":"circle","x":120,"y":120,"r":90,"color":"#2a5a8a"}]})";
  const std::string desc = "Um lago visto de cima: koi sempre nadando de um lado ao outro, ondula\xC3\xA7\xC3\xB5" "es que derivam, a lua";
  // 'a' x 60 + escapes: o limite de 64 B cai no meio do segundo é (bytes 66..71)
  const std::string esc = std::string(60, 'a') + "\\u00e9\\u00e9\\u00e9 fim";
  const std::string nome = "Nome comprido de um pacote de terceiros que passa de sessenta e cinco bytes";
  for (int fmt = 1; fmt <= 2; fmt++) {
    std::string j = "{\"format\":" + std::to_string(fmt) + ",\"name\":\"" + nome + "\",\"author\":\"" + nome + "\",\"desc\":\"" + desc + "\"," + camada;
    if (!facePackLoad((char *)j.c_str(), j.size(), err, sizeof err)) { printf("meta longa f%d FALHOU: %s\n", fmt, err); fails++; continue; }
    std::string d = facePackDesc(), n = facePackName(), a = facePackAuthor(), id = facePackId();
    facePackUnload();
    if (d.find("xxxx") != std::string::npos || d.compare(0, 40, desc, 0, 40) || d.size() > 63) { printf("desc longa f%d FALHOU: \"%s\"\n", fmt, d.c_str()); fails++; }
    if (n.compare(0, 20, nome, 0, 20) || a.compare(0, 20, nome, 0, 20)) { printf("nome/autor longo f%d FALHOU: \"%s\" \"%s\"\n", fmt, n.c_str(), a.c_str()); fails++; }
    if (id.find("xxxx") != std::string::npos || id.compare(0, 4, "nome")) { printf("id do nome longo f%d FALHOU: \"%s\"\n", fmt, id.c_str()); fails++; }
    j = "{\"format\":" + std::to_string(fmt) + ",\"desc\":\"" + esc + "\"," + camada;
    if (!facePackLoad((char *)j.c_str(), j.size(), err, sizeof err)) { printf("desc com escape no corte f%d FALHOU: %s\n", fmt, err); fails++; continue; }
    d = facePackDesc();
    facePackUnload();
    if (d.compare(0, 60, std::string(60, 'a')) || d.find('x') != std::string::npos) { printf("desc com escape f%d FALHOU: \"%s\"\n", fmt, d.c_str()); fails++; }
  }
  // "desc" repetida 200 vezes com valores longos distintos: só a 1ª é encurtada, as outras voltam ao 'x' (que deduplica
  // no StringPool), então o pico da leitura não cresce com o número de repetições
  {
    std::string j = "{\"format\":2";
    for (int k = 0; k < 200; k++) j += ",\"desc\":\"" + std::to_string(k) + std::string(70, 'd') + "\"";
    j += "," + camada;
    bool ok = facePackLoad((char *)j.c_str(), j.size(), err, sizeof err);
    std::string d = ok ? facePackDesc() : "";
    if (ok) facePackUnload();
    if (!ok || d.find('d') != std::string::npos) { printf("desc repetida FALHOU: %s \"%s\"\n", ok ? "encurtou repetida" : err, d.c_str()); fails++; }
  }
  // texto de camada longo continua recusado (só os metadados do topo são encurtados)
  std::string j = R"({"format":2,"layers":[{"type":"text","x":10,"y":10,"font":"bebas","size":24,"color":"#ffffff","text":")" + std::string(70, 'b') + "\"}]}";
  bool ok = facePackLoad((char *)j.c_str(), j.size(), err, sizeof err);
  if (ok) { facePackUnload(); printf("texto longo FALHOU: aceito\n"); fails++; }
  if (!fails) printf("meta longa: ok (nome, desc, autor e id encurtados sem 'x' nos formatos 1 e 2, corte fora do escape; repetida volta ao 'x'; texto longo recusado)\n");
  return fails;
}

// glifos da fonte 5x7 (a mesma que a Adafruit GFX usa), para conferir pixel a pixel
namespace glcd {
#include <glcdfont.c>
}
// Alemão na fonte pixel dos pacotes: glifos CP437, trema decomposto e medida por caracteres, não por bytes.
static int testAlemao() {
  int fails = 0;
  char err[96] = "";
  const std::string pacote =
    "{\"format\":2,\"bg\":\"#081018\",\"layers\":["
    "{\"type\":\"text\",\"x\":18,\"y\":28,\"font\":\"pixel\",\"size\":2,\"color\":\"#f3e7c9\",\"text\":\"M\xC3\xBCller Gr\xC3\xB6\xC3\x9F" "e\"},"
    "{\"type\":\"text\",\"x\":18,\"y\":58,\"font\":\"pixel\",\"size\":2,\"color\":\"#f3e7c9\",\"text\":\"\xC3\x84pfel \xC3\x96 \xC3\x9F \xC3\xA9 \xC3\xB1\"},"
    "{\"type\":\"text\",\"x\":18,\"y\":104,\"font\":\"pixel\",\"size\":3,\"color\":\"#70d6ff\",\"text\":\"trema: u\xCC\x88\"}]}";
  std::string js = pacote;
  if (!facePackLoad((char *)js.c_str(), js.size(), err, sizeof err)) {
    printf("alemao FALHOU ao carregar pacote: %s\n", err);
    fails++;
  } else {
    UiState st = base(14, 37, 0);
    st.theme = THEME_PACK;
    shot("idioma-de-pacote", st, false);
    facePackUnload();
  }

  auto inicio = [&](const char *texto) {
    std::string p = std::string("{\"format\":2,\"bg\":\"#081018\",\"layers\":[{\"type\":\"text\",\"x\":200,\"y\":20,\"font\":\"pixel\",\"size\":2,\"align\":\"right\",\"color\":\"#ffffff\",\"text\":\"") + texto + "\"}]}";
    Frame f;
    int x0 = 240;
    if (!facePackLoad((char *)p.c_str(), p.size(), err, sizeof err)) return -1;
    UiState st = base(14, 37, 0);
    st.theme = THEME_PACK;
    uiBegin(&f);
    facePackRender(st, true);
    facePackUnload();
    const uint16_t branco = uiRgb(255, 255, 255);
    for (int y = 0; y < 240; y++) for (int x = 0; x < 240; x++)
      if (f.px[y * 240 + x] == branco && x < x0) x0 = x;
    return x0;
  };
  int umlaut = inicio("M\xC3\xBCller"), ascii = inicio("Muller");
  if (umlaut != ascii || umlaut != 128) {
    printf("alemao FALHOU na largura: M\xC3\xBCller=%d, Muller=%d (esperado 128)\n", umlaut, ascii);
    fails++;
  }

  {  // legibilidade dos pontos do Ä/Ö no 5x7, tamanhos 1 e 2
    std::string t = "{\"format\":2,\"bg\":\"#081018\",\"layers\":["
      "{\"type\":\"text\",\"x\":12,\"y\":20,\"font\":\"pixel\",\"size\":1,\"color\":\"#ffffff\",\"text\":\"\xC3\x84\xC3\x96\xC3\x9C\xC3\xA4\xC3\xB6\xC3\xBC\xC3\x9F AOUaou\"},"
      "{\"type\":\"text\",\"x\":12,\"y\":50,\"font\":\"pixel\",\"size\":2,\"color\":\"#ffffff\",\"text\":\"\xC3\x84\xC3\x96\xC3\x9C\xC3\xA4\xC3\xB6\xC3\xBC\xC3\x9F\"},"
      "{\"type\":\"text\",\"x\":12,\"y\":90,\"font\":\"pixel\",\"size\":2,\"color\":\"#ffffff\",\"text\":\"AOUaou\"}]}";
    if (!facePackLoad((char *)t.c_str(), t.size(), err, sizeof err)) { printf("alemao tamanhos FALHOU: %s\n", err); fails++; }
    else { UiState st = base(14, 37, 0); st.theme = THEME_PACK; shot("idioma-de-tamanhos", st, false); facePackUnload(); }
  }
  {  // o que o cp437(true) protege: cada letra tem de sair com o glifo CP437 certo da fonte 5x7 (ß = 0xE1, não 0xE2);
     // Ä Ö Ü são a letra inteira na célula (o trema fica acima dela)
    struct { const char *utf8; uint8_t cp; } casos[] = {{"\xC3\xA4", 0x84}, {"\xC3\xB6", 0x94}, {"\xC3\xBC", 0x81}, {"\xC3\x84", 'A'},
                                                         {"\xC3\x96", 'O'}, {"\xC3\x9C", 'U'}, {"\xC3\x9F", 0xE1}, {"u\xCC\x88", 0x81}};
    std::string js = "{\"format\":2,\"bg\":\"#000000\",\"layers\":[";
    for (int i = 0; i < 8; i++)
      js += std::string(i ? "," : "") + "{\"type\":\"text\",\"x\":" + std::to_string(10 + 12 * i) + ",\"y\":10,\"font\":\"pixel\",\"size\":1,\"color\":\"#ffffff\",\"text\":\"" + casos[i].utf8 + "\"}";
    js += "]}";
    Frame f;
    if (!facePackLoad((char *)js.c_str(), js.size(), err, sizeof err)) { printf("alemao glifos FALHOU: %s\n", err); fails++; }
    else {
      UiState st = base(14, 37, 0);
      st.theme = THEME_PACK;
      uiBegin(&f);
      facePackRender(st, true);
      facePackUnload();
      const uint16_t branco = uiRgb(255, 255, 255);
      for (int i = 0; i < 8; i++)
        for (int c = 0; c < 5; c++)
          for (int r = 0; r < 7; r++) {
            bool aceso = f.px[(10 + r) * 240 + 10 + 12 * i + c] == branco, esperado = (glcd::font[casos[i].cp * 5 + c] >> r) & 1;
            if (aceso != esperado) { printf("alemao glifo %d coluna %d linha %d FALHOU: desenhou %d, a fonte tem %d\n", i, c, r, aceso, esperado); fails++; }
          }
    }
  }
  if (!fails) printf("alemao: ok (pacote UTF-8, trema decomposto, Muller e M\xC3\xBCller com 6 caracteres)\n");
  return fails;
}

// Russo na fonte pixel dos pacotes: frases, alfabeto inteiro nos tamanhos 1 e 2 e medida por caracteres.
static int testRusso() {
  int fails = 0;
  char err[96] = "";
  {
    std::string js =
      u8"{\"format\":2,\"bg\":\"#081018\",\"layers\":["
      u8"{\"type\":\"text\",\"x\":120,\"y\":74,\"font\":\"pixel\",\"size\":2,\"align\":\"center\",\"color\":\"#f3e7c9\",\"text\":\"Привет, мир!\"},"
      u8"{\"type\":\"text\",\"x\":120,\"y\":108,\"font\":\"pixel\",\"size\":2,\"align\":\"center\",\"color\":\"#70d6ff\",\"text\":\"Москва Ёлка ёж\"}]}";
    if (!facePackLoad((char *)js.c_str(), js.size(), err, sizeof err)) {
      printf("russo FALHOU ao carregar pacote: %s\n", err);
      fails++;
    } else {
      UiState st = base(14, 37, 0);
      st.theme = THEME_PACK;
      shot("idioma-ru-pacote", st, false);
      facePackUnload();
    }
  }

  {
    const char *linhas[] = {
      u8"АБВГДЕЖЗИЙКЛМНОП", u8"РСТУФХЦЧШЩЪЫЬЭЮЯ",
      u8"абвгдежзийклмноп", u8"рстуфхцчшщъыьэюя", u8"Ёё"
    };
    std::string js = "{\"format\":2,\"bg\":\"#081018\",\"layers\":[";
    bool primeira = true;
    for (int tamanho = 2; tamanho >= 1; tamanho--)
      for (int i = 0; i < 5; i++) {
        int y = tamanho == 2 ? 8 + i * 21 : 126 + i * 13;
        js += std::string(primeira ? "" : ",") + "{\"type\":\"text\",\"x\":12,\"y\":" + std::to_string(y) +
              ",\"font\":\"pixel\",\"size\":" + std::to_string(tamanho) +
              ",\"color\":\"#ffffff\",\"text\":\"" + linhas[i] + "\"}";
        primeira = false;
      }
    js += "]}";
    if (!facePackLoad((char *)js.c_str(), js.size(), err, sizeof err)) {
      printf("russo alfabeto FALHOU ao carregar: %s\n", err);
      fails++;
    } else {
      UiState st = base(14, 37, 0);
      st.theme = THEME_PACK;
      shot("idioma-ru-alfabeto", st, false);
      facePackUnload();
    }
  }

  auto inicio = [&](const char *texto) {
    std::string js = std::string("{\"format\":2,\"bg\":\"#081018\",\"layers\":[{\"type\":\"text\",\"x\":200,\"y\":20,\"font\":\"pixel\",\"size\":2,\"align\":\"right\",\"color\":\"#ffffff\",\"text\":\"") + texto + "\"}]}";
    Frame f;
    int x0 = 240;
    if (!facePackLoad((char *)js.c_str(), js.size(), err, sizeof err)) return -1;
    UiState st = base(14, 37, 0);
    st.theme = THEME_PACK;
    uiBegin(&f);
    facePackRender(st, true);
    facePackUnload();
    const uint16_t branco = uiRgb(255, 255, 255);
    for (int y = 0; y < 240; y++) for (int x = 0; x < 240; x++)
      if (f.px[y * 240 + x] == branco && x < x0) x0 = x;
    return x0;
  };
  int cirilico = inicio(u8"Москва"), latino = inicio("Moskva");
  if (cirilico != latino || cirilico != 128) {
    printf("russo FALHOU na largura: Москва=%d, Moskva=%d (esperado 128)\n", cirilico, latino);
    fails++;
  }

  {  // os 66 glifos: nenhum vazio, nenhum igual a outro, e os que repetem uma letra latina saem iguais a ela na fonte 5x7
    // (isso também confere a ordem da tabela: uma linha trocada faria А sair diferente do A)
    const std::string maiusc = u8"АБВГДЕЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯЁ", minusc = u8"абвгдежзийклмнопрстуфхцчшщъыьэюяё";
    std::string js = "{\"format\":2,\"bg\":\"#000000\",\"layers\":[";
    for (int linha = 0; linha < 6; linha++) {
      std::string txt;
      for (int k = 0; k < 11; k++) {
        int i = linha * 11 + k;
        txt += i < 33 ? maiusc.substr(2 * i, 2) : minusc.substr(2 * (i - 33), 2);
      }
      js += "{\"type\":\"text\",\"x\":10,\"y\":" + std::to_string(10 + 12 * linha) + ",\"font\":\"pixel\",\"size\":1,\"color\":\"#ffffff\",\"text\":\"" + txt + "\"},";
    }
    js += "{\"type\":\"text\",\"x\":10,\"y\":82,\"font\":\"pixel\",\"size\":1,\"color\":\"#ffffff\",\"text\":\"ABEKMHOPCTXYaeopcx\"}]}";
    Frame f;
    if (!facePackLoad((char *)js.c_str(), js.size(), err, sizeof err)) { printf("russo glifos FALHOU ao carregar: %s\n", err); fails++; }
    else {
      UiState st = base(14, 37, 0);
      st.theme = THEME_PACK;
      uiBegin(&f);
      facePackRender(st, true);
      facePackUnload();
      auto celula = [&](int x, int y) {
        uint64_t h = 0;
        for (int c = 0; c < 5; c++) for (int r = 0; r < 8; r++) h = (h << 1) | (f.px[(y + r) * 240 + x + c] != 0);
        return h;
      };
      std::vector<uint64_t> cel;
      for (int i = 0; i < 66; i++) {
        uint64_t h = celula(10 + 6 * (i % 11), 10 + 12 * (i / 11));
        if (!h) { printf("russo glifo %d FALHOU: vazio\n", i); fails++; }
        for (size_t j = 0; j < cel.size(); j++) if (cel[j] == h) { printf("russo glifo %d FALHOU: igual ao %zu\n", i, j); fails++; }
        cel.push_back(h);
      }
      const int cir[18] = {0, 2, 5, 10, 12, 13, 14, 16, 17, 18, 21, 19, 33, 38, 47, 49, 50, 54};  // А В Е К М Н О Р С Т Х У а е о р с х
      for (int k = 0; k < 18; k++)
        if (cel[cir[k]] != celula(10 + 6 * k, 82)) { printf("russo glifo %d FALHOU: deveria ser igual à letra latina %d\n", cir[k], k); fails++; }
    }
  }

  if (!fails) printf("russo: ok (66 glifos, Ё/ё, alfabeto nos tamanhos 1 e 2, Москва e Moskva com 6 caracteres)\n");
  return fails;
}

// Muitas camadas mudando no mesmo quadro (12 com motion + 6 animadas + a hora: mais que as 12 áreas sujas): o incremental continua igual ao completo
// quadro a quadro, com a hora grande cruzada pelos sprites (o caso do koi)
static int testMuitasAreas() {
  char err[96];
  std::string js = R"({"format":2,"bg":"#143d40","sprites":{"s":{"fps":8,"pal":{"a":"#e0a030","b":"#30a0e0"},"frames":[["aab","abb"],["bba","baa"],["aba","bab"]]}},"layers":[)";
  for (int i = 0; i < 12; i++) {  // 12 = teto de camadas com "motion"
    int y0 = 20 + i * 12, y1 = 220 - i * 11, p = 3000 + i * 370;
    js += std::string(i ? "," : "") + R"({"type":"sprite","sprite":"s","size":)" + std::to_string(2 + i % 3) + R"(,"motion":{"period":)" + std::to_string(p) +
          R"(,"keys":[{"t":0,"x":-20,"y":)" + std::to_string(y0) + R"(},{"t":)" + std::to_string(p / 2) + R"(,"x":250,"y":)" + std::to_string(y1) +
          R"(},{"t":)" + std::to_string(p) + R"(,"x":-20,"y":)" + std::to_string(y0) + "}]}}";
  }
  for (int i = 0; i < 6; i++)  // e 6 sprites parados que trocam de quadro (os brilhos do koi)
    js += R"(,{"type":"sprite","sprite":"s","size":2,"x":)" + std::to_string(15 + i * 38) + R"(,"y":)" + std::to_string(i % 2 ? 30 : 200) + "}";
  js += R"(,{"type":"text","x":120,"y":90,"font":"bebas","size":52,"align":"center","color":"#ecffff","text":"{HH}:{MM}"}]})";
  if (!facePackLoad((char *)js.c_str(), js.size(), err, sizeof err)) { printf("muitas areas FALHOU ao carregar: %s\n", err); return 1; }
  Frame *inc = new Frame(), *fresh = new Frame();
  UiState s = base(14, 37, 0);
  s.theme = THEME_PACK;
  uiBegin(inc);
  facePackRender(s, true);
  int diff = 0;
  for (int k = 1; k <= 80; k++) {
    s.ms = k * 100;
    if (k == 40) s.now.tm_min = 38;
    uiBegin(inc);
    facePackRender(s, false);
    uiBegin(fresh);
    facePackRender(s, true);
    if (memcmp(inc->px, fresh->px, sizeof inc->px)) diff++;
  }
  facePackUnload();
  delete inc;
  delete fresh;
  if (diff) { printf("muitas areas FALHOU: %d de 80 quadros incrementais diferentes do completo\n", diff); return 1; }
  printf("muitas areas: ok (19 camadas mudando, 80 quadros: incremental igual ao completo)\n");
  return 0;
}

// Movimento ("motion", formato 2, só em sprite): a posição segue os pontos, o desenho incremental fica igual ao
// completo, e entradas inseguras são recusadas
static int testMotion() {
  int fails = 0;
  auto pack = [](const std::string &mot, int fmt = 2, const char *tipo = "sprite", int n = 1) {
    std::string js = "{\"format\":" + std::to_string(fmt) + R"(,"sprites":{"s":{"pal":{"a":"#ffcc00"},"frames":[["aaaa","a..a","aaaa"],["....","aaaa","...."]],"fps":5}},"layers":[)";
    for (int i = 0; i < n; i++)
      js += std::string(i ? "," : "") + "{\"type\":\"" + tipo + "\",\"sprite\":\"s\",\"w\":10,\"h\":10,\"size\":4,\"motion\":" + mot + "}";
    return js + "]}";
  };
  const std::string ok = R"({"period":4000,"keys":[{"t":0,"x":10,"y":20},{"t":2000,"x":200,"y":150},{"t":4000,"x":10,"y":20}]})";
  char err[96];
  std::string js = pack(ok);
  if (!facePackLoad((char *)js.c_str(), js.size(), err, sizeof err)) { printf("motion valido FALHOU: %s\n", err); return 1; }
  Frame *inc = new Frame(), *fresh = new Frame();
  UiState s = base(14, 37, 0);
  s.theme = THEME_PACK;
  uiBegin(inc);
  facePackRender(s, true);
  int diff = 0;
  for (int k = 1; k <= 60; k++) {
    s.ms = k * 100;
    uiBegin(inc);
    facePackRender(s, false);
    uiBegin(fresh);
    facePackRender(s, true);
    if (memcmp(inc->px, fresh->px, sizeof inc->px)) diff++;
  }
  // em t = 1000 o sprite está no meio do caminho (105, 85), no quadro 1 (só a linha do meio): o pixel (105, 89) é dele
  s.ms = 1000;
  uiBegin(fresh);
  facePackRender(s, true);
  if (fresh->px[89 * 240 + 105] != uiRgb(255, 204, 0)) { printf("motion posicao FALHOU\n"); fails++; }
  facePackUnload();
  delete inc;
  delete fresh;
  if (diff) { printf("motion incremental FALHOU: %d de 60 quadros diferentes do completo\n", diff); fails++; }
  struct { const char *nome; std::string js; } R[] = {
    {"period 0", pack(R"({"period":0,"keys":[{"t":0,"x":0,"y":0},{"t":0,"x":0,"y":0}]})")},
    {"period 60001", pack(R"({"period":60001,"keys":[{"t":0,"x":0,"y":0},{"t":60001,"x":0,"y":0}]})")},
    {"7 pontos", pack(R"({"period":700,"keys":[{"t":0,"x":0,"y":0},{"t":100,"x":0,"y":0},{"t":200,"x":0,"y":0},{"t":300,"x":0,"y":0},{"t":400,"x":0,"y":0},{"t":500,"x":0,"y":0},{"t":700,"x":0,"y":0}]})")},
    {"1 ponto", pack(R"({"period":1000,"keys":[{"t":0,"x":0,"y":0}]})")},
    {"tempos fora de ordem", pack(R"({"period":1000,"keys":[{"t":0,"x":0,"y":0},{"t":600,"x":0,"y":0},{"t":500,"x":0,"y":0},{"t":1000,"x":0,"y":0}]})")},
    {"tempo repetido", pack(R"({"period":1000,"keys":[{"t":0,"x":0,"y":0},{"t":500,"x":0,"y":0},{"t":500,"x":9,"y":0},{"t":1000,"x":0,"y":0}]})")},
    {"primeiro t 5", pack(R"({"period":1000,"keys":[{"t":5,"x":0,"y":0},{"t":1000,"x":0,"y":0}]})")},
    {"sem ponto final", pack(R"({"period":1000,"keys":[{"t":0,"x":0,"y":0},{"t":900,"x":0,"y":0}]})")},
    {"x 481", pack(R"({"period":1000,"keys":[{"t":0,"x":481,"y":0},{"t":1000,"x":0,"y":0}]})")},
    {"y -481", pack(R"({"period":1000,"keys":[{"t":0,"x":0,"y":-481},{"t":1000,"x":0,"y":0}]})")},
    {"ponto sem y", pack(R"({"period":1000,"keys":[{"t":0,"x":0},{"t":1000,"x":0,"y":0}]})")},
    {"keys em texto", pack(R"({"period":1000,"keys":"abc"})")},
    {"motion em numero", pack("5")},
    {"motion em texto", pack(R"({"type":"text","text":"x"})", 2, "text")},
    {"motion no formato 1", pack(ok, 1)},
    {"13 camadas com motion", pack(ok, 2, "sprite", 13)},
  };
  int recusas = 0;
  for (auto &r : R) {
    err[0] = 0;
    bool aceito = facePackLoad((char *)r.js.c_str(), r.js.size(), err, sizeof err);
    facePackUnload();
    if (aceito || !err[0]) { printf("motion recusa \"%s\" FALHOU (%s)\n", r.nome, aceito ? "aceito" : "sem mensagem"); fails++; }
    else recusas++;
  }
  js = pack(ok, 2, "sprite", 12);
  if (!facePackLoad((char *)js.c_str(), js.size(), err, sizeof err)) { printf("motion 12 camadas FALHOU: %s\n", err); fails++; }
  facePackUnload();
  if (!fails) printf("motion: ok (posicao, incremental igual ao completo em 60 quadros, 12 camadas aceitas, %d entradas recusadas)\n", recusas);
  return fails;
}

// Oráculo dos sprites: pacotes aleatórios (semente fixa) com 1 a 3 sprites, quadros variados (ruído, vazio, repetido,
// só um canto, cheio), paletas de 1 a 15 letras e linhas mais curtas ou mais longas que a largura. Cada quadro de cada
// sprite é desenhado pelo motor (facePackRender) e comparado pixel a pixel com o JSON plotado direto, letra por letra.
// Pacote acima do teto cru precisa ser recusado; abaixo, aceito. Prova que a forma de guardar os sprites na RAM não muda
// o que aparece na tela.
class FastFrame : public Frame {  // o mesmo Frame, com retângulos preenchidos direto na memória (o oráculo desenha muito)
 public:
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) override {
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y, x1 = x + w > 240 ? 240 : x + w, y1 = y + h > 240 ? 240 : y + h;
    for (int yy = y0; yy < y1; yy++)
      for (int xx = x0; xx < x1; xx++) px[yy * 240 + xx] = c;
  }
  void fillScreen(uint16_t c) override { fillRect(0, 0, 240, 240, c); }
};

static int testSpriteOracle(int nPacks, int maxFrames, int maxFps, int fmt = 1) {
  const long teto = fmt == 1 ? 6144 : 8192;  // teto cru do formato
  uint32_t seed = fmt == 1 ? 0x5EED2026u : 0x5EED2027u;  // o formato 1 com a mesma semente do #78
  auto rnd = [&](int n) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (int)(seed % (uint32_t)n); };
  static const char LETRAS[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
  static const char VAZIO[] = ". #-";  // fora da paleta = transparente
  struct Spr { int w, h, nf, fps, n; char keys[16]; uint16_t pal[15]; std::vector<std::vector<std::string>> fr; };
  struct Lay { int s, x, y, size; };
  FastFrame *f = new FastFrame();
  std::vector<uint16_t> ref(240 * 240);
  int fails = 0, aceitos = 0, recusados = 0, quadros = 0;
  long somaRaw = 0, somaRam = 0;
  for (int pk = 0; pk < nPacks; pk++) {
    std::vector<Spr> S(1 + rnd(3));
    long raw = 0, nq = 0;
    for (Spr &s : S) {
      bool grande = rnd(3) == 0;
      s.w = grande ? 20 + rnd(13) : 1 + rnd(32);
      s.h = grande ? 20 + rnd(13) : 1 + rnd(32);
      s.nf = 1 + rnd(maxFrames);
      s.fps = 1 + rnd(maxFps);
      s.n = rnd(4) == 0 ? 1 + rnd(3) : 1 + rnd(15);  // paletas pequenas (1 e 2 bits por pixel) aparecem bastante
      std::string used;
      for (int i = 0; i < s.n; i++) {
        char c;
        do c = LETRAS[rnd(sizeof LETRAS - 1)]; while (used.find(c) != std::string::npos);
        used += c;
        s.keys[i] = c;
        s.pal[i] = uiRgb(rnd(256), rnd(256), rnd(256));
      }
      for (int k = 0; k < s.nf; k++) {
        std::vector<std::string> q;
        int modo = rnd(6);
        if (modo == 0 && k) { s.fr.push_back(s.fr[rnd(k)]); continue; }  // quadro repetido
        int cx0 = rnd(s.w), cy0 = rnd(s.h), cx1 = cx0 + rnd(s.w - cx0 + 1), cy1 = cy0 + rnd(s.h - cy0 + 1);  // só um canto
        int dens = rnd(101);
        for (int r = 0; r < s.h; r++) {
          std::string row;
          for (int c = 0; c < s.w; c++) {
            bool cheio = modo == 1 ? false : modo == 2 ? (c >= cx0 && c < cx1 && r >= cy0 && r < cy1 && rnd(100) < 80)
                       : modo == 3 ? true : rnd(100) < dens;
            row += cheio ? s.keys[rnd(s.n)] : VAZIO[rnd(sizeof VAZIO - 1)];
          }
          if (r && rnd(12) == 0) row = row.substr(0, rnd(s.w + 1));  // linha curta: o resto é transparente
          else if (r && rnd(12) == 0) row += std::string(1 + rnd(4), s.keys[0]);  // linha longa: o excesso é ignorado
          q.push_back(row);
        }
        s.fr.push_back(q);
      }
      raw += 4 + 15 * 2 + (long)s.nf * ((s.w * s.h + 1) / 2);
      nq += s.nf;
    }
    std::vector<Lay> L(S.size() + rnd(2));
    for (size_t i = 0; i < L.size(); i++) L[i] = {i < S.size() ? (int)i : rnd(S.size()), -20 + rnd(250), -20 + rnd(250), 1 + rnd(3)};
    uint16_t bg = uiRgb(rnd(256), rnd(256), rnd(256));
    // JSON
    char hex[8];
    auto cor = [&](uint16_t c) { snprintf(hex, sizeof hex, "#%02x%02x%02x", (c >> 11) << 3, ((c >> 5) & 63) << 2, (c & 31) << 3); return std::string(hex); };
    std::string js = "{\"format\":" + std::to_string(fmt) + ",\"bg\":\"" + cor(bg) + "\",\"sprites\":{";
    for (size_t i = 0; i < S.size(); i++) {
      Spr &s = S[i];
      js += (i ? ",\"s" : "\"s") + std::to_string(i) + "\":{\"pal\":{";
      for (int c = 0; c < s.n; c++) js += (c ? ",\"" : "\"") + std::string(1, s.keys[c]) + "\":\"" + cor(s.pal[c]) + "\"";
      js += "},\"fps\":" + std::to_string(s.fps);
      bool soPx = s.nf == 1 && rnd(2);
      js += soPx ? ",\"px\":" : ",\"frames\":[";
      for (int k = 0; k < s.nf; k++) {
        js += k ? ",[" : "[";
        for (int r = 0; r < s.h; r++) js += (r ? ",\"" : "\"") + s.fr[k][r] + "\"";
        js += "]";
      }
      js += soPx ? "}" : "]}";
    }
    js += "},\"layers\":[";
    for (size_t i = 0; i < L.size(); i++)
      js += std::string(i ? "," : "") + "{\"type\":\"sprite\",\"sprite\":\"s" + std::to_string(L[i].s) + "\",\"x\":" + std::to_string(L[i].x) +
            ",\"y\":" + std::to_string(L[i].y) + ",\"size\":" + std::to_string(L[i].size) + "}";
    js += "]}";
    char err[96] = "";
    bool ok = facePackLoad((char *)js.c_str(), js.size(), err, sizeof err);
    if (ok != (raw <= teto)) {
      if (fails++ < 5) printf("oraculo: pacote %d %s com %ld B crus (%s)\n", pk, ok ? "aceito" : "recusado", raw, err);
      if (ok) facePackUnload();
      continue;
    }
    if (!ok) { recusados++; continue; }
    aceitos++;
    // pior caso do formato na RAM: a conta crua + 6 B por quadro (ver sprEncode)
    long ram = facePackSpriteBytes();
    somaRaw += raw;
    somaRam += ram;
    if (ram > raw + 6 * nq) {
      if (fails++ < 5) printf("oraculo: pacote %d com %ld B na RAM, acima de %ld crus + 6 x %ld quadros\n", pk, ram, raw, nq);
      facePackUnload();
      continue;
    }
    // cada quadro de cada sprite, no instante em que o sprite s mostra o quadro k
    bool erro = false;
    for (size_t si = 0; si < S.size() && !erro; si++)
      for (int k = 0; k < S[si].nf && !erro; k++) {
        uint32_t ms = (uint32_t)((k * 1000 + S[si].fps - 1) / S[si].fps) + 1000 * rnd(3);
        UiState st = base(14, 37, 24);
        st.theme = THEME_PACK;
        st.ms = ms;
        uiBegin(f);
        facePackRender(st, true);
        for (uint16_t &p : ref) p = bg;
        for (const Lay &l : L) {
          const Spr &s = S[l.s];
          int q = s.nf > 1 ? (int)((uint64_t)ms * s.fps / 1000 % s.nf) : 0;
          for (int r = 0; r < s.h; r++) {
            const std::string &row = s.fr[q][r];
            for (int c = 0; c < s.w && c < (int)row.size(); c++) {
              int v = 0;
              for (int i = 0; i < s.n; i++) if (s.keys[i] == row[c]) v = i + 1;
              if (!v) continue;
              for (int yy = l.y + r * l.size; yy < l.y + (r + 1) * l.size; yy++)
                for (int xx = l.x + c * l.size; xx < l.x + (c + 1) * l.size; xx++)
                  if (xx >= 0 && yy >= 0 && xx < 240 && yy < 240) ref[yy * 240 + xx] = s.pal[v - 1];
            }
          }
        }
        quadros++;
        for (int i = 0; i < 240 * 240 && !erro; i++)
          if (f->px[i] != ref[i]) {
            erro = true;
            if (fails < 5) printf("oraculo: pacote %d, sprite %d, quadro %d: pixel (%d,%d) %04x, esperado %04x\n", pk, (int)si, k, i % 240, i / 240, f->px[i], ref[i]);
          }
      }
    fails += erro;
    facePackUnload();
  }
  delete f;
  printf("oraculo dos sprites (formato %d, ate %d quadros): %d pacotes (%d aceitos, %d recusados pelo teto), %d quadros comparados pixel a pixel, %d falhas; sprites na RAM %ld B contra %ld B crus\n",
         fmt, maxFrames, nPacks, aceitos, recusados, quadros, fails, somaRam, somaRaw);
  return fails;
}

// Mundo: custo da virada do minuto (o mapa inteiro é refeito) contra um segundo comum (só o ponto e os segundos)
// e contra um desenho completo do LCD retrô, que já roda no aparelho sem travar o relógio. Tempo de CPU no PC.
static void checkWorldCost() {
  using clk = std::chrono::steady_clock;
  auto us = [](clk::time_point t0) { return std::chrono::duration<double, std::micro>(clk::now() - t0).count(); };
  Frame *f = new Frame();
  const int N = 200;
  double tMin = 0, tSec = 0, tLcd = 0;
  for (int i = 0; i < N; i++) {
    UiState s = base(14, 37, 58);
    s.theme = THEME_WORLD;
    uiBegin(f);
    uiRenderClock(s);
    s.now.tm_sec = 59;
    auto t0 = clk::now();
    uiRenderClock(s);
    tSec += us(t0);
    s.now.tm_sec = 0;
    s.now.tm_min = 38;
    t0 = clk::now();
    uiRenderClock(s);
    tMin += us(t0);
    UiState l = base(14, 37, 58);
    l.theme = THEME_LCD;
    t0 = clk::now();
    uiBegin(f);
    uiRenderClock(l);
    tLcd += us(t0);
  }
  printf("mundo: virada do minuto (mapa inteiro) %ld us, segundo comum %ld us, desenho completo do LCD retro %ld us (CPU no PC, media de %d)\n", (long)(tMin / N), (long)(tSec / N), (long)(tLcd / N), N);
  delete f;
}

static int checkSetupQr() {
  int fails = 0;
  char payload[SETUP_WIFI_TEXT];
  uint8_t qr[SETUP_QR_BYTES];
  const char *ssid = "Small;TV:1", *pass = "ab\\cd,\"12";
  bool valid = setupWifiPayload(payload, sizeof payload, ssid, pass);
  fails += !valid || strcmp(payload, "WIFI:T:WPA;S:Small\\;TV\\:1;P:ab\\\\cd\\,\\\"12;;") != 0;
  fails += !setupQrEncode(payload, qr);
  char tiny[12];
  fails += setupWifiPayload(tiny, sizeof tiny, ssid, pass) || tiny[0];
  fails += setupWifiPayload(payload, sizeof payload, "", pass);
  fails += setupWifiPayload(payload, sizeof payload, "SmallTV", "short");
  char longSsid[34]; memset(longSsid, 's', sizeof longSsid); longSsid[33] = 0;
  fails += setupWifiPayload(payload, sizeof payload, longSsid, pass);
  memset(payload, 'X', sizeof payload - 1); payload[sizeof payload - 1] = 0;
  fails += setupQrEncode(payload, qr);
  const uint8_t lang = uiLang;
  Frame *f = new Frame();
  for (int l = 0; l < 3; l++) {
    uiSetLang(l);
    for (int r = 0; r < 2; r++) for (int c = 0; c < 2; c++) {
      uiBegin(f);
      uiWifiSetup(r ? "SmallTV-Recuperacao" : "SmallTV-Pomodoro", "AbCd2345", "192.168.4.1", c, r);
      char name[48]; snprintf(name, sizeof name, "setup_%s_%s_%d", r ? "recovery" : "wifi", c ? "portal" : "connect", l);
      save(*f, name);
    }
  }
  uiBegin(f);
  uiWifiSetup(ssid, pass, "192.168.4.1", false, false);
  save(*f, "setup_escaped");
  delete f;
  uiSetLang(lang);
  printf("QR de configuracao e recuperacao: %s (escape, limites e 3 idiomas)\n", fails ? "FALHOU" : "ok");
  return fails;
}

// Toda entrada de um e dois bytes, mais cadeias maiores reproduzíveis, passa pelos três decodificadores.
// Cada cadeia mora numa alocação do tamanho exato para o ASan enxergar qualquer leitura depois do NUL.
static int testDecodificadorUtf8() {
  int fails = 0;
  Frame f;
  uiBegin(&f);
  const uint16_t cor = uiRgb(255, 255, 255);
  auto exercita = [&](const unsigned char *bytes, size_t n) {
    char *s = (char *)malloc(n + 1);
    if (!s) { fails++; return; }
    memcpy(s, bytes, n);
    s[n] = 0;
    (void)textW(s, 1);
    text(0, 0, 1, cor, s);
    (void)vecWidth(VF_OUTFIT_TXT, s, 20);
    free(s);
  };
  for (int a = 1; a <= 0xFF; a++)
    for (int b = 0; b <= 0xFF; b++) {
      unsigned char s[2] = {(unsigned char)a, (unsigned char)b};
      exercita(s, b ? 2 : 1);
    }
  uint32_t rnd = 0x51A7C0DEu;
  for (int caso = 0; caso < 5000; caso++) {
    rnd = rnd * 1664525u + 1013904223u;
    size_t n = 3 + rnd % 6;
    unsigned char s[8];
    for (size_t i = 0; i < n; i++) {
      rnd = rnd * 1664525u + 1013904223u;
      s[i] = 1 + (rnd % 255);  // sem NUL interno: a alocação termina exatamente depois do último byte
    }
    exercita(s, n);
  }
  printf("decodificador UTF-8: %s (65280 sequencias de 1/2 bytes e 5000 aleatorias nos 3 caminhos)\n", fails ? "FALHOU" : "ok");
  return fails;
}

// O texto nativo precisa selecionar o glifo CP437/cirílico correto, não apenas avançar a largura certa.
static int testGlifosTextoUtf8() {
  int fails = 0;
  struct Caso { const char *utf8; uint16_t glifo; } casos[] = {
    {"\xC3\xA4", 0x84}, {"\xC3\xB6", 0x94}, {"\xC3\xBC", 0x81}, {"\xC3\x9F", 0xE1},
    {"\xC3\x84", UTF8_LAT + 22}, {"\xC3\x96", UTF8_LAT + 23}, {"\xC3\x9C", UTF8_LAT + 24}, {"\xD0\x90", 0x100},
    {"\xC3\xA9", 0x82}, {"\xC3\x87", 0x80}, {"\xC3\x80", UTF8_LAT}, {"\xC3\x83", UTF8_LAT + 3}, {"\xC3\x89", UTF8_LAT + 21},
    {"\xC3\x91", UTF8_LAT + 25},
    {"\xC3\xA3", UTF8_LAT + 18}, {"\xC3\xA7", UTF8_LAT + 20}, {"\xC2\xBF", 0xA8}, {"\xC2\xA1", 0xAD},
    {"\xC2\xBA", 0xA7}, {"\xC2\xAA", 0xA6}
  };
  const uint16_t cor = uiRgb(243, 231, 201);
  for (int sz = 1; sz <= 2; sz++)
    for (const Caso &caso : casos) {
      Frame a, b;
      uiBegin(&a);
      text(17, 23, sz, cor, caso.utf8);
      uiBegin(&b);
      if (caso.glifo >= 0x100) uiDrawCyr(17, 23, caso.glifo - 0x100, cor, sz);
      else { b.cp437(true); b.drawChar(17, 23, caso.glifo, cor, cor, sz); }
      if (memcmp(a.px, b.px, sizeof a.px)) {
        printf("glifo UTF-8 %04x tamanho %d FALHOU\n", caso.glifo, sz);
        fails++;
      }
    }
  printf("glifos do texto UTF-8: %s (alemao e frances CP437, latinos desenhados e А cirilico, tamanhos 1 e 2)\n", fails ? "FALHOU" : "ok");
  return fails;
}

// Tela da notificação HTTP (/api/notify): o texto sai na fonte da tela (acentos latinos e cirílico), o que a fonte não
// tem vira "?", cabe no cartão e o desenho é o mesmo quadro a quadro.
static int testNotificacaoTela() {
  int fails = 0;
  const uint16_t bg = uiRgb(11, 70, 84), card = uiRgb(24, 43, 58), ink = uiRgb(244, 246, 255);
  UiState st = base(14, 37, 0);
  auto desenha = [&](Frame &f, const char *msg) { uiBegin(&f); uiInvalidate(); uiRenderNotify(st, msg); };
  auto tinta = [&](const Frame &f) {
    int n = 0;
    for (int y = 32; y < 196; y++) for (int x = 10; x < 230; x++) n += f.px[y * 240 + x] == ink;
    return n;
  };
  auto igual = [](const Frame &a, const Frame &b) { return !memcmp(a.px, b.px, sizeof a.px); };
  Frame a, b, c;
  desenha(a, u8"Ação Привет");
  desenha(b, u8"Ação Привет");
  desenha(c, "A?o ??????");
  if (!igual(a, b) || igual(a, c) || tinta(a) < 100) { printf("notificacao: acentos latinos e cirilico FALHOU\n"); fails++; }
  save(a, "notificacao_acentos");
  desenha(a, u8"Oi \U0001F600 你好");
  desenha(b, "Oi ? ??");
  if (!igual(a, b)) { printf("notificacao: caractere sem glifo deveria virar ? FALHOU\n"); fails++; }
  desenha(a, u8"Porta aberta");
  save(a, "notificacao_porta");
  const char *longos[] = {"WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW", "a b c d e f g h i j k l m n o p q r s t u v w x",
                          u8"ÀÉÎÕÜ ÇÃ ÑÓ ШЩЮЯ ШЩЮЯ ШЩЮЯ", "Reuniao comecando agora na sala de projetos", "x"};
  for (const char *m : longos) {
    if (strlen(m) > 48) { printf("notificacao: caso de teste maior que 48 B FALHOU\n"); fails++; continue; }
    desenha(a, m);
    bool dentro = tinta(a) > 0;
    for (int y = 32; y < 196 && dentro; y++)
      for (int x = 0; x < 240; x++) {
        uint16_t p = a.px[y * 240 + x];
        if ((x < 12 || x >= 228) && p != card && p != bg) { dentro = false; break; }
      }
    if (!dentro) { printf("notificacao: texto sai do cartao: %s FALHOU\n", m); fails++; }
  }
  // o texto nunca é cortado: sem a última palavra o quadro tem de ser outro (no tamanho 2, 48 B chegam a 6 linhas)
  const char *seis[] = {"aaaaaaaa aaaaaaaa aaaaaaaa aaaaaaaa aaaaaaaa aaa", "Lembrete importante: verificar documentacao hoje",
                        "aaaaaaaaa bbbbbbb ccccccccc ddddddd eeeeeeeee ff", u8"Прекрасный день для сна"};
  for (const char *m : seis) {
    if (strlen(m) > 48) { printf("notificacao: caso de teste maior que 48 B FALHOU\n"); fails++; continue; }
    std::string sem(m);
    sem.erase(sem.find_last_of(' '));
    desenha(a, m);
    desenha(b, sem.c_str());
    if (igual(a, b)) { printf("notificacao: ultima palavra cortada: %s FALHOU\n", m); fails++; }
  }
  desenha(a, "Porta aberta");
  std::vector<uint16_t> antes(a.px, a.px + 240 * 240);
  st.now.tm_min = 38;  // só o relógio muda: o redesenho incremental tem de ser igual ao quadro cheio
  uiRenderNotify(st, "Porta aberta");
  desenha(b, "Porta aberta");
  st.now.tm_min = 37;
  if (!igual(a, b) || !memcmp(antes.data(), a.px, sizeof a.px)) { printf("notificacao: hora incremental FALHOU\n"); fails++; }
  printf("tela da notificacao: %s (UTF-8 latino e cirilico, ? sem glifo, cabe no cartao)\n", fails ? "FALHOU" : "ok");
  return fails;
}

static const uint8_t TEMAS_IDIOMA[] = {THEME_WEATHER, THEME_FLIP, THEME_NEON, THEME_FORECAST, THEME_TOMATO,
                                       THEME_ANALOG, THEME_LCD, THEME_WORLD, THEME_FORECAST_CARDS,
                                       THEME_FORECAST_LCD, THEME_WORLD_WATCH};
static const char *NOMES_IDIOMA[] = {"clima", "flip", "neon", "previsao", "tomate", "analogico", "lcd-retro",
                                     "mundo", "previsao-cartoes", "previsao-lcd", "mundo-relogio"};

// A tela já desenhada troca de idioma no mesmo framebuffer. uiSetLang invalida os caches porque os textos podem mudar
// de largura; cada resultado é comparado com uma referência desenhada do zero no mesmo idioma.
static int testTrocaIdiomaAoVivo() {
  int fails = 0;
  const uint8_t inicial = uiLang, seq[] = {0, 4, 3, 2, 1, 0};
  for (size_t t = 0; t < sizeof TEMAS_IDIOMA / sizeof TEMAS_IDIOMA[0]; t++) {
    UiState st = base(14, 37, 25);
    st.now.tm_mon = 2; st.now.tm_mday = 16; st.now.tm_wday = 1; st.theme = TEMAS_IDIOMA[t];
    Frame *ref[sizeof seq] = {};
    for (size_t k = 0; k < sizeof seq; k++) {
      ref[k] = new Frame();
      uiSetLang(seq[k]);
      uiBegin(ref[k]);
      uiRenderClock(st);
    }
    Frame inc;
    uiSetLang(seq[0]);
    uiBegin(&inc);
    uiRenderClock(st);
    for (size_t k = 0; k < sizeof seq; k++) {
      if (k) { uiSetLang(seq[k]); uiRenderClock(st); }
      if (memcmp(inc.px, ref[k]->px, sizeof inc.px)) {
        printf("troca de idioma %-18s passo %zu (%d -> %d) FALHOU\n", NOMES_IDIOMA[t], k, k ? seq[k - 1] : seq[k], seq[k]);
        fails++;
      }
      delete ref[k];
    }
  }
  uiSetLang(inicial);
  printf("troca de idioma ao vivo: %s (pt -> ru -> de -> es -> en -> pt em 11 mostradores)\n", fails ? "FALHOU" : "ok");
  return fails;
}

// Pacote mínimo com os três campos localizados: a camada muda de largura entre idiomas e de conteúdo entre dias.
static int testPacoteDataPixel() {
  int fails = 0;
  const uint8_t inicial = uiLang, seq[] = {3, 4, 0};
  std::string js = R"({"format":2,"bg":"#081018","layers":[{"type":"text","x":120,"y":80,"font":"pixel","size":2,"align":"center","color":"#ffffff","text":"{WD} {DD} {MON}"}]})";
  char err[96] = "";
  if (!facePackLoad((char *)js.c_str(), js.size(), err, sizeof err)) {
    printf("pacote de data pixel FALHOU ao carregar: %s\n", err);
    uiSetLang(inicial);
    return 1;
  }
  UiState st = base(14, 37, 0);
  st.theme = THEME_PACK; st.now.tm_mon = 2; st.now.tm_mday = 16; st.now.tm_wday = 1;
  Frame inc, fresh;
  for (size_t k = 0; k < sizeof seq; k++) {
    if (k) { st.now.tm_mday++; st.now.tm_wday = (st.now.tm_wday + 1) % 7; }
    uiSetLang(seq[k]);
    uiBegin(&inc);
    facePackRender(st, k == 0);
    uiBegin(&fresh);
    facePackRender(st, true);
    if (memcmp(inc.px, fresh.px, sizeof inc.px)) {
      printf("pacote de data pixel lang %d dia %d FALHOU no incremental\n", seq[k], st.now.tm_mday);
      fails++;
    }
  }
  facePackUnload();
  uiSetLang(inicial);
  printf("pacote de data pixel: %s ({WD} {DD} {MON}, de -> ru -> pt com avanco do dia)\n", fails ? "FALHOU" : "ok");
  return fails;
}

static bool mesmaArea(const Frame &a, const Frame &b, int x, int y, int w, int h) {
  for (int r = 0; r < h; r++)
    if (memcmp(a.px + (y + r) * 240 + x, b.px + (y + r) * 240 + x, w * sizeof(uint16_t))) return false;
  return true;
}

// Nos dois Mundo, isola só os segmentos da data. 11/03 dá uma referência válida 03/11 ao trocar dia e mês em pt.
static int testOrdemDataMundo() {
  int fails = 0;
  const uint8_t inicial = uiLang;
  const uint8_t temas[] = {THEME_WORLD, THEME_WORLD_WATCH};
  const char *nomes[] = {"mundo", "mundo-relogio"};
  for (int t = 0; t < 2; t++) {
    UiState st = base(14, 37, 25);
    st.theme = temas[t]; st.now.tm_mon = 2; st.now.tm_mday = 11; st.now.tm_wday = 1;
    Frame diaMes, mesDia;
    uiSetLang(0); uiBegin(&diaMes); uiRenderClock(st);
    UiState inv = st;
    inv.now.tm_mon = 10; inv.now.tm_mday = 3;  // pt desenha 03-11, a referência do inglês para 11/03
    uiSetLang(0); uiBegin(&mesDia); uiRenderClock(inv);
    const int x = t ? 14 : 62, y = t ? 121 : 119, w = t ? 76 : 58, h = t ? 21 : 16;
    for (int lang : {0, 2, 3, 4, 1}) {
      Frame got;
      uiSetLang(lang); uiBegin(&got); uiRenderClock(st);
      const Frame &esperado = lang == 1 ? mesDia : diaMes;
      if (!mesmaArea(got, esperado, x, y, w, h)) {
        printf("ordem da data %s lang %d FALHOU\n", nomes[t], lang);
        fails++;
      }
    }
  }
  uiSetLang(inicial);
  printf("ordem da data nos Mundo: %s (pt/es/de/ru dia-mes; en mes-dia, somente nos segmentos)\n", fails ? "FALHOU" : "ok");
  return fails;
}

// Pacote de idioma (idioma 6, lang_pack.h) com o pacote chinês gerado pelo build.sh: dias, meses, data na ordem
// do pacote, textos, especificadores de printf iguais aos do inglês, e as telas em chinês para conferir a olho.
extern const char *langPackSimFile;
static void telasPacote(const char *code) {  // out/idioma-<code>-*.raw: os mostradores embutidos, a matriz e o pomodoro
  char nome[64];
  for (size_t i = 0; i < sizeof TEMAS_IDIOMA / sizeof TEMAS_IDIOMA[0]; i++) {
    UiState st = base(14, 37, 25);
    st.now.tm_mon = 11; st.now.tm_mday = 16; st.now.tm_wday = 3; st.theme = TEMAS_IDIOMA[i];
    snprintf(nome, sizeof nome, "idioma-%s-%s", code, NOMES_IDIOMA[i]);
    shot(nome, st, false);
  }
  UiState m = base(14, 37, 25);
  m.now.tm_mon = 11; m.now.tm_mday = 16; m.now.tm_wday = 3; m.theme = THEME_MATRIX;
  snprintf(nome, sizeof nome, "idioma-%s-matriz", code);
  shot(nome, m, false);
  UiState p = m;
  p.phase = PH_WORK; p.running = true; p.totalMs = 25 * 60000; p.remainingMs = 10 * 60000 + 12000; p.cycleDone = 2;
  p.sessionFoci = 1; p.sessionCycles = 3;
  snprintf(nome, sizeof nome, "idioma-%s-pomo-foco", code);
  shot(nome, p, true);
  UiState q = p;
  q.phase = PH_LONG; q.totalMs = 15 * 60000; q.remainingMs = 14 * 60000; q.cycleDone = 4;
  snprintf(nome, sizeof nome, "idioma-%s-pomo-pausa-longa", code);
  shot(nome, q, true);
}
// Mostrador da galeria com o pacote ativo: {WD}/{MON} na fonte pixel saem no idioma do pacote (ideogramas na faixa
// de 12 px, o latim no meio dela). Incremental igual ao desenho do zero.
static int galeriaPacote(const char *code) {
  std::string js = R"({"format":2,"bg":"#081018","layers":[)"
                   R"({"type":"text","x":120,"y":40,"font":"pixel","size":1,"align":"center","color":"#9fb3c8","text":"{WD} {DD} {MON}"},)"
                   R"({"type":"text","x":120,"y":70,"font":"pixel","size":2,"align":"center","color":"#ffffff","text":"{WD} {DD} {MON}"},)"
                   R"({"type":"text","x":120,"y":110,"font":"pixel","size":3,"align":"center","color":"#ffb04a","text":"{WD}"},)"
                   R"({"type":"text","x":120,"y":170,"font":"pixel","size":1,"align":"center","color":"#7fd1ff","text":"23\u00b0 {WD} 14:37"}]})";
  char err[96] = "";
  if (!facePackLoad((char *)js.c_str(), js.size(), err, sizeof err)) {
    printf("galeria com pacote de idioma FALHOU ao carregar: %s\n", err);
    return 1;
  }
  UiState st = base(14, 37, 0);
  st.theme = THEME_PACK; st.now.tm_mon = 11; st.now.tm_mday = 16; st.now.tm_wday = 3;
  Frame *inc = new Frame(), *fresh = new Frame();
  uiBegin(inc);
  facePackRender(st, true);
  st.now.tm_mday++; st.now.tm_wday++;
  facePackRender(st, false);
  uiBegin(fresh);
  facePackRender(st, true);
  const int fails = memcmp(inc->px, fresh->px, sizeof inc->px) != 0;
  if (fails) printf("galeria com pacote %s FALHOU no incremental\n", code);
  char nome[64];
  snprintf(nome, sizeof nome, "idioma-%s-galeria", code);
  save(*fresh, nome);
  delete inc;
  delete fresh;
  facePackUnload();
  return fails;
}
static int testPacoteIdioma() {
  int fails = 0;
  langPackSimFile = "out/lang-zh.pack";
  if (!langPackOpen()) {
    printf("pacote de idioma: out/lang-zh.pack não abriu\n");
    return 1;
  }
  uiSetLang(LANG_PACK);
  fails += uiLang != LANG_PACK || strcmp(WD[3], u8"周三") || strcmp(MO[11], u8"12月") || strcmp(langPackCode(), "zh");
  fails += strcmp(tr("FOCO", "FOCUS", "FOCO"), u8"专注") != 0;
  fails += strcmp(trP(PSTR("PT"), PSTR("EN"), PSTR("ES")), "EN") != 0;  // sem tradução: inglês
  {
    UiState st = base(14, 37, 25);
    st.now.tm_mon = 11; st.now.tm_mday = 16; st.now.tm_wday = 3;
    char d[24];
    dateLabel(st, d, sizeof d);
    fails += strcmp(d, u8"12月16日 周三") != 0;
  }
  // ideograma: 12 px no tamanho 1 e 2, 24 px do 3 em diante; latim segue 6*sz
  fails += textW(u8"专注", 1) != 24 || textW(u8"专注", 3) != 48 || textW(u8"A专", 2) != 24 || textW(u8"专A", 2) != 22;
  // estado do sanitizer: texto com caractere sem glifo desenha a caixa, sem ler fora
  {
    Frame f;
    uiBegin(&f);
    text(0, 0, 2, uiRgb(255, 255, 255), u8"\u4E01\uFFFF\u0800");
  }
  telasPacote("zh");
  fails += galeriaPacote("zh");
  langPackSimFile = "out/lang-ko.pack";  // coreano: outro pacote, o mesmo firmware
  if (!langPackOpen()) {
    printf("pacote de idioma: out/lang-ko.pack não abriu\n");
    return fails + 1;
  }
  uiSetLang(LANG_PACK);
  fails += strcmp(WD[3], u8"수") || strcmp(MO[11], u8"12월") || strcmp(langPackCode(), "ko") || strcmp(tr("FOCO", "FOCUS", "FOCO"), u8"집중");
  telasPacote("ko");
  fails += galeriaPacote("ko");
  langPackSimFile = "out/lang-tr.pack";
  if (!langPackOpen()) {
    printf("pacote de idioma: out/lang-tr.pack não abriu\n");
    return fails + 1;
  }
  uiSetLang(LANG_PACK);
  fails += strcmp(WD[3], "CAR") || strcmp(MO[11], "ARA") || strcmp(langPackCode(), "tr") || strcmp(tr("FOCO", "FOCUS", "FOCO"), "ODAK");
  telasPacote("tr");
  fails += galeriaPacote("tr");
  langPackClose();
  uiSetLang(LANG_PACK);  // fechado: inglês
  fails += uiLang != 1;
  langPackSimFile = nullptr;
  if (fails) printf("pacote de idioma FALHOU (%d)\n", fails);
  return fails;
}

static int testIdiomaTela() {
  int fails = 0;
  const uint8_t lang = uiLang;

  fails += testDecodificadorUtf8();
  fails += testGlifosTextoUtf8();
  fails += testNotificacaoTela();

  for (int sz = 1; sz <= 3; sz++) {
    if (textW(u8"Müller", sz) != textW("Muller", sz)) fails++;
    if (textW(u8"Москва", sz) != textW("Moskva", sz)) fails++;
    if (vecWidth(VF_OUTFIT_TXT, u8"Müller Größe", 12 * sz) != vecWidth(VF_OUTFIT_TXT, "Muller Grose", 12 * sz)) fails++;
    if (vecWidth(VF_OUTFIT_TXT, u8"Москва", 12 * sz) != 0) fails++;
  }

  uiSetLang(3);
  fails += uiLang != 3 || strcmp(WD[1], "MO") || strcmp(MO[2], "MRZ") || strcmp(trP(PSTR("PT"), PSTR("EN"), PSTR("ES")), "EN");
  uiSetLang(4);
  fails += uiLang != 4 || strcmp(WD[1], u8"ПН") || strcmp(MO[2], u8"МАР") || strcmp(trP(PSTR("PT"), PSTR("EN"), PSTR("ES")), "EN");
  const char *dias[] = {"SEG", "MON", "LUN"};
  const char *meses[] = {"MAR", "MAR", "MAR"};
  for (int l = 0; l < 3; l++) {
    uiSetLang(l);
    fails += strcmp(WD[1], dias[l]) || strcmp(MO[2], meses[l]);
  }
  uiSetLang(5);
  fails += uiLang != 5 || strcmp(WD[1], "LUN") || strcmp(MO[1], u8"FÉV") || strcmp(MO[7], u8"AOÛ") || strcmp(trP(PSTR("PT"), PSTR("EN"), PSTR("ES")), "EN");
  uiSetLang(7);
  fails += uiLang != 0 || strcmp(WD[1], "SEG") || strcmp(MO[3], "ABR") || strcmp(trP(PSTR("PT"), PSTR("EN"), PSTR("ES")), "PT");
  uiSetLang(6);  // pacote de idioma sem o arquivo: inglês
  fails += uiLang != 1 || strcmp(WD[1], "MON") || strcmp(MO[3], "APR") || strcmp(trP(PSTR("PT"), PSTR("EN"), PSTR("ES")), "EN");
  {  // formatacao segura de templates (CodeQL: sem passar string externa para snprintf)
    char fb[32];
    trFmtU(fb, sizeof fb, "t %u %n %s %x %%", 7);
    fails += strcmp(fb, "t 7 %n %s %x %") != 0;
    trFmtHHMM(fb, sizeof fb, "fim %02d:%02d", 9, 5);
    fails += strcmp(fb, "fim 09:05") != 0;
    trFmtUSS(fb, sizeof fb, "%u %s %s", 2, "focos", "10.0.0.1");
    fails += strcmp(fb, "2 focos 10.0.0.1") != 0;
  }
  fails += testPacoteIdioma();

  {  // sequências cortadas e bytes soltos: o sanitizer acusa qualquer leitura fora da string
    const char c3[] = {(char)0xC3, 0}, d0[] = {(char)0xD0, 0};
    const char e2[] = {(char)0xE2, (char)0x82, 0}, solto[] = {(char)0x80, 'A', 0};
    Frame f;
    uiBegin(&f);
    const char *ruins[] = {c3, d0, e2, solto};
    fails += textW(c3, 2) != 0 || textW(d0, 2) != 0 || textW(e2, 2) != 0 || textW(solto, 2) != 10;
    for (int i = 0; i < 4; i++) text(2, i * 18, 2, uiRgb(255, 255, 255), ruins[i]);
  }

  for (int l = 3; l <= 5; l++) {
    uiSetLang(l);
    for (size_t i = 0; i < sizeof TEMAS_IDIOMA / sizeof TEMAS_IDIOMA[0]; i++) {
      UiState st = base(14, 37, 25);
      st.now.tm_mon = 2; st.now.tm_mday = 16; st.now.tm_wday = 1; st.theme = TEMAS_IDIOMA[i];
      char nome[64];
      snprintf(nome, sizeof nome, "idioma-%s-%s", l == 3 ? "de" : l == 4 ? "ru" : "fr", NOMES_IDIOMA[i]);
      shot(nome, st, false);
    }
  }
  fails += testTrocaIdiomaAoVivo();
  fails += testPacoteDataPixel();
  fails += testOrdemDataMundo();
  uiSetLang(lang);
  printf("idioma tela: %s (decodificador, glifos, troca ao vivo, pacote de data e ordem nos Mundo)\n", fails ? "FALHOU" : "ok");
  return fails;
}
#include "out/lang_test.inc"

static bool utf8Valido(const char *texto) {
  const unsigned char *p = (const unsigned char *)texto;
  while (*p) {
    if (*p < 0x80) { p++; continue; }
    int n = *p >= 0xC2 && *p <= 0xDF ? 1 : *p >= 0xE0 && *p <= 0xEF ? 2 : *p >= 0xF0 && *p <= 0xF4 ? 3 : -1;
    if (n < 0) return false;
    const unsigned char primeiro = *p++;
    if (!p[0] || (p[0] & 0xC0) != 0x80) return false;
    if ((primeiro == 0xE0 && p[0] < 0xA0) || (primeiro == 0xED && p[0] >= 0xA0) ||
        (primeiro == 0xF0 && p[0] < 0x90) || (primeiro == 0xF4 && p[0] >= 0x90)) return false;
    for (int i = 0; i < n; i++) if (!p[i] || (p[i] & 0xC0) != 0x80) return false;
    p += n;
  }
  return true;
}

// Acentos do português e do espanhol na tela: o texto acentuado ocupa a mesma largura que o sem acento, mas os pixels
// mudam (o sinal aparece), e ¿ ¡ º ª saem da CP437. Grava as telas acentos-<idioma>-* para a prévia em pt, es, fr e de.
static int testAcentosTela() {
  int fails = 0;
  const uint8_t lang = uiLang;
  const uint16_t cor = uiRgb(243, 231, 201);
  struct Par { const char *com, *sem; } pares[] = {
    {u8"Previsão", "Previsao"}, {u8"RECUPERAÇÃO", "RECUPERACAO"}, {u8"PRONÓSTICO", "PRONOSTICO"},
    {u8"relógio", "relogio"}, {u8"SÁB MIÉ", "SAB MIE"}, {u8"o 1º", "o 1o"}, {u8"¿Borrar?", " Borrar?"}, {u8"¡meta!", " meta!"},
  };
  for (const Par &p : pares) {
    Frame a, b;
    uiBegin(&a); text(10, 10, 2, cor, p.com);
    uiBegin(&b); text(10, 10, 2, cor, p.sem);
    if (textW(p.com, 2) != textW(p.sem, 2) || !memcmp(a.px, b.px, sizeof a.px)) {
      printf("acento %s FALHOU\n", p.sem);
      fails++;
    }
  }
  // o sinal da maiúscula fica acima da célula: virar de SÁB 28 FÉV 23:59 para DOM 01 MAR 00:00 no mesmo quadro não
  // pode deixar resto. O inglês (sem acento) vem primeiro e serve de controle: o que difere nele não é do acento.
  // além dos temas da troca de idioma, Matriz e Palavras, que têm a barra de status com o dia
  static bool controle[240 * 240];
  const size_t nTemas = sizeof TEMAS_IDIOMA / sizeof TEMAS_IDIOMA[0];
  for (size_t t = 0; t < nTemas + 2; t++)
    for (uint8_t l : {1, 0, 2, 3, 5}) {
      uiSetLang(l);
      UiState antes = base(23, 59, 30), depois = base(0, 0, 0);
      antes.theme = depois.theme = t < nTemas ? TEMAS_IDIOMA[t] : t == nTemas ? THEME_MATRIX : THEME_WORDS;
      antes.now.tm_wday = 6; antes.now.tm_mon = 1; antes.now.tm_mday = 28;
      depois.now.tm_wday = 0; depois.now.tm_mon = 2; depois.now.tm_mday = 1;
      Frame *inc = new Frame(), *novo = new Frame();
      uiBegin(inc); uiInvalidate(); uiRenderClock(antes); uiRenderClock(depois);
      uiBegin(novo); uiInvalidate(); uiRenderClock(depois);
      int dif = 0, x0 = 240, y0 = 240, x1 = -1, y1 = -1;
      for (int i = 0; i < 240 * 240; i++) {
        if (l == 1) controle[i] = inc->px[i] != novo->px[i];
        else if (inc->px[i] != novo->px[i] && !controle[i]) {
          dif++;
          int x = i % 240, y = i / 240;
          if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y;
        }
      }
      if (dif) { printf("resto de acento %s idioma %d: %d pixels em x %d..%d y %d..%d FALHOU\n",
                     t < nTemas ? NOMES_IDIOMA[t] : t == nTemas ? "matriz" : "palavras", l, dif, x0, x1, y0, y1); fails++; }
      delete inc; delete novo;
    }
  // Outfit (fonte vetorial): mesma largura da letra base, sinal visível e nada fora da caixa y..y+h; o sinal de uma
  // maiúscula (alto) pode subir até 125/720 da altura acima de y, e o que só tem minúscula não sobe nada
  struct Par2 { const char *com, *sem; bool alto; } outfit[] = {
    {u8"São Paulo", "Sao Paulo", false}, {u8"SÁB", "SAB", true}, {u8"Bogotá", "Bogota", false},
    {u8"Zürich", "Zurich", false}, {u8"Évora", "Evora", true}, {u8"maçã", "maca", false}, {u8"naïf", "naif", false},
    {u8"Île", "Ile", true}, {u8"CÔTE", "COTE", true}, {u8"Ñandú", "Nandu", true},
  };
  for (const Par2 &p : outfit)
    for (int h : {14, 24}) {
      Frame a, b;
      uiBegin(&a); vecText(VF_OUTFIT_TXT, 10, 40, h, p.com, cor, 0);
      uiBegin(&b); vecText(VF_OUTFIT_TXT, 10, 40, h, p.sem, cor, 0);
      const int topo = 40 - (p.alto ? (125 * h + 719) / 720 : 0);
      int fora = 0, acima = 0;
      for (int y = 0; y < 240; y++)
        for (int x = 0; x < 240; x++) {
          if (a.px[y * 240 + x] && (y < topo || y >= 40 + h)) fora++;
          if (a.px[y * 240 + x] && y < 40) acima++;
        }
      if (p.alto && !acima) fora++;  // a maiúscula com sinal tem de pôr o sinal acima da caixa
      if (vecWidth(VF_OUTFIT_TXT, p.com, h) != vecWidth(VF_OUTFIT_TXT, p.sem, h) || !memcmp(a.px, b.px, sizeof a.px) || fora) {
        printf("acento Outfit %s altura %d FALHOU (%d pixels fora da caixa)\n", p.sem, h, fora);
        fails++;
      }
    }
  {  // folha da Outfit: minúsculas e maiúsculas com cada sinal, em 3 alturas
    Frame *f = new Frame();
    uiBegin(f);
    const char *linhas[] = {u8"á à â ã ä é ê í ï ó ô õ ú ü ç ñ", u8"Á À Â Ã Ä É Ê Í Ó Ô Õ Ú Ü Ç Ñ", u8"São Paulo  Bogotá",
                            u8"Zürich  Évora  Île", u8"SÁB  MIÉ  PREVISÃO", u8"Pronóstico  maçã"};
    const int alt[] = {18, 18, 24, 24, 20, 20};
    int y = 6;
    for (int i = 0; i < 6; i++) { vecText(VF_OUTFIT_TXT, 6, y, alt[i], linhas[i], cor, 0); y += alt[i] + 10; }
    vecText(VF_OUTFIT_TXT, 6, y, 14, u8"Céu limpo  Garoa  Clima indisponível", cor, 0);
    save(*f, "acentos-outfit");
    delete f;
  }

  // Mundo: a linha do dia fica colada na moldura do mapa; o sinal de SÁB (pt) e MIÉ (es) precisa aparecer inteiro.
  // SEG e LUN, sem sinal, servem de controle: acima das letras só o sinal pode diferir.
  for (uint8_t l : {0, 2}) {
    uiSetLang(l);
    UiState com = base(14, 37, 25), sem = base(14, 37, 25);
    com.theme = sem.theme = THEME_WORLD;
    com.now.tm_wday = l == 0 ? 6 : 3; sem.now.tm_wday = 1;
    Frame *a = new Frame(), *b = new Frame(), *solto = new Frame(), *liso = new Frame();
    uiBegin(a); uiInvalidate(); uiRenderClock(com);
    uiBegin(b); uiInvalidate(); uiRenderClock(sem);
    uiBegin(solto); text(16, 121, 2, cor, l == 0 ? u8"SÁB" : u8"MIÉ");
    uiBegin(liso); text(16, 121, 2, cor, l == 0 ? "SAB" : "MIE");
    int visto = 0, esperado = 0;
    for (int y = 100; y < 121; y++)
      for (int x = 14; x < 54; x++) {
        visto += a->px[y * 240 + x] != b->px[y * 240 + x];
        esperado += solto->px[y * 240 + x] != liso->px[y * 240 + x];
      }
    if (!esperado || visto != esperado) { printf("mundo: sinal do dia cortado no idioma %d (%d de %d pixels) FALHOU\n", l, visto, esperado); fails++; }
    delete a; delete b; delete solto; delete liso;
  }

  const uint8_t idiomas[] = {0, 2, 5, 3};
  const char *sigla[] = {"pt", "es", "fr", "de"};
  for (int i = 0; i < 4; i++) {
    uiSetLang(idiomas[i]);
    char nome[64];
    UiState st = base(14, 37, 25);
    st.now.tm_wday = 5; st.city = ""; st.theme = THEME_FORECAST;  // sexta: o 2º dia é sábado
    snprintf(nome, sizeof nome, "acentos-%s-previsao", sigla[i]);
    shot(nome, st, false);
    st.city = u8"São Paulo"; st.theme = THEME_FORECAST_CARDS;
    snprintf(nome, sizeof nome, "acentos-%s-previsao-cartoes", sigla[i]);
    shot(nome, st, false);
    st = base(14, 37, 25);
    st.now.tm_wday = 3; st.theme = THEME_ANALOG;  // quarta: MIÉ no espanhol
    snprintf(nome, sizeof nome, "acentos-%s-analogico", sigla[i]);
    shot(nome, st, false);
    {  // sábado de fevereiro: SÁB, FÉV e o sinal acima da letra nos mostradores de data e dia da semana
      const uint8_t temas[] = {THEME_FLIP, THEME_NEON, THEME_LCD, THEME_FORECAST_LCD, THEME_WORLD_WATCH, THEME_MATRIX, THEME_WORLD};
      const char *nomes[] = {"flip", "neon", "lcd-retro", "previsao-lcd", "mundo-relogio", "matriz", "mundo"};
      for (int k = 0; k < 7; k++) {
        UiState sab = base(14, 37, 25);
        sab.now.tm_wday = 6; sab.now.tm_mon = 1; sab.now.tm_mday = 28; sab.theme = temas[k];
        snprintf(nome, sizeof nome, "acentos-%s-%s", sigla[i], nomes[k]);
        shot(nome, sab, false);
      }
    }
    st.theme = THEME_WEATHER; st.wx.ok = false; st.wx.fail = true;
    snprintf(nome, sizeof nome, "acentos-%s-clima-indisponivel", sigla[i]);
    shot(nome, st, false);
    Frame *f = new Frame();
    uiBegin(f);
    uiUpdateFail();
    snprintf(nome, sizeof nome, "acentos-%s-ota-falhou", sigla[i]);
    save(*f, nome);
    uiBegin(f);
    uiWifiSetup("SmallTV-Recuperacao", "AbCd2345", "192.168.4.1", false, true);
    snprintf(nome, sizeof nome, "acentos-%s-recuperacao", sigla[i]);
    save(*f, nome);
    delete f;
  }
  uiSetLang(lang);
  printf("acentos na tela: %s (pt/es com sinal na mesma largura, ¿ ¡ º, sinais na Outfit dentro da caixa; telas acentos-pt/es/fr/de)\n", fails ? "FALHOU" : "ok");
  return fails;
}

static int testTraducoes() {
  int fails = 0;
  const uint8_t lang = uiLang;
  const char *retorno;
  const auto igual = [](const char *atual, const char *esperado) {
    return strnlen(atual, 48) < 48 && strcmp(atual, esperado) == 0;
  };

  const char *const *esperadas[] = {LANG_TEST_DE, LANG_TEST_RU, LANG_TEST_FR};
  for (int idioma = 0; idioma < 3; idioma++) {
    uiSetLang(3 + idioma);
    for (int i = 0; i < LANG_TEST_N; i++) {
      retorno = trP(PSTR(LANG_TEST_PT[i]), PSTR("EN"), PSTR("ES"));
      if (strcmp(retorno, esperadas[idioma][i]) || strnlen(retorno, 48) >= 48 || !utf8Valido(retorno) || retorno[47] != 0) {
        printf("tradução %s de %s FALHOU\n", idioma == 2 ? "fr" : idioma ? "ru" : "de", LANG_TEST_PT[i]);
        fails++;
      }
    }
  }

  uiSetLang(3);
  fails += !igual(tr("FOCO", "FOCUS", "FOCO"), "FOKUS");
  fails += !igual(tr("PAUSA", "BREAK", "PAUSA"), "PAUSE");
  fails += !igual(tr("Conectando Wi-Fi", "Connecting Wi-Fi", "Conectando Wi-Fi"), "Wi-Fi verbinden");
  fails += !igual(tr("Atualizar firmware", "Update firmware", "Actualizar firmware"), "Firmware aktualisieren");
  fails += !igual(tr("GIF inválido", "Invalid GIF", "GIF inválido"), u8"GIF ungültig");
  retorno = tr("__SEM_TR__", "FALLBACK", "ALTERNATIVA");
  fails += !igual(retorno, "FALLBACK");

  uiSetLang(4);
  fails += !igual(tr("FOCO", "FOCUS", "FOCO"), u8"ФОКУС");
  fails += !igual(tr("PAUSA", "BREAK", "PAUSA"), u8"ПЕРЕРЫВ");
  fails += !igual(tr("Conectando Wi-Fi", "Connecting Wi-Fi", "Conectando Wi-Fi"), u8"Подключение Wi-Fi");
  fails += !igual(tr("Atualizar firmware", "Update firmware", "Actualizar firmware"), u8"Обновить прошивку");
  fails += !igual(tr("GIF inválido", "Invalid GIF", "GIF inválido"), u8"Неверный GIF");
  retorno = tr("__SEM_TR__", "FALLBACK", "ALTERNATIVA");
  fails += !igual(retorno, "FALLBACK");

  const char *esperado[] = {"PT", "EN", "ES"};
  for (int l = 0; l < 3; l++) {
    uiSetLang(l);
    retorno = tr("PT", "EN", "ES");
    fails += !igual(retorno, esperado[l]);
  }

  for (int l = 3; l <= 5; l++) {
    uiSetLang(l);
    for (size_t i = 0; i < sizeof TEMAS_IDIOMA / sizeof TEMAS_IDIOMA[0]; i++) {
      UiState st = base(14, 37, 25);
      st.now.tm_mon = 2; st.now.tm_mday = 16; st.now.tm_wday = 1; st.theme = TEMAS_IDIOMA[i];
      char nome[64];
      snprintf(nome, sizeof nome, "idioma-%s-msg-%s", l == 3 ? "de" : l == 4 ? "ru" : "fr", NOMES_IDIOMA[i]);
      shot(nome, st, false);
    }
    Frame *f = new Frame();
    uiBegin(f);
    uiWifiSetup("SmallTV-Pomodoro", "AbCd2345", "192.168.4.1", false, false);
    save(*f, l == 3 ? "idioma-de-msg-wifi" : "idioma-ru-msg-wifi");
    uiError(tr("GIF inválido", "Invalid GIF", "GIF inválido"));
    save(*f, l == 3 ? "idioma-de-msg-erro" : "idioma-ru-msg-erro");
    uiMessage(tr("Atualizar firmware", "Update firmware", "Actualizar firmware"),
              tr("Envie o firmware pelo painel", "Upload firmware in the panel", "Envía firmware desde el panel"), "", "");
    save(*f, l == 3 ? "idioma-de-msg-atualizacao" : "idioma-ru-msg-atualizacao");
    delete f;
  }

  uiSetLang(lang);
  printf("traducoes: %s (de/ru/fr, fallback inglês, pt/en/es, NUL e telas por idioma)\n", fails ? "FALHOU" : "ok");
  return fails;
}
#include "out/tint_test.inc"

// Tomatinho animado no mostrador Tomate (face_tomate.cpp): em cada estado, um ciclo em passos de 100 ms. Cada quadro
// incremental tem de ser igual ao desenho do zero no mesmo instante, sem piscar, e nada pode ser escrito fora da
// área do tomate (TOM_X0..TOM_X1, TOM_Y0..TOM_Y1). Com a tela apagada (s.dark) nada é escrito. Os quadros vão
// para out/tomate_anim/<estado>_NN.raw (sim/gif_tomate_anim.py faz os GIFs).
static int checkTomateAnim() {
  const int TOM_X0 = 80, TOM_X1 = 168, TOM_Y0 = 100, TOM_Y1 = 204;
  struct Caso { const char *nome; UiState s; int n; };  // n passos de 100 ms: um ciclo inteiro (ou dois) do estado
  std::vector<Caso> casos;
  { UiState t = base(13, 15, 0); t.wx.code = 1; casos.push_back({"dia", t, 60}); }
  { UiState t = base(23, 41, 0); t.wx.code = 0; t.wx.day = false; t.wx.t = 17; casos.push_back({"noite", t, 48}); }
  { UiState t = base(15, 40, 0); t.wx.code = 1; t.today = 8; casos.push_back({"meta", t, 48}); }
  { UiState t = base(17, 52, 0); t.wx.code = 63; t.wx.t = 19; casos.push_back({"chuva", t, 48}); }
  { UiState t = base(16, 20, 0); t.wx.code = 3; t.wx.rainIn = 30; casos.push_back({"chuva_chegando", t, 48}); }
  { UiState t = base(10, 9, 0); t.wx.code = 71; t.wx.t = -2; casos.push_back({"neve", t, 48}); }
  { UiState t = base(13, 15, 0); t.wx.code = 0; t.wx.t = 33; casos.push_back({"calor", t, 64}); }
  int fails = 0;
  Frame *inc = new Frame(), *fresh = new Frame();
  std::vector<uint32_t> log;
  std::vector<uint16_t> before(240 * 240), first(240 * 240);
  uiBlit = nullptr;
  for (Caso &c : casos) {
    UiState s = c.s;
    const int N = c.n;
    s.theme = THEME_TOMATO;
    s.ms = 0;
    uiBegin(inc);
    uiRenderClock(s);
    memcpy(first.data(), inc->px, sizeof inc->px);
    int diff = 0, fora = 0, mudou = 0, flicker = 0, escuro = 0;
    int bx0 = 240, by0 = 240, bx1 = -1, by1 = -1;
    char n[64];
    std::vector<std::vector<uint16_t>> quadros;
    for (int k = 0; k < N; k++) {
      s.ms = k * 100;
      memcpy(before.data(), inc->px, sizeof inc->px);
      log.clear();
      inc->log = &log;
      uiRenderClock(s);
      inc->log = nullptr;
      std::set<uint32_t> flash;
      for (uint32_t e : log) {
        uint32_t i = e >> 16;
        int x = i % 240, y = i / 240;
        if (x < TOM_X0 || x >= TOM_X1 || y < TOM_Y0 || y >= TOM_Y1) fora++;
        if (x < bx0) bx0 = x; if (y < by0) by0 = y; if (x > bx1) bx1 = x; if (y > by1) by1 = y;
        if ((e & 0xFFFF) != before[i] && (e & 0xFFFF) != inc->px[i]) flash.insert(i);
      }
      flicker += flash.size();
      mudou += memcmp(before.data(), inc->px, sizeof inc->px) != 0;
      for (int i = 0; i < 240 * 240; i++) {
        int x = i % 240, y = i / 240;
        if ((x < TOM_X0 || x >= TOM_X1 || y < TOM_Y0 || y >= TOM_Y1) && inc->px[i] != first[i]) fora++;
      }
      quadros.emplace_back(inc->px, inc->px + 240 * 240);
      snprintf(n, sizeof n, "tomate_anim/%s_%02d", c.nome, k);
      save(*inc, n);
    }
    // tela apagada: o tempo anda e nada é escrito
    s.dark = true;
    log.clear();
    inc->log = &log;
    for (int k = N; k < 2 * N; k++) {
      s.ms = k * 100;
      uiRenderClock(s);
    }
    inc->log = nullptr;
    escuro = log.size();
    // cada quadro incremental igual ao desenho do zero no mesmo instante
    for (int k = 0; k < N; k++) {
      UiState z = c.s;
      z.theme = THEME_TOMATO;
      z.ms = k * 100;
      uiBegin(fresh);
      uiRenderClock(z);
      diff += memcmp(quadros[k].data(), fresh->px, sizeof fresh->px) != 0;
    }
    bool ok = !diff && !fora && !flicker && !escuro && mudou;
    printf("tomate animado %-15s %s (%d de %d passos mudaram a tela, area escrita x %d-%d y %d-%d; %d diferentes do zero, %d pixels fora da area, %d piscando, %d escritos com a tela apagada)\n",
           c.nome, ok ? "ok" : "FALHOU", mudou, N, bx0, bx1, by0, by1, diff, fora, flicker, escuro);
    fails += !ok;
  }
  delete inc;
  delete fresh;
  return fails;
}

int main() {
  if (const char *l = getenv("SIM_LANG")) uiSetLang(atoi(l));  // 1 inglês, 2 espanhol, 3 alemão, 4 russo
  // ---- relógio: temas ----
  UiState s = base(14, 37, 25);
  s.theme = THEME_MATRIX;              shot("01_matriz", s, false);
  { UiState t = s; t.weatherOn = false; t.today = 8; t.accent = uiRgb(255, 176, 60); shot("02_matriz_sem_clima_meta", t, false); }
  s.theme = THEME_TOMATO;              shot("03_tomate_dia", s, false);
  { UiState t = base(23, 41, 0); t.theme = THEME_TOMATO; t.wx.code = 0; t.wx.day = false; t.wx.t = 17; shot("04_tomate_noite", t, false); }
  { UiState t = base(17, 52, 0); t.theme = THEME_TOMATO; t.wx.code = 63; t.wx.t = 19; shot("05_tomate_chuva_entardecer", t, false); }
  { UiState t = base(10, 9, 0); t.theme = THEME_TOMATO; t.wx.code = 71; t.wx.t = -2; shot("05b_tomate_neve", t, false); }
  { UiState t = base(13, 15, 0); t.theme = THEME_TOMATO; t.wx.code = 0; t.wx.t = 33; shot("05c_tomate_calor", t, false); }
  { UiState t = base(15, 40, 0); t.theme = THEME_TOMATO; t.wx.code = 1; t.today = 8; shot("05d_tomate_meta", t, false); }
  { UiState t = base(10, 9, 0); t.theme = THEME_ANALOG; shot("06_analogico", t, false); }
  { UiState t = base(8, 5, 0); t.theme = THEME_WEATHER; t.wx.code = 61; t.wx.t = 18.2f; shot("07_clima_chuva", t, false); }
  { UiState t = base(13, 0, 0); t.theme = THEME_WEATHER; t.wx.code = 0; t.wx.t = 31; t.wx.hum = 38; shot("08_clima_sol", t, false); }
  // °F (o firmware converte em makeState: aqui os valores já vêm em °F) e chuva chegando
  auto fahr = [](UiState t) {
    t.fahr = true;
    t.wx.t = t.wx.t * 9 / 5 + 32; t.wx.tmin = t.wx.tmin * 9 / 5 + 32; t.wx.tmax = t.wx.tmax * 9 / 5 + 32;
    for (UiDay &d : t.wx.d) { d.tmin = d.tmin * 9 / 5 + 32; d.tmax = d.tmax * 9 / 5 + 32; }
    return t;
  };
  { UiState t = base(13, 0, 0); t.theme = THEME_WEATHER; t.wx.code = 0; t.wx.t = 40; t.wx.tmax = 41; shot("08b_clima_fahrenheit_calor", fahr(t), false); }
  { UiState t = base(16, 20, 0); t.theme = THEME_WEATHER; t.wx.code = 3; t.wx.rainIn = 15; shot("08c_clima_chuva_chegando", t, false); }
  { UiState t = base(16, 20, 0); t.theme = THEME_TOMATO; t.wx.code = 3; t.wx.rainIn = 30; shot("05e_tomate_chuva_chegando", t, false); }
  { UiState t = base(18, 26, 43); t.theme = THEME_LCD; t.wx.t = 39; shot("16b_lcd_fahrenheit", fahr(t), false); }
  { UiState t = base(9, 0, 0); t.theme = THEME_FORECAST_LCD; t.wx.d[0].tmax = 41; shot("16c_previsao_lcd_fahrenheit", fahr(t), false); }
  { UiState t = base(9, 0, 0); t.theme = THEME_FORECAST_CARDS; t.wx.d[0].tmax = 41; shot("16d_previsao_cartoes_fahrenheit", fahr(t), false); }

  { UiState t = base(14, 37, 24); t.theme = THEME_NEON; shot("14_neon", t, false); }
  { UiState t = base(9, 5, 0); t.theme = THEME_FLIP; shot("15_flip", t, false); }
  { UiState t = base(18, 26, 43); t.theme = THEME_LCD; shot("16_lcd", t, false); }
  { UiState t = base(14, 31, 0); t.theme = THEME_WORDS; shot("17_palavras_meia", t, false); }
  { UiState t = base(2, 46, 0); t.theme = THEME_WORDS; shot("18_palavras_para", t, false); }
  { UiState t = base(11, 58, 0); t.theme = THEME_WORDS; shot("19_palavras_meiodia", t, false); }
  { UiState t = base(8, 23, 0); t.theme = THEME_WORDS; shot("20_palavras_manha", t, false); }
  // Mundo: dia e noite em Florianópolis; o mesmo instante (17:37 UTC) em Tóquio e em Londres (12 h, com foco e chuva)
  { UiState t = base(14, 37, 24); t.theme = THEME_WORLD; shot("21_mundo_dia", t, false); }
  { UiState t = base(23, 10, 41); t.theme = THEME_WORLD; t.wx.rainIn = 0; shot("21b_mundo_noite", t, false); }
  { UiState t = base(2, 37, 24); t.now.tm_yday = 293; t.now.tm_mday = 21; t.now.tm_wday = 3; t.theme = THEME_WORLD;
    t.utcOff = 9 * 3600; t.lat10 = 357; t.lon10 = 1397; t.city = "Tokyo"; shot("21c_mundo_toquio", t, false); }
  { UiState t = base(18, 37, 24); t.theme = THEME_WORLD; t.utcOff = 3600; t.lat10 = 515; t.lon10 = -1; t.city = "London"; t.hour12 = true;
    t.running = true; t.wx.rainIn = 15; shot("21d_mundo_londres_12h", t, false); }
  // Mundo relógio: os mesmos quatro cenários, com o nome da cidade (código FLO, TOK e LON)
  { UiState t = base(14, 37, 24); t.theme = THEME_WORLD_WATCH; shot("22_mundo_relogio_dia", t, false); }
  { UiState t = base(23, 10, 41); t.theme = THEME_WORLD_WATCH; t.wx.rainIn = 0; shot("22b_mundo_relogio_noite", t, false); }
  { UiState t = base(2, 37, 24); t.now.tm_yday = 293; t.now.tm_mday = 21; t.now.tm_wday = 3; t.theme = THEME_WORLD_WATCH;
    t.utcOff = 9 * 3600; t.lat10 = 357; t.lon10 = 1397; t.city = "Tokyo"; shot("22c_mundo_relogio_toquio", t, false); }
  { UiState t = base(18, 37, 24); t.theme = THEME_WORLD_WATCH; t.utcOff = 3600; t.lat10 = 515; t.lon10 = -1; t.city = "London"; t.hour12 = true;
    t.running = true; t.wx.rainIn = 15; shot("22d_mundo_relogio_londres_12h", t, false); }

  // ---- animação da virada do Flip: 14:37 -> 14:38 ----
  {
    Frame *f = new Frame();
    uiBegin(f);
    UiState t = base(14, 37, 58);
    t.theme = THEME_FLIP;
    uiRenderClock(t);
    animFrame = f;
    uiFrameHook = saveAnimFrame;
    t.now.tm_min = 38;
    uiRenderClock(t);
    uiFrameHook = nullptr;
    delete f;
  }

  // ---- prévias da galeria do painel (docs/faces/face-N.png e out/i18n/<idioma>/face-N.raw) ----
  simMkdir("out/i18n");
  for (int t = 0; t < THEME_COUNT; t++) {
    UiState g = t == THEME_ANALOG ? base(10, 9, 30) : base(14, 37, 24);
    g.theme = t;
    char n[16];
    snprintf(n, sizeof n, "face-%d", t);
    shot(n, g, false);
    static Frame refF, langF;
    uiBegin(&refF);
    uiRenderClock(g);
    for (uint8_t l = 1; l <= sizeof PL / sizeof PL[0]; l++) {
      idiomaPrevia(l);
      uiBegin(&langF);
      uiRenderClock(g);
      if (memcmp(langF.px, refF.px, sizeof refF.px) != 0) {
        char dirP[64], outP[128];
        snprintf(dirP, sizeof dirP, "out/i18n/%s", PL[l - 1]);
        simMkdir(dirP);
        snprintf(outP, sizeof outP, "%s/face-%d.raw", dirP, t);
        FILE *of = fopen(outP, "wb");
        if (of) { fwrite(langF.px, 2, 240 * 240, of); fclose(of); }
      }
    }
    idiomaPrevia(0);
  }

  // ---- Pomodoro ----
  UiState p = base(14, 37, 25);
  p.phase = PH_WORK; p.running = true; p.totalMs = 25 * 60000; p.remainingMs = 10 * 60000 + 12000; p.cycleDone = 2;
  p.sessionFoci = 1; p.sessionCycles = 3;
  shot("09_pomo_foco", p, true);
  { UiState t = p; t.phase = PH_SHORT; t.totalMs = 5 * 60000; t.remainingMs = 3 * 60000 + 40000; t.running = false; t.now.tm_sec = 0; shot("10_pomo_pausa_pausado", t, true); }
  { UiState t = p; t.phase = PH_LONG; t.totalMs = 15 * 60000; t.remainingMs = 14 * 60000; t.cycleDone = 4; shot("11_pomo_pausa_longa", t, true); }
  { UiState t = p; t.phase = PH_SHORT; t.totalMs = t.remainingMs = 5 * 60000; t.cycleDone = 3; t.celebrate = true; t.ms = 3 * 160; shot("11b_pomo_fim", t, true); }
  for (int a = 0; a < ACT_COUNT; a++) {  // uma tela por atividade do foco
    UiState t = p;
    t.activity = a;
    char n[32];
    snprintf(n, sizeof n, "11c_pomo_atividade_%d", a);
    shot(n, t, true);
  }

  // ---- telas avulsas ----
  { Frame *f = new Frame(); uiBegin(f); uiMessage("Configure o Wi-Fi", "SmallTV-Pomodoro", "Conecte nessa rede e abra", "http://192.168.4.1"); save(*f, "12_portal"); delete f; }
  { Frame *f = new Frame(); uiBegin(f);  // tela de início: etapa do Wi-Fi, da hora e pronto
    uiMessage("SmallTV Pomodoro", "Conectando Wi-Fi", "v1.0", ""); uiBootProgress(300, 0); save(*f, "12b_inicio_wifi");
    uiMessage("Acertando a hora", "smalltv-1a2b.local", "192.168.1.108", ""); uiBootProgress(900, 1); save(*f, "12c_inicio_hora");
    uiMessage("Conectado", "smalltv-1a2b.local", "192.168.1.108", ""); uiBootProgress(900, 2); save(*f, "12d_inicio_pronto"); delete f; }
  { Frame *f = new Frame(); uiBegin(f);  // sem hora: o mostrador com o indicador "sincronizando"
    UiState t = base(14, 58, 50); t.timeOk = false; t.theme = 0; uiRenderClock(t); uiSyncHint(400); save(*f, "12e_sem_hora"); delete f; }
  {  // atualização pela rede: envio, reinício e falha, em pt/en/es/de (ota_update.cpp)
    static const char *const L[4] = {"pt", "en", "es", "de"};
    for (uint8_t l = 0; l < 4; l++) {
      uiSetLang(l);
      Frame *f = new Frame();
      uiBegin(f);
      char nome[40];
      uiUpdateBegin();
      for (uint8_t p = 0; p <= 37; p++) uiUpdateProgress(p);  // como no envio: só o que muda
      snprintf(nome, sizeof nome, "12f_atualizando_%s", L[l]); save(*f, nome);
      uiUpdateDone();
      snprintf(nome, sizeof nome, "12g_reiniciando_%s", L[l]); save(*f, nome);
      uiUpdateFail();
      snprintf(nome, sizeof nome, "12h_falha_%s", L[l]); save(*f, nome);
      delete f;
    }
    uiSetLang(0);
  }
  { Frame *f = new Frame(); uiBegin(f); uiColorTest(); save(*f, "13_teste_cores"); delete f; }
  { Frame *f = new Frame(); uiBegin(f); uiVcomTest(0x20, true); uiVcomTest(0x1C, false); save(*f, "13b_anti_fantasma"); delete f; }

  assetSheet();

  // ---- redesenho incremental ----
  int fails = 0;
  fails += testIdiomaTela();
  fails += testTraducoes();
  fails += testAcentosTela();
  fails += checkSetupQr();
  for (int t = 0; t < THEME_COUNT; t++) {
    UiState st = base(14, 58, 50);
    st.theme = t;
    // nome do arquivo a partir do registro (faces_list.h), sem acentos nem espaços
    char slug[32];
    int k = 0;
    for (const unsigned char *p = (const unsigned char *)uiFaceName(t); *p && k < 30; p++) {
      if (*p == 0xC3 && p[1]) {  // á â ã à é ê í ó ô õ ú ç em UTF-8
        unsigned char c = *++p;
        slug[k++] = c >= 0xA0 && c <= 0xA5 ? 'a' : c == 0xA7 ? 'c' : c >= 0xA8 && c <= 0xAB ? 'e' : c >= 0xAC && c <= 0xAF ? 'i' : c >= 0xB2 && c <= 0xB6 ? 'o' : c >= 0xB9 && c <= 0xBC ? 'u' : '_';
      } else slug[k++] = *p == ' ' ? '_' : (*p >= 'A' && *p <= 'Z' ? *p + 32 : *p);
    }
    slug[k] = 0;
    fails += checkIncremental(slug, st, false) != 0;
  }
  {  // nomes de dia/mês mudam de largura: de/ru também precisam apagar todos os pixels antigos
    const uint8_t idiomaInicial = uiLang;
    for (int l = 3; l <= 5; l++) {
      uiSetLang(l);
      for (int t = 0; t < THEME_COUNT; t++) {
        UiState st = base(14, 58, 50);
        st.theme = t;
        char nome[32];
        snprintf(nome, sizeof nome, "%s_%02d", l == 3 ? "de" : l == 4 ? "ru" : "fr", t);
        fails += checkIncremental(nome, st, false) != 0;
      }
    }
    uiSetLang(idiomaInicial);
  }
  fails += checkIncremental("pomodoro", p, true) != 0;
  fails += checkTransitions(p);
  fails += checkSlide();
  fails += checkRodizioPacotes();
  fails += checkTomateAnim();
  fails += checkLcdCurtain();
  checkWorldCost();
  fails += testPackages(p);
  fails += testEditorModels();
  fails += testSpriteLimits();
  fails += testSpriteOracle(2000, 8, 10);
  fails += testSpriteOracle(2000, 16, 10, 2);
  fails += testOverlay();
  fails += testMenosFontes();
  fails += testTextoCorre();
  fails += testMetaLonga();
  fails += testAlemao();
  fails += testRusso();
  fails += testSemClima();
  fails += testAnimacaoDesligada();
  fails += testMotion();
  fails += testMuitasAreas();
  fails += TintTest::run();
  return fails;
}
