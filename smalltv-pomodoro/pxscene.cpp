// pxscene.cpp — adaptador SmallTV para o motor portavel pxscene_core.h (PXS1 / .pxs).
// Mantem ~4 B de RAM fixa (ponteiro unico) e zero IRAM extra; toda alocacao fica no heap
// apenas enquanto uma cena .pxs esta ativa.
#include "pxscene.h"
#include "pxscene_core.h"
#include "ui_kit.h"
#include <math.h>
#include <stdio.h>

#ifdef ESP8266
#include <FS.h>
#include <LittleFS.h>
#endif

struct PxSceneHost {
  PxCore *core;
  uint8_t *memCopy;
  size_t memLen;
  char filePath[44];
  char desc[4];
};

static PxSceneHost *pxHost = nullptr;

static size_t memRead(void *ctx, uint32_t off, uint8_t *dst, size_t len) {
  const PxSceneHost *h = (const PxSceneHost *)ctx;
  if (!h->memCopy || off >= h->memLen) return 0;
  size_t avail = h->memLen - off;
  if (len > avail) len = avail;
  memcpy(dst, h->memCopy + off, len);
  return len;
}

#ifdef ESP8266
static size_t fsRead(void *ctx, uint32_t off, uint8_t *dst, size_t len) {
  File *f = (File *)ctx;
  if (!f || !*f) return 0;
  if (f->position() != off && !f->seek(off)) return 0;
  return f->read(dst, len);
}
#endif

void pxSceneUnload() {
  if (!pxHost) return;
  pxCoreFree(pxHost->core);
  free(pxHost->memCopy);
  free(pxHost);
  pxHost = nullptr;
}

bool pxSceneLoaded() { return pxHost != nullptr && pxHost->core != nullptr; }

uint16_t pxSceneFrameMs() {
  if (!pxSceneLoaded() || !pxHost->core->fps) return 100;
  uint16_t ms = (uint16_t)(1000u / pxHost->core->fps);
  return ms < 50 ? 50 : ms > 200 ? 200 : ms;
}

uint16_t pxSceneBytes() {
  return pxSceneLoaded() ? pxHost->core->heapBytes : 0;
}

const char *pxSceneId() { return pxSceneLoaded() ? pxHost->core->id : ""; }
const char *pxSceneName() { return pxSceneLoaded() ? pxHost->core->name : ""; }
const char *pxSceneDesc() { return pxSceneLoaded() ? pxHost->desc : ""; }
const char *pxSceneAuthor() { return "pxscene"; }

void pxSceneRelocate(const char *path) {
  if (!pxHost || !path) return;
  snprintf(pxHost->filePath, sizeof pxHost->filePath, "%s", path);
}

bool pxSceneLoadMem(const uint8_t *buf, size_t len, char *err, size_t errLen) {
  pxSceneUnload();
  if (!buf || len < 74 || len > PX_MAX_FILE) {
    if (err && errLen) snprintf(err, errLen, "arquivo pxs fora do limite");
    return false;
  }
  PxSceneHost *h = (PxSceneHost *)calloc(1, sizeof(PxSceneHost));
  uint8_t *cp = (uint8_t *)malloc(len);
  if (!h || !cp) {
    free(cp);
    free(h);
    if (err && errLen) snprintf(err, errLen, "sem memoria para o pacote");
    return false;
  }
  memcpy(cp, buf, len);
  h->memCopy = cp;
  h->memLen = len;
  h->core = pxCoreLoad(memRead, h, len, err, errLen);
  if (!h->core) {
    free(cp);
    free(h);
    return false;
  }
  pxHost = h;
  return true;
}

bool pxSceneLoadFile(const char *path, char *err, size_t errLen) {
#ifdef ESP8266
  pxSceneUnload();
  if (!path) return false;
  File f = LittleFS.open(path, "r");
  if (!f) {
    if (err && errLen) snprintf(err, errLen, "arquivo nao encontrado");
    return false;
  }
  f.setTimeout(0);
  size_t sz = f.size();
  PxSceneHost *h = (PxSceneHost *)calloc(1, sizeof(PxSceneHost));
  if (!h) {
    f.close();
    if (err && errLen) snprintf(err, errLen, "sem memoria para o pacote");
    return false;
  }
  snprintf(h->filePath, sizeof h->filePath, "%s", path);
  h->core = pxCoreLoad(fsRead, &f, sz, err, errLen);
  f.close();
  if (!h->core) {
    free(h);
    return false;
  }
  pxHost = h;
  return true;
#else
  FILE *fp = path ? fopen(path, "rb") : nullptr;
  if (!fp) {
    if (err && errLen) snprintf(err, errLen, "arquivo nao encontrado");
    return false;
  }
  fseek(fp, 0, SEEK_END);
  long sz = ftell(fp);
  fseek(fp, 0, SEEK_SET);
  if (sz < 74 || sz > (long)PX_MAX_FILE) {
    fclose(fp);
    if (err && errLen) snprintf(err, errLen, "arquivo pxs fora do limite");
    return false;
  }
  uint8_t *buf = (uint8_t *)malloc((size_t)sz);
  if (!buf || fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
    free(buf);
    fclose(fp);
    if (err && errLen) snprintf(err, errLen, "falha ao ler arquivo");
    return false;
  }
  fclose(fp);
  bool ok = pxSceneLoadMem(buf, (size_t)sz, err, errLen);
  free(buf);
  return ok;
#endif
}

