// Testes do overlay do álbum (pílulas nos 4 cantos com rotação hora/dia/clima, barra preta
// discreta embaixo/em cima com recorte de GIF e modo variado por foto).
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#ifndef __LINUX__
#define __LINUX__
#endif
#include "../smalltv-pomodoro/src/AnimatedGIF/AnimatedGIF.h"
#include "../smalltv-pomodoro/album_gif_renderer.h"

#define CHECK(c) do { if (!(c)) { printf("FALHA album_clock linha %d: %s\n", __LINE__, #c); return 1; } } while (0)

struct FakeTft {
  uint16_t fb[240 * 240] = {};
  int wx = 0, wy = 0, ww = 0, wh = 0, cx = 0, cy = 0;
  int writes = 0;
  uint32_t pixelsWritten = 0;
  void clear(uint16_t be = 0) {
    for (int i = 0; i < 240 * 240; i++) fb[i] = be;
  }
  void startWrite() { writes++; }
  void endWrite() { writes--; }
  void setAddrWindow(int x, int y, int w, int h) {
    wx = x; wy = y; ww = w; wh = h; cx = 0; cy = 0;
  }
  void writePixelsBE(const uint16_t *p, int n) {
    pixelsWritten += (uint32_t)n;
    for (int i = 0; i < n; i++) {
      int sx = wx + cx, sy = wy + cy;
      if (sx >= 0 && sx < 240 && sy >= 0 && sy < 240) fb[sy * 240 + sx] = p[i];
      if (++cx >= ww) { cx = 0; cy++; }
    }
  }
  void fillRect(int x, int y, int w, int h, uint16_t c) {
    uint16_t be = albumGifSwap16(c);
    for (int py = y; py < y + h; py++)
      for (int px = x; px < x + w; px++)
        if (px >= 0 && px < 240 && py >= 0 && py < 240) fb[py * 240 + px] = be;
  }
};

static double srgbChan(int v, int maxv) {
  double s = (double)v / (double)maxv;
  return s <= 0.04045 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
}

static double luminanceBE(uint16_t be) {
  uint16_t le = albumGifSwap16(be);
  int r5 = (le >> 11) & 31, g6 = (le >> 5) & 63, b5 = le & 31;
  int r8 = (r5 << 3) | (r5 >> 2), g8 = (g6 << 2) | (g6 >> 4), b8 = (b5 << 3) | (b5 >> 2);
  return 0.2126 * srgbChan(r8, 255) + 0.7152 * srgbChan(g8, 255) + 0.0722 * srgbChan(b8, 255);
}

static int countMaskPixels(const AlbumClockOverlay &c) {
  int n = 0;
  for (int ly = 0; ly < ALBUM_CLK_H; ly++)
    for (int lx = 0; lx < ALBUM_CLK_W; lx++)
      if (c.mask[ly * ALBUM_CLK_STRIDE + (lx >> 3)] & (1u << (lx & 7))) n++;
  return n;
}

static int countColorRect(const FakeTft &t, int x0, int y0, int x1, int y1, uint16_t colorBE) {
  int n = 0;
  for (int y = y0; y < y1; y++)
    for (int x = x0; x < x1; x++)
      if (t.fb[y * 240 + x] == colorBE) n++;
  return n;
}

static AlbumOverlayData baseData(uint8_t mode = 1) {
  AlbumOverlayData d;
  d.mode = mode;
  d.infoMode = 0;
  d.slot = 0;
  d.lang = 0;
  d.timeOk = true;
  d.hour12 = false;
  d.hour = 14;
  d.min = 35;
  d.wday = 1;  // SEG
  d.mday = 30;
  d.mon = 11;
  d.wxOk = true;
  d.temp = 20;
  d.wxCode = 95;
  d.wxDay = true;
  return d;
}

