// Teste unitario, de renderizacao e fuzzing do motor pxscene (PXS1) usando santuario.pxs.
// Uso: pxscene_test [caminho_pxs] [casos_fuzz]
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include "../smalltv-pomodoro/ui_kit.h"
#include "../smalltv-pomodoro/facepack.h"
#include "../smalltv-pomodoro/pxscene.h"

class SimTela : public Adafruit_GFX {
 public:
  uint16_t px[240 * 240];
  SimTela() : Adafruit_GFX(240, 240) { memset(px, 0, sizeof px); }
  void drawPixel(int16_t x, int16_t y, uint16_t c) override {
    if (x >= 0 && y >= 0 && x < 240 && y < 240) px[y * 240 + x] = c;
  }
};

static void writePpm(const char *path, const uint16_t *px) {
  FILE *fp = fopen(path, "wb");
  if (!fp) return;  // pasta out/ opcional em execucoes isoladas
  fprintf(fp, "P6\n240 240\n255\n");
  for (int i = 0; i < 240 * 240; i++) {
    uint16_t v = px[i];
    uint8_t r5 = (v >> 11) & 31, g6 = (v >> 5) & 63, b5 = v & 31;
    uint8_t rgb[3] = {
      (uint8_t)((r5 << 3) | (r5 >> 2)),
      (uint8_t)((g6 << 2) | (g6 >> 4)),
      (uint8_t)((b5 << 3) | (b5 >> 2))
    };
    fwrite(rgb, 1, 3, fp);
  }
  fclose(fp);
}

static UiState makeUi(int h, int m, bool day, float temp, uint32_t ms) {
  UiState s;
  memset(&s, 0, sizeof s);
  s.timeOk = true;
  s.now.tm_year = 126;
  s.now.tm_mon = 11;
  s.now.tm_mday = 2;
  s.now.tm_wday = 3;
  s.now.tm_hour = h;
  s.now.tm_min = m;
  s.now.tm_sec = 0;
  s.theme = THEME_PACK;
  s.accent = uiRgb(242, 242, 242);
  s.weatherOn = true;
  s.wx.ok = true;
  s.wx.t = temp;
  s.wx.day = day;
  s.nightMode = day ? 1 : 2;
  s.ms = ms;
  return s;
}

static uint32_t rng = 0x51C39E11u;
static uint32_t nextRand(uint32_t n) {
  rng ^= rng << 13;
  rng ^= rng >> 17;
  rng ^= rng << 5;
  return n ? rng % n : 0;
}

static void expectReject(const std::vector<uint8_t> &buf, const char *label) {
  char err[96] = {0};
  std::vector<uint8_t> tmp = buf;
  bool ok = facePackLoad((char *)tmp.data(), tmp.size(), err, sizeof err);
  if (ok || facePackLoaded() || !err[0]) {
    fprintf(stderr, "ERRO: deveria recusar caso \"%s\" (ok=%d, err=%s)\n", label, (int)ok, err);
    exit(1);
  }
}

