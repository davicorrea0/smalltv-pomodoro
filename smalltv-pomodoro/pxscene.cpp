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
  int16_t degX;
  bool hasDeg;
};

static void drawPxHud(void *p) {
  const PxHudCtx &ctx = *(const PxHudCtx *)p;
  const uint16_t shadow = uiRgb(14, 24, 38);
  const uint16_t fgTime = 0xFFFF;
  const uint16_t fgSub = uiRgb(224, 246, 255);
  const VecFont &vf = ctx.s->timeOk ? VF_OUTFIT : VF_OUTFIT_TXT;
  vecTextOver(vf, 15, 11, 38, ctx.hhmm, shadow);
  vecTextOver(vf, 14, 12, 38, ctx.hhmm, shadow);
  vecTextOver(vf, 14, 10, 38, ctx.hhmm, fgTime);
  if (ctx.sub[0]) {
    text(15, 53, 1, shadow, ctx.sub);
    text(14, 52, 1, fgSub, ctx.sub);
    if (ctx.hasDeg) {
      degree(ctx.degX + 1, 53, 1, shadow);
      degree(ctx.degX, 52, 1, fgSub);
    }
  }
}

void pxSceneRender(const UiState &s, bool full) {
  (void)full;
  if (!pxSceneLoaded()) return;
  PxCore *c = pxHost->core;

  // Selecao automatica de paleta Dia / Noite quando o .pxs tiver >= 2 paletas
  bool isDay = (s.weatherOn && s.wx.ok) ? s.wx.day : (!s.timeOk || (s.now.tm_hour >= 6 && s.now.tm_hour < 18));
  bool night = (s.nightMode == 2) || (s.nightMode == 0 && !isDay);
  uint8_t palIdx = (c->palCount >= 2 && night) ? 1 : 0;
  pxCoreEvalPalette(c, palIdx, s.ms);

  // Prepara texto do HUD uma vez por quadro
  PxHudCtx hud;
  hud.s = &s;
  hud.hasDeg = false;
  hud.degX = 0;
  if (s.timeOk) snprintf(hud.hhmm, sizeof hud.hhmm, "%02d:%02d", displayHour(s), s.now.tm_min);
  else strcpy(hud.hhmm, "--:--");

  if (s.timeOk) {
    if (s.weatherOn && s.wx.ok) {
      snprintf(hud.sub, sizeof hud.sub, "%s %02d %s  %d",
               WD[s.now.tm_wday % 7], s.now.tm_mday, MO[s.now.tm_mon % 12], (int)lroundf(s.wx.t));
      hud.hasDeg = true;
      hud.degX = (int16_t)(14 + textW(hud.sub, 1) + 2);
    } else {
      snprintf(hud.sub, sizeof hud.sub, "%s %02d %s",
               WD[s.now.tm_wday % 7], s.now.tm_mday, MO[s.now.tm_mon % 12]);
    }
  } else {
    hud.sub[0] = 0;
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

  const uint16_t physH = c->h * c->scale;
  const int16_t offY = physH < 240 ? (int16_t)((240 - physH) / 2) : 0;
  if (full && offY > 0) G->fillScreen(0);

  for (uint16_t y0 = 0; y0 < c->h; y0 += bandLog) {
    uint16_t bh = y0 + bandLog <= c->h ? bandLog : (c->h - y0);
    uint16_t bPhysH = bh * c->scale;
    int16_t physY = offY + (int16_t)(y0 * c->scale);

    pxCoreComposeBand(c, rfn, rctx, y0, bh, s.ms, strip, 240);

    // Sobrepoe o HUD apenas nas faixas que cruzam o canto superior (y = 8..64)
    if (physY < 66 && physY + (int16_t)bPhysH > 8) {
      uiDrawOnBuf(strip, 0, physY, 240, bPhysH, drawPxHud, &hud);
    }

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
    if (uiFrameHook) uiFrameHook();
  }

#ifdef ESP8266
  if (f) f.close();
#endif
  if (ownStrip) free(strip);
}