int main() {
  AlbumClockOverlay clk;

  // 1. Modo 0 desligado, modos 1..4 nas 4 esquinas e cache
  AlbumOverlayData d0 = baseData(0);
  CHECK(albumOverlayPrepare(clk, d0));
  CHECK(!clk.active && !clk.isBar() && clk.kind == ALBUM_OV_NONE && clk.viewY0 == 0 && clk.viewY1 == 240);
  CHECK(!albumOverlayPrepare(clk, d0));  // idempotente

  struct PosExp { uint8_t pos; int16_t x, y; };
  const PosExp exps[4] = {
    {1, 240 - ALBUM_CLK_MARGIN - ALBUM_CLK_W, 240 - ALBUM_CLK_MARGIN - ALBUM_CLK_H},
    {2, ALBUM_CLK_MARGIN, 240 - ALBUM_CLK_MARGIN - ALBUM_CLK_H},
    {3, 240 - ALBUM_CLK_MARGIN - ALBUM_CLK_W, ALBUM_CLK_MARGIN},
    {4, ALBUM_CLK_MARGIN, ALBUM_CLK_MARGIN},
  };
  for (auto e : exps) {
    AlbumOverlayData d = baseData(e.pos);
    d.hour = 9; d.min = 5;
    CHECK(albumOverlayPrepare(clk, d));
    CHECK(clk.active && clk.kind == ALBUM_OV_PILL && clk.x == e.x && clk.y == e.y);
    CHECK(!albumOverlayPrepare(clk, d));
  }

  // "--:--" quando sem hora sincronizada
  {
    AlbumOverlayData d = baseData(1);
    d.timeOk = false;
    CHECK(albumOverlayPrepare(clk, d));
    CHECK(countMaskPixels(clk) > 40);
  }

  // 2. Rotação da pílula: slot 0 (hora) -> slot 1 (SEG 30 / RU 30/11) -> slot 2 (clima + ícone)
  {
    AlbumOverlayData d = baseData(1);
    CHECK(albumOverlayPrepare(clk, d));
    int pxHora = countMaskPixels(clk);
    d.slot = 1;
    CHECK(albumOverlayPrepare(clk, d));
    int pxDia = countMaskPixels(clk);
    CHECK(pxDia > 60 && pxDia != pxHora);
    // Russo não usa wday latino -> mostra 30/11
    d.lang = 4;
    CHECK(albumOverlayPrepare(clk, d));
    int pxDiaRu = countMaskPixels(clk);
    CHECK(pxDiaRu > 60 && pxDiaRu != pxDia);
    // Clima: ícone 12x12 + "20°"
    d.lang = 0;
    d.slot = 2;
    CHECK(albumOverlayPrepare(clk, d));
    int pxClima = countMaskPixels(clk);
    CHECK(pxClima > 120);
    // Em modo infoMode=1 (só hora), slot != 0 cai de volta no slot 0
    d.infoMode = 1;
    CHECK(albumOverlayPrepare(clk, d));
    CHECK(clk.last.slot == 0 && countMaskPixels(clk) == pxHora);
  }

  // 3. Modo 7 (Variar por foto) alterna barra embaixo -> canto sup dir -> barra em cima -> canto inf esq
  CHECK(albumOverlayResolveMode(7, 0) == 5);
  CHECK(albumOverlayResolveMode(7, 1) == 3);
  CHECK(albumOverlayResolveMode(7, 2) == 6);
  CHECK(albumOverlayResolveMode(7, 3) == 2);
  CHECK(albumOverlayResolveMode(7, 4) == 5);
  CHECK(albumOverlayResolveMode(4, 3) == 4);

  // 4. Contraste na pílula e blend em linha RGB565 BE
  {
    AlbumOverlayData d = baseData(1);
    d.hour = 23; d.min = 45;
    CHECK(albumOverlayPrepare(clk, d));
    uint16_t row[240];
    int textPx = 0, pillPx = 0;
    for (int y = 0; y < 240; y++) {
      for (int x = 0; x < 240; x++) row[x] = 0xFFFFu;
      albumClockBlendRowBE(row, 0, y, 240, clk);
      if (y >= clk.y && y < clk.y + ALBUM_CLK_H) {
        int ly = y - clk.y;
        for (int lx = 0; lx < ALBUM_CLK_W; lx++) {
          uint16_t c = row[clk.x + lx];
          if (!albumClockInPill(lx, ly)) CHECK(c == 0xFFFFu);
          else if (clk.mask[ly * ALBUM_CLK_STRIDE + (lx >> 3)] & (1u << (lx & 7))) { CHECK(c == 0xFFFFu); textPx++; }
          else { CHECK(c == albumClockDarkenBE(0xFFFFu)); pillPx++; }
        }
      }
    }
    CHECK(textPx > 50 && pillPx > 1200 && clk.touched);
  }
  double contrast = (luminanceBE(0xFFFFu) + 0.05) / (luminanceBE(albumClockDarkenBE(0xFFFFu)) + 0.05);
  CHECK(contrast >= 5.9);

  // 5. Barra discreta embaixo (mode=5) e em cima (mode=6): requadro, divisores, hora/dia/clima coloridos e modo só-hora
  FakeTft tft;
  uint16_t row[240];
  {
    AlbumOverlayData d = baseData(5);  // barra embaixo
    CHECK(albumOverlayPrepare(clk, d));
    CHECK(clk.isBar() && !clk.active && clk.kind == ALBUM_OV_BAR_BOT && clk.barY0 == 210 && clk.viewY0 == 0 && clk.viewY1 == 210);
    tft.clear(0xBEEFu);
    tft.pixelsWritten = 0;
    albumBarPaint(tft, row, clk);
    CHECK(tft.writes == 0 && tft.pixelsWritten == 240u * ALBUM_BAR_H);
    // Área da imagem [0, 210) intacta
    CHECK(countColorRect(tft, 0, 0, 240, 210, 0xBEEFu) == 240 * 210);
    // Linha divisória no topo da barra (y=210)
    CHECK(tft.fb[210 * 240 + 10] == albumOvBe(31, 37, 54));
    // Hora branca à esquerda, dia/data ao centro, ícone colorido + temp à direita
    CHECK(countColorRect(tft, 8, 212, 74, 240, 0xFFFFu) > 40);
    CHECK(countColorRect(tft, 84, 212, 150, 240, albumOvBe(142, 152, 173)) > 15);
    CHECK(countColorRect(tft, 84, 212, 150, 240, albumOvBe(220, 227, 240)) > 20);
    CHECK(countColorRect(tft, 156, 212, 232, 240, albumOvBe(255, 210, 63)) > 5);  // raio tempestade
    CHECK(countColorRect(tft, 156, 212, 232, 240, 0xFFFFu) > 25);  // temperatura

    // Modo só a hora (infoMode = 1)
    d.infoMode = 1;
    CHECK(albumOverlayPrepare(clk, d));
    albumBarPaint(tft, row, clk);
    CHECK(countColorRect(tft, 88, 212, 152, 240, 0xFFFFu) > 40);
    CHECK(countColorRect(tft, 0, 212, 60, 240, 0xFFFFu) == 0);
  }
  {
    AlbumOverlayData d = baseData(6);  // barra em cima
    CHECK(albumOverlayPrepare(clk, d));
    CHECK(clk.isBar() && clk.kind == ALBUM_OV_BAR_TOP && clk.barY0 == 0 && clk.viewY0 == 30 && clk.viewY1 == 240);
    tft.clear(0xBEEFu);
    albumBarPaint(tft, row, clk);
    CHECK(tft.writes == 0);
    CHECK(tft.fb[29 * 240 + 100] == albumOvBe(31, 37, 54));  // linha divisória embaixo da barra
    CHECK(countColorRect(tft, 0, 30, 240, 240, 0xBEEFu) == 240 * 210);
  }

  // 6. albumGifDraw com recorte para barra embaixo [0, 210) e barra em cima [30, 240)
  uint16_t pal[256] = {};
  uint16_t redBE = albumGifSwap16(0xF800u);
  uint16_t blueBE = albumGifSwap16(0x001Fu);
  pal[0] = 0xFFFFu;
  pal[1] = redBE;
  pal[2] = blueBE;
  {
    AlbumGifRenderState st;
    std::vector<uint8_t> pixels(240, 1);  // GIF 240x240 vermelho com offY=-15 e clip [0, 210)
    GIFDRAW d{};
    d.iWidth = 240; d.iHeight = 240; d.pPalette = pal; d.pPixels = pixels.data();
    tft.clear(0x1234u);
    for (int y = 0; y < 240; y++) {
      d.y = y;
      albumGifDraw(st, tft, row, 0, -15, 1, &d, nullptr, 0, 210);
    }
    CHECK(tft.writes == 0);
    CHECK(countColorRect(tft, 0, 0, 240, 210, redBE) == 240 * 210);
    CHECK(countColorRect(tft, 0, 210, 240, 240, 0x1234u) == 240 * 30);  // barra 100% intocada!
  }
  {
    AlbumGifRenderState st;
    std::vector<uint8_t> pixels(120, 2);  // GIF 120x120 scale=2 transparente + clip [30, 240)
    for (int x = 0; x < 60; x++) pixels[x] = 9;
    GIFDRAW d{};
    d.iWidth = 120; d.iHeight = 120; d.ucHasTransparency = 1; d.ucTransparent = 9;
    d.pPalette = pal; d.pPixels = pixels.data();
    tft.clear(0x1234u);
    for (int y = 0; y < 120; y++) {
      d.y = y;
      albumGifDraw(st, tft, row, 0, 15, 2, &d, nullptr, 30, 240);
    }
    CHECK(tft.writes == 0);
    CHECK(countColorRect(tft, 0, 0, 240, 30, 0x1234u) == 240 * 30);  // barra superior intocada!
    CHECK(countColorRect(tft, 120, 30, 240, 240, blueBE) == 120 * 210);
  }

  // 7. GIF com pílula no scale=1 e scale=2 preservando linhas repetidas
  {
    AlbumOverlayData d = baseData(4);
    d.hour = 8; d.min = 22;
    CHECK(albumOverlayPrepare(clk, d));
    AlbumGifRenderState st;
    std::vector<uint8_t> pixels(120, 1);
    GIFDRAW g{};
    g.iWidth = 120; g.iHeight = 120; g.pPalette = pal; g.pPixels = pixels.data();
    tft.clear(0);
    clk.touched = false;
    for (int y = 0; y < 120; y++) {
      g.y = y;
      albumGifDraw(st, tft, row, 0, 0, 2, &g, &clk, clk.viewY0, clk.viewY1);
    }
    CHECK(tft.writes == 0 && clk.touched);
    for (int ly = 0; ly < ALBUM_CLK_H; ly++) {
      for (int lx = 0; lx < ALBUM_CLK_W; lx++) {
        uint16_t px = tft.fb[(clk.y + ly) * 240 + (clk.x + lx)];
        if (!albumClockInPill(lx, ly)) CHECK(px == redBE);
        else if (clk.mask[ly * ALBUM_CLK_STRIDE + (lx >> 3)] & (1u << (lx & 7))) CHECK(px == 0xFFFFu);
        else CHECK(px == albumClockDarkenBE(redBE));
      }
    }
    CHECK(tft.fb[(clk.y + 1) * 240 + (clk.x + ALBUM_CLK_W + 2)] == redBE);
  }

  printf("album_clock: ok (contraste %.2f:1, 7 modos + barra requadrada)\n", contrast);
  return 0;
}