int main(int argc, char **argv) {
  const char *pxsPath = argc > 1 ? argv[1] : "../pesquisas/pxscene-demo/santuario.pxs";
  int fuzzCases = argc > 2 ? atoi(argv[2]) : 500;
  if (fuzzCases < 1) fuzzCases = 1;

  FILE *fp = fopen(pxsPath, "rb");
  if (!fp) {
    perror(pxsPath);
    return 1;
  }
  fseek(fp, 0, SEEK_END);
  long sz = ftell(fp);
  fseek(fp, 0, SEEK_SET);
  std::vector<uint8_t> data((size_t)sz);
  if (fread(data.data(), 1, (size_t)sz, fp) != (size_t)sz) {
    fclose(fp);
    return 1;
  }
  fclose(fp);

  SimTela tela;
  uiBegin(&tela);
  uiSetLang(0);

  // 1. Carga via arquivo em disco (pxSceneLoadFile) e conferencia dos metadados + orcamento de RAM
  char err[96] = {0};
  if (!pxSceneLoadFile(pxsPath, err, sizeof err)) {
    fprintf(stderr, "ERRO pxSceneLoadFile %s: %s\n", pxsPath, err);
    return 1;
  }
  if (!facePackLoaded() || !facePackIsScene() || !facePackId()[0] ||
      (strstr(pxsPath, "santuario") && strcmp(facePackId(), "santuario-penhasco") != 0) ||
      facePackSpriteBytes() == 0 || facePackSpriteBytes() > 10240) {
    fprintf(stderr, "ERRO nos metadados/RAM (id=%s, bytes=%u)\n", facePackId(), (unsigned)facePackSpriteBytes());
    return 1;
  }
  char diskId[24];
  snprintf(diskId, sizeof diskId, "%s", facePackId());
  uint16_t diskBytes = facePackSpriteBytes();
  facePackUnload();

  // 2. Carga via memoria (facePackLoad) conferindo paridade e renderizacao em 10 instantes
  if (!facePackLoad((char *)data.data(), data.size(), err, sizeof err)) {
    fprintf(stderr, "ERRO ao carregar %s: %s\n", pxsPath, err);
    return 1;
  }
  if (strcmp(facePackId(), diskId) != 0 || facePackSpriteBytes() != diskBytes) {
    fprintf(stderr, "ERRO: divergencia entre pxSceneLoadFile e facePackLoad\n");
    return 1;
  }

  uiInvalidate();
  uiRenderClock(makeUi(14, 25, true, 23.4f, 0));
  std::vector<uint16_t> prevFrame(tela.px, tela.px + 240 * 240);
  std::vector<uint16_t> day0 = prevFrame;

  int stepsMoved = 0;
  for (int i = 1; i <= 9; i++) {
    uiRenderClock(makeUi(14, 25, true, 23.4f, (uint32_t)(i * 100)));
    int diffStep = 0;
    for (int p = 0; p < 240 * 240; p++) {
      if (tela.px[p] != prevFrame[p]) diffStep++;
    }
    if (diffStep > 0) stepsMoved++;
    prevFrame.assign(tela.px, tela.px + 240 * 240);
  }
  if (stepsMoved < 8) {
    fprintf(stderr, "ERRO: animacao nao avancou nos 10 quadros (%d/9 mudaram)\n", stepsMoved);
    return 1;
  }

  uiRenderClock(makeUi(14, 25, true, 23.4f, 1800));
  std::vector<uint16_t> day1800(tela.px, tela.px + 240 * 240);
  writePpm("out/pxscene_dia.ppm", day1800.data());

  uiRenderClock(makeUi(23, 10, false, 17.2f, 1800));
  std::vector<uint16_t> night1800(tela.px, tela.px + 240 * 240);
  writePpm("out/pxscene_noite.ppm", night1800.data());

  int diffAnim = 0, diffNight = 0;
  for (int i = 0; i < 240 * 240; i++) {
    if (day0[i] != day1800[i]) diffAnim++;
    if (day1800[i] != night1800[i]) diffNight++;
  }
  if (diffAnim < 500 || diffNight < 10000) {
    fprintf(stderr, "ERRO: pouca diferenca anim=%d noite=%d\n", diffAnim, diffNight);
    return 1;
  }
  printf("pxscene_test: carregado (%s, heap=%u B, frameMs=%u), %d/9 passos animados, diffAnim=%d px, diffNoite=%d px\n",
         facePackId(), (unsigned)facePackSpriteBytes(), (unsigned)facePackFrameMs(), stepsMoved, diffAnim, diffNight);

  facePackUnload();
  if (facePackLoaded() || facePackIsScene()) {
    fprintf(stderr, "ERRO: unload nao limpou estado\n");
    return 1;
  }

  // 2b. HUD configuravel por flags (0=topo-esq, 1=topo-dir, 5=oculto)
  {
    std::vector<uint8_t> b = data;
    b[6] = 5;  // oculta HUD
    if (!facePackLoad((char *)b.data(), b.size(), err, sizeof err)) {
      fprintf(stderr, "ERRO ao testar flags=5: %s\n", err);
      return 1;
    }
    uiInvalidate();
    uiRenderClock(makeUi(14, 25, true, 23.4f, 0));
    int diffHudHidden = 0;
    for (int i = 0; i < 240 * 240; i++) if (tela.px[i] != day0[i]) diffHudHidden++;
    if (diffHudHidden < 300) {
      fprintf(stderr, "ERRO: flags=5 nao ocultou o HUD (diff=%d)\n", diffHudHidden);
      return 1;
    }
    facePackUnload();
    b[6] = 1;  // topo-direita
    if (!facePackLoad((char *)b.data(), b.size(), err, sizeof err)) {
      fprintf(stderr, "ERRO ao testar flags=1: %s\n", err);
      return 1;
    }
    uiInvalidate();
    uiRenderClock(makeUi(14, 25, true, 23.4f, 0));
    int diffHudRight = 0;
    for (int i = 0; i < 240 * 240; i++) if (tela.px[i] != day0[i]) diffHudRight++;
    if (diffHudRight < 500) {
      fprintf(stderr, "ERRO: flags=1 nao moveu o HUD (diff=%d)\n", diffHudRight);
      return 1;
    }
    facePackUnload();
  }

  // 3. Recusas explicitas de entradas invalidas
  {
    std::vector<uint8_t> b(data.begin(), data.begin() + 32);
    expectReject(b, "cabecalho truncado 32 B");
  }
  {
    std::vector<uint8_t> b = data;
    b[3] = '2';
    expectReject(b, "magic PXS2");
  }
  {
    std::vector<uint8_t> b = data;
    b[4] = 2; b[5] = 0;
    expectReject(b, "versao 2");
  }
  {
    std::vector<uint8_t> b = data;
    b[12] = 0;
    expectReject(b, "scale 0");
    b[12] = 4;
    expectReject(b, "scale 4");
  }
  {
    std::vector<uint8_t> b = data;
    b[8] = 200; b[9] = 0; b[12] = 2;  // 200 * 2 = 400 > 240
    expectReject(b, "w*scale > 240");
  }
  {
    std::vector<uint8_t> b = data;
    uint8_t palCnt = b[14], palCols = b[15];
    uint16_t realCols = palCols ? palCols : 256;
    size_t opsOff = 74 + (size_t)palCnt * realCols * 2;
    if (b[16] > 0 && opsOff + 6 <= b.size()) {
      b[opsOff + 1] = (uint8_t)(realCols - 1);  // start + count > palColors
      b[opsOff + 2] = 2;
      expectReject(b, "palOp fora da paleta");
    }
  }
  {
    std::vector<uint8_t> b = data;
    uint8_t palCnt = b[14], palCols = b[15], nOps = b[16];
    size_t layOff = 74 + (size_t)palCnt * (palCols ? palCols : 256) * 2 + (size_t)nOps * 6;
    if (layOff + 22 <= b.size()) {
      b[layOff + 18] = 0xFF; b[layOff + 19] = 0xFF; b[layOff + 20] = 0xFF; b[layOff + 21] = 0x7F;
      expectReject(b, "layer dataLen fora do arquivo");
    }
  }

  // 4. Fuzzing binario deterministico
  int accepted = 0;
  for (int k = 0; k < fuzzCases; k++) {
    std::vector<uint8_t> mut = data;
    if (k < 40) {
      mut.resize(nextRand(mut.size()));
    } else {
      for (int m = 1 + (int)nextRand(4); m-- && !mut.empty();) {
        size_t pos = nextRand(mut.size());
        switch (nextRand(5)) {
          case 0: mut[pos] = (uint8_t)nextRand(256); break;
          case 1: mut.resize(pos); break;
          case 2: if (pos + 2 <= mut.size()) { mut[pos] = 0xFF; mut[pos + 1] = 0xFF; } break;
          case 3: if (pos < 74) mut[pos] = (uint8_t)nextRand(256); break;
          default: if (!mut.empty()) std::swap(mut[pos], mut[nextRand(mut.size())]); break;
        }
      }
    }
    if (facePackLoad((char *)mut.data(), mut.size(), err, sizeof err)) {
      accepted++;
      uiInvalidate();
      uiRenderClock(makeUi(14, 25, (k & 1) == 0, 22.0f, (uint32_t)(k * 100)));
      uiRenderClock(makeUi(23, 10, (k & 1) != 0, 18.0f, (uint32_t)(k * 100 + 100)));
      facePackUnload();
    }
  }
  printf("pxscene_test: recusas explicitas ok; %d casos de fuzz ok (aceitos=%d)\n", fuzzCases, accepted);
  return 0;
}