struct PxHudCtx {
  const UiState *s;
  char hhmm[8];
  char sub[28];
  int16_t tx, ty, subX, subY, degX;
  uint16_t fgTime;
  bool hasDeg;
};

static void drawPxHud(void *p) {
  const PxHudCtx &ctx = *(const PxHudCtx *)p;
  const uint16_t shadow = uiRgb(14, 24, 38);
  const uint16_t fgSub = uiRgb(224, 246, 255);
  const VecFont &vf = ctx.s->timeOk ? VF_OUTFIT : VF_OUTFIT_TXT;
  vecTextOver(vf, ctx.tx + 1, ctx.ty + 1, 38, ctx.hhmm, shadow);
  vecTextOver(vf, ctx.tx, ctx.ty + 2, 38, ctx.hhmm, shadow);
  vecTextOver(vf, ctx.tx, ctx.ty, 38, ctx.hhmm, ctx.fgTime);
  if (ctx.sub[0]) {
    text(ctx.subX + 1, ctx.subY + 1, 1, shadow, ctx.sub);
    text(ctx.subX, ctx.subY, 1, fgSub, ctx.sub);
    if (ctx.hasDeg) {
      degree(ctx.degX + 1, ctx.subY + 1, 1, shadow);
      degree(ctx.degX, ctx.subY, 1, fgSub);
    }
  }
}

void pxSceneRender(const UiState &s, bool full) {
  (void)full;
  if (!pxSceneLoaded()) return;
  PxCore *c = pxHost->core;

  // Selecao automatica de paleta: Dia (0), Noite (1), Chuva Dia (2) e Chuva Noite (3)
  bool isDay = (s.weatherOn && s.wx.ok) ? s.wx.day : (!s.timeOk || (s.now.tm_hour >= 6 && s.now.tm_hour < 18));
  bool night = (s.nightMode == 2) || (s.nightMode == 0 && !isDay);
  bool rainy = (c->flags & 0x10u) && s.weatherOn && s.wx.ok && (s.wx.code >= 51 || s.wx.rainIn > 0);
  uint8_t palIdx = rainy
                       ? ((night && c->palCount >= 4) ? 3 : (c->palCount >= 3 ? 2 : (night && c->palCount >= 2 ? 1 : 0)))
                       : ((c->palCount >= 2 && night) ? 1 : 0);
  pxCoreEvalPalette(c, palIdx, s.ms);

  // Configuracao opcional do HUD em header.flags (0 = padrao topo-esquerda branco)
  uint8_t hudMode = (uint8_t)(c->flags & 0x07u);
  int16_t hudY0 = 0, hudY1 = 0;
  PxHudCtx hud;
  hud.s = &s;
  hud.hasDeg = false;
  hud.fgTime = (c->flags & 0x08u) ? s.accent : 0xFFFF;
  hud.hhmm[0] = 0;
  hud.sub[0] = 0;

  if (hudMode < 5) {
    if (s.timeOk) snprintf(hud.hhmm, sizeof hud.hhmm, "%02d:%02d", displayHour(s), s.now.tm_min);
    else strcpy(hud.hhmm, "--:--");

    const VecFont &vf = s.timeOk ? VF_OUTFIT : VF_OUTFIT_TXT;
    int16_t tw = (int16_t)vecWidth(vf, hud.hhmm, 38);
    hud.ty = (hudMode == 3 || hudMode == 4) ? 174 : 10;
    hud.subY = (int16_t)(hud.ty + 42);
    hudY0 = (int16_t)(hud.ty - 2);
    hudY1 = (int16_t)(hud.ty + 56);

    if (hudMode == 1) hud.tx = (int16_t)(226 - tw);
    else if (hudMode == 2 || hudMode == 4) hud.tx = (int16_t)(120 - tw / 2);
    else hud.tx = 14;
    if (hud.tx < 4) hud.tx = 4;

    if (s.timeOk) {
      const char *wday = WD[s.now.tm_wday % 7];
      const char *mon = MO[s.now.tm_mon % 12];
      bool hasTemp = s.weatherOn && s.wx.ok;
      int tempI = hasTemp ? (int)lroundf(s.wx.t) : 0;
      if (uiLang == 1) {
        if (hasTemp) snprintf(hud.sub, sizeof hud.sub, "%s %s %02d  %d", wday, mon, s.now.tm_mday, tempI);
        else snprintf(hud.sub, sizeof hud.sub, "%s %s %02d", wday, mon, s.now.tm_mday);
      } else {
        if (hasTemp) snprintf(hud.sub, sizeof hud.sub, "%s %02d %s  %d", wday, s.now.tm_mday, mon, tempI);
        else snprintf(hud.sub, sizeof hud.sub, "%s %02d %s", wday, s.now.tm_mday, mon);
      }
      int16_t sw = (int16_t)textW(hud.sub, 1) + (hasTemp ? 6 : 0);
      if (hudMode == 1) hud.subX = (int16_t)(226 - sw);
      else if (hudMode == 2 || hudMode == 4) hud.subX = (int16_t)(120 - sw / 2);
      else hud.subX = 14;
      if (hud.subX < 4) hud.subX = 4;
      hud.hasDeg = hasTemp;
      hud.degX = (int16_t)(hud.subX + textW(hud.sub, 1) + 2);
    }
  }

  // Escolhe altura da faixa de composicao conforme a memoria livre (8, 4 ou 1 linha logica)
  uint16_t maxBandLog = PX_BAND_BYTES / c->w;
  uint16_t bandLog = maxBandLog < 8 ? maxBandLog : 8;
  uint16_t *strip = nullptr;
  while (bandLog >= 1) {
    strip = (uint16_t *)malloc((size_t)240 * bandLog * c->scale * 2);
    if (strip) break;
    bandLog /= 2;
  }
  bool ownStrip = strip != nullptr;
  if (!strip && c->scale == 1) {
    bandLog = 1;
    strip = uiRowBuf();
  }
  if (!strip) return;

  PxReadFn rfn = memRead;
  void *rctx = pxHost;
#ifdef ESP8266
  File f;
  if (!pxHost->memCopy) {
    f = LittleFS.open(pxHost->filePath, "r");
    if (!f) {
      if (ownStrip) free(strip);
      return;
    }
    f.setTimeout(0);
    rfn = fsRead;
    rctx = &f;
  }
#endif

  // Leitor sequencial mantido entre todas as faixas do quadro para reaproveitar o ioBuf de 512 B
  PxSeqReader rd{rfn, rctx, c->ioBuf, 0, 0, 0};

  const uint16_t physH = c->h * c->scale;
  const int16_t offY = physH < 240 ? (int16_t)((240 - physH) / 2) : 0;
  if (full && offY > 0) G->fillScreen(0);

  for (uint16_t y0 = 0; y0 < c->h; y0 += bandLog) {
    uint16_t bh = y0 + bandLog <= c->h ? bandLog : (c->h - y0);
    uint16_t bPhysH = bh * c->scale;
    int16_t physY = offY + (int16_t)(y0 * c->scale);
    bool bandHud = (hudY1 > hudY0) && (physY < hudY1) && (physY + (int16_t)bPhysH > hudY0);

    if (uiBlitBE && !bandHud) {
      pxCoreComposeBand(c, rd, y0, bh, s.ms, strip, 240, true);
      uiBlitBE(0, physY, strip, 240, bPhysH);
    } else {
      pxCoreComposeBand(c, rd, y0, bh, s.ms, strip, 240, false);
      if (bandHud) uiDrawOnBuf(strip, 0, physY, 240, bPhysH, drawPxHud, &hud);
      if (uiBlitBE) {
        size_t n = (size_t)240 * bPhysH;
        for (size_t i = 0; i < n; i++) {
          uint16_t v = strip[i];
          strip[i] = (uint16_t)((v << 8) | (v >> 8));
        }
        uiBlitBE(0, physY, strip, 240, bPhysH);
      } else if (uiBlit) {
        uiBlit(0, physY, strip, 240, bPhysH);
      } else {
        G->drawRGBBitmap(0, physY, strip, 240, bPhysH);
      }
    }
    if (uiFrameHook) uiFrameHook();
  }

#ifdef ESP8266
  if (f) f.close();
#endif
  if (ownStrip) free(strip);
}
