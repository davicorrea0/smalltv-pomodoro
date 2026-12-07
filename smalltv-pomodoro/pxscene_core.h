// pxscene_core.h — nucleo portavel (sem dependencias de Arduino/GFX/FS) do motor PXS1 (.pxs).
// Decodifica cabecalho, paletas RGB565, animacoes de paleta (CYCLE/PULSE), streaming RLE por faixa,
// scroll/parallax continuo em ponto fixo e sprites RLE multi-quadro.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>

#ifndef PROGMEM
#define PROGMEM
#endif
#ifndef pgm_read_byte
#define pgm_read_byte(addr) (*(const uint8_t *)(addr))
#endif

static const uint32_t PX_MAX_FILE = 131072;   // 128 KB maximo por arquivo .pxs
static const uint16_t PX_MAX_W = 240;
static const uint16_t PX_MAX_H = 240;
static const uint8_t  PX_MAX_PALS = 4;
static const uint8_t  PX_MAX_OPS = 8;
static const uint8_t  PX_MAX_LAYERS = 12;
static const uint8_t  PX_MAX_SPR_FRAMES = 64;
static const uint16_t PX_CACHE_BUDGET = 8192; // cache de RAM para tiles de scroll e sprites pequenos
static const uint16_t PX_BAND_BYTES = 960;    // ate 8 linhas de 120 px ou 4 linhas de 240 px
static const uint16_t PX_IO_BUF = 512;

enum PxLayerType : uint8_t {
  PX_LAY_STATIC = 0,
  PX_LAY_SCROLL = 1,
  PX_LAY_SPRITE = 2
};

enum PxPalOpType : uint8_t {
  PX_OP_CYCLE = 1,
  PX_OP_PULSE = 2
};

typedef size_t (*PxReadFn)(void *ctx, uint32_t off, uint8_t *dst, size_t len);
typedef void (*PxYieldFn)(void *ctx);

struct PxPalOp {
  uint8_t op, start, count, param;
  uint16_t periodMs;
};

struct PxLayer {
  uint8_t type, fps;
  int16_t x, y, vx, vy;
  uint16_t w, h;
  uint32_t dataOff, dataLen;
  uint16_t *rowOffs;  // STATIC_STREAM (ou SCROLL sem cache): h offsets u16
  uint8_t *cache;     // SCROLL ou SPRITE inteiro em RAM quando cabe no orcamento
};

struct PxCore {
  uint16_t w, h, palColors, flags;
  uint8_t scale, fps, palCount, nPalOps, nLayers;
  char id[24];
  char name[32];
  uint16_t *palBase;
  uint16_t *palActive;
  uint16_t *palActiveBE;
  PxPalOp ops[PX_MAX_OPS];
  PxLayer *layers;
  uint32_t fileSize;
  uint16_t cacheUsed;
  uint16_t heapBytes;
  // Buffers de trabalho no heap (mantem a pilha do ESP8266 leve)
  uint8_t bandIdx[PX_BAND_BYTES];
  uint8_t ioBuf[PX_IO_BUF];
  uint8_t tmpRow[PX_MAX_W];
};

// Tabela (0.5 - 0.5*cos(2*pi*i/64)) * 255 em Flash PROGMEM
static const uint8_t PX_COS_Q8[64] PROGMEM = {
  0,   1,   2,   5,   9,  15,  21,  29,  37,  47,  57,  68,  79,  91, 103, 115,
  128, 140, 152, 164, 176, 187, 198, 208, 218, 226, 234, 240, 246, 250, 253, 254,
  255, 254, 253, 250, 246, 240, 234, 226, 218, 208, 198, 187, 176, 164, 152, 140,
  128, 115, 103,  91,  79,  68,  57,  47,  37,  29,  21,  15,   9,   5,   2,   1
};

static inline uint16_t pxRd16(const uint8_t *p) {
  return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static inline int16_t pxRdI16(const uint8_t *p) {
  return (int16_t)pxRd16(p);
}

static inline uint32_t pxRd32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

struct PxSeqReader {
  PxReadFn fn;
  void *ctx;
  uint8_t *buf;
  uint32_t baseOff;
  uint16_t pos, avail;

  void seek(uint32_t off) {
    baseOff = off;
    pos = avail = 0;
  }

  void seekSmart(uint32_t off) {
    if (off >= baseOff && off < baseOff + avail) {
      pos = (uint16_t)(off - baseOff);
    } else {
      seek(off);
    }
  }

  uint32_t tell() const { return baseOff + pos; }

  bool next(uint8_t &out) {
    if (pos >= avail) {
      baseOff += avail;
      pos = 0;
      size_t got = fn(ctx, baseOff, buf, PX_IO_BUF);
      avail = (uint16_t)got;
      if (!avail) return false;
    }
    out = buf[pos++];
    return true;
  }
};

static inline void pxCoreFree(PxCore *c) {
  if (!c) return;
  if (c->layers) {
    for (uint8_t i = 0; i < c->nLayers; i++) {
      free(c->layers[i].rowOffs);
      free(c->layers[i].cache);
    }
    free(c->layers);
  }
  free(c->palBase);
  free(c->palActive);
  free(c->palActiveBE);
  free(c);
}

static inline bool pxDecodeRleMem(const uint8_t *src, size_t len, size_t &off, uint8_t *dst, uint16_t width) {
  uint16_t x = 0;
  while (x < width) {
    if (off >= len) return false;
    uint8_t ctrl = src[off++];
    if (ctrl < 128) {
      uint16_t cnt = (uint16_t)ctrl + 1;
      if (off + cnt > len) return false;
      for (uint16_t k = 0; k < cnt && x < width; k++) dst[x++] = src[off++];
    } else {
      if (off >= len) return false;
      uint16_t cnt = (uint16_t)(ctrl - 128) + 2;
      uint8_t val = src[off++];
      for (uint16_t k = 0; k < cnt && x < width; k++) dst[x++] = val;
    }
  }
  return true;
}

static inline bool pxDecodeRleSeq(PxSeqReader &rd, uint8_t *dst, uint16_t width) {
  uint16_t x = 0;
  while (x < width) {
    uint8_t ctrl = 0;
    if (!rd.next(ctrl)) return false;
    if (ctrl < 128) {
      uint16_t cnt = (uint16_t)ctrl + 1;
      for (uint16_t k = 0; k < cnt; k++) {
        uint8_t v = 0;
        if (!rd.next(v)) return false;
        if (x < width) dst[x++] = v;
      }
    } else {
      uint16_t cnt = (uint16_t)(ctrl - 128) + 2;
      uint8_t val = 0;
      if (!rd.next(val)) return false;
      for (uint16_t k = 0; k < cnt && x < width; k++) dst[x++] = val;
    }
  }
  return true;
}

static inline void pxCopySafeId(const uint8_t *src, size_t maxSrc, char *out, size_t maxOut) {
  size_t o = 0;
  for (size_t i = 0; i < maxSrc && src[i] && o + 1 < maxOut; i++) {
    char c = (char)src[i];
    if (c >= 'A' && c <= 'Z') c += 32;
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_') out[o++] = c;
    else if (c == ' ' && o && out[o - 1] != '-') out[o++] = '-';
  }
  out[o] = 0;
  if (!out[0] && maxOut >= 6) strcpy(out, "cena");
}

static inline void pxCopySafeStr(const uint8_t *src, size_t maxSrc, char *out, size_t maxOut) {
  size_t o = 0;
  for (size_t i = 0; i < maxSrc && src[i] && o + 1 < maxOut; i++) {
    char c = (char)src[i];
    out[o++] = (c == '\n' || c == '\r') ? ' ' : c;
  }
  out[o] = 0;
}

static inline bool pxFail(PxCore *c, char *err, size_t errLen, const char *msg) {
  pxCoreFree(c);
  if (err && errLen) {
    strncpy(err, msg, errLen - 1);
    err[errLen - 1] = 0;
  }
  return false;
}

static inline PxCore *pxCoreLoad(PxReadFn readFn, void *readCtx, size_t fileSize, char *err, size_t errLen) {
  if (fileSize < 74 || fileSize > PX_MAX_FILE) {
    pxFail(nullptr, err, errLen, "arquivo pxs fora do limite");
    return nullptr;
  }
  uint8_t hdr[74];
  if (readFn(readCtx, 0, hdr, 74) != 74) {
    pxFail(nullptr, err, errLen, "falha ao ler cabecalho pxs");
    return nullptr;
  }
  if (memcmp(hdr, "PXS1", 4) != 0 || pxRd16(hdr + 4) != 1) {
    pxFail(nullptr, err, errLen, "formato pxs invalido");
    return nullptr;
  }
  uint16_t w = pxRd16(hdr + 8), h = pxRd16(hdr + 10);
  uint16_t flags = pxRd16(hdr + 6);
  uint8_t scale = hdr[12], fps = hdr[13], palCount = hdr[14];
  uint16_t palColors = hdr[15] ? hdr[15] : 256;
  uint8_t nPalOps = hdr[16], nLayers = hdr[17];

  if (!w || !h || scale < 1 || scale > 3 || (uint32_t)w * scale > PX_MAX_W || (uint32_t)h * scale > PX_MAX_H ||
      fps < 1 || fps > 20 || palCount < 1 || palCount > PX_MAX_PALS ||
      nPalOps > PX_MAX_OPS || nLayers < 1 || nLayers > PX_MAX_LAYERS) {
    pxFail(nullptr, err, errLen, "dimensoes ou limites pxs invalidos");
    return nullptr;
  }

  size_t palBytes = (size_t)palCount * palColors * 2;
  size_t opsBytes = (size_t)nPalOps * 6;
  size_t layBytes = (size_t)nLayers * 22;
  size_t dataStart = 74 + palBytes + opsBytes + layBytes;
  if (dataStart > fileSize) {
    pxFail(nullptr, err, errLen, "arquivo pxs truncado");
    return nullptr;
  }

  PxCore *c = (PxCore *)calloc(1, sizeof(PxCore));
  if (!c) {
    pxFail(nullptr, err, errLen, "sem memoria para o pacote");
    return nullptr;
  }
  c->w = w;
  c->h = h;
  c->flags = flags;
  c->scale = scale;
  c->fps = fps;
  c->palCount = palCount;
  c->palColors = palColors;
  c->nPalOps = nPalOps;
  c->nLayers = nLayers;
  c->fileSize = (uint32_t)fileSize;
  c->heapBytes = sizeof(PxCore);
  pxCopySafeId(hdr + 18, 24, c->id, sizeof c->id);
  pxCopySafeStr(hdr + 42, 32, c->name, sizeof c->name);
  if (!c->name[0]) strcpy(c->name, c->id);

  c->palBase = (uint16_t *)malloc(palBytes);
  c->palActive = (uint16_t *)malloc((size_t)palColors * 2);
  c->palActiveBE = (uint16_t *)malloc((size_t)palColors * 2);
  c->layers = (PxLayer *)calloc(nLayers, sizeof(PxLayer));
  if (!c->palBase || !c->palActive || !c->palActiveBE || !c->layers) {
    pxFail(c, err, errLen, "sem memoria para o pacote");
    return nullptr;
  }
  c->heapBytes += (uint16_t)(palBytes + (size_t)palColors * 4 + nLayers * sizeof(PxLayer));

  uint32_t pos = 74;
  // Paletas (RGB565 little-endian no arquivo)
  for (uint32_t i = 0; i < (uint32_t)palCount * palColors; i++) {
    uint8_t b[2];
    if (readFn(readCtx, pos, b, 2) != 2) {
      pxFail(c, err, errLen, "falha ao ler paleta pxs");
      return nullptr;
    }
    c->palBase[i] = pxRd16(b);
    pos += 2;
  }

  // Canais de animacao de paleta
  for (uint8_t i = 0; i < nPalOps; i++) {
    uint8_t b[6];
    if (readFn(readCtx, pos, b, 6) != 6) {
      pxFail(c, err, errLen, "falha ao ler operacoes de paleta");
      return nullptr;
    }
    PxPalOp &op = c->ops[i];
    op.op = b[0];
    op.start = b[1];
    op.count = b[2];
    op.periodMs = pxRd16(b + 3);
    op.param = b[5];
    if ((op.op != PX_OP_CYCLE && op.op != PX_OP_PULSE) || !op.count ||
        (uint16_t)op.start + op.count > palColors || op.periodMs < 50) {
      pxFail(c, err, errLen, "operacao de paleta invalida");
      return nullptr;
    }
    pos += 6;
  }

  // Descritores das camadas
  for (uint8_t i = 0; i < nLayers; i++) {
    uint8_t b[22];
    if (readFn(readCtx, pos, b, 22) != 22) {
      pxFail(c, err, errLen, "falha ao ler camadas pxs");
      return nullptr;
    }
    PxLayer &L = c->layers[i];
    L.type = b[0];
    L.x = pxRdI16(b + 1);
    L.y = pxRdI16(b + 3);
    L.w = pxRd16(b + 5);
    L.h = pxRd16(b + 7);
    L.vx = pxRdI16(b + 9);
    L.vy = pxRdI16(b + 11);
    L.fps = b[13];
    L.dataOff = pxRd32(b + 14);
    L.dataLen = pxRd32(b + 18);
    pos += 22;

    if (L.type > PX_LAY_SPRITE || !L.w || !L.h || L.w > PX_MAX_W || L.h > PX_MAX_H ||
        abs(L.x) > 480 || abs(L.y) > 480 ||
        L.dataOff < dataStart || L.dataOff > c->fileSize || L.dataLen > c->fileSize - L.dataOff) {
      pxFail(c, err, errLen, "camada pxs fora do limite");
      return nullptr;
    }

    if (L.type == PX_LAY_STATIC || L.type == PX_LAY_SCROLL) {
      size_t tabBytes = (size_t)L.h * 2;
      if (L.dataLen < tabBytes) {
        pxFail(c, err, errLen, "tabela de linhas pxs truncada");
        return nullptr;
      }
      if (L.type == PX_LAY_SCROLL && c->cacheUsed + L.dataLen <= PX_CACHE_BUDGET) {
        L.cache = (uint8_t *)malloc(L.dataLen);
        if (L.cache && readFn(readCtx, L.dataOff, L.cache, L.dataLen) == L.dataLen) {
          c->cacheUsed += (uint16_t)L.dataLen;
          c->heapBytes += (uint16_t)L.dataLen;
          for (uint16_t r = 0; r < L.h; r++) {
            uint16_t ro = pxRd16(L.cache + r * 2);
            if ((size_t)tabBytes + ro >= L.dataLen) {
              pxFail(c, err, errLen, "offset de linha pxs invalido");
              return nullptr;
            }
          }
          continue;
        }
        free(L.cache);
        L.cache = nullptr;
      }
      L.rowOffs = (uint16_t *)malloc(tabBytes);
      if (!L.rowOffs) {
        pxFail(c, err, errLen, "sem memoria para o pacote");
        return nullptr;
      }
      c->heapBytes += (uint16_t)tabBytes;
      for (uint16_t r = 0; r < L.h; r++) {
        uint8_t rb[2];
        if (readFn(readCtx, L.dataOff + (uint32_t)r * 2, rb, 2) != 2) {
          pxFail(c, err, errLen, "falha ao ler offsets de linha");
          return nullptr;
        }
        L.rowOffs[r] = pxRd16(rb);
        if ((size_t)tabBytes + L.rowOffs[r] >= L.dataLen) {
          pxFail(c, err, errLen, "offset de linha pxs invalido");
          return nullptr;
        }
      }
    } else {  // PX_LAY_SPRITE
      uint8_t shdr[3];
      if (L.dataLen < 3 || readFn(readCtx, L.dataOff, shdr, 3) != 3) {
        pxFail(c, err, errLen, "sprite pxs truncado");
        return nullptr;
      }
      uint8_t sw = shdr[0], sh = shdr[1], nf = shdr[2];
      if (!sw || !sh || !nf || nf > PX_MAX_SPR_FRAMES || sw > PX_MAX_W || sh > PX_MAX_H ||
          L.dataLen < (uint32_t)(3 + nf * 2)) {
        pxFail(c, err, errLen, "sprite pxs invalido");
        return nullptr;
      }
      if (c->cacheUsed + L.dataLen <= PX_CACHE_BUDGET) {
        L.cache = (uint8_t *)malloc(L.dataLen);
        if (L.cache && readFn(readCtx, L.dataOff, L.cache, L.dataLen) == L.dataLen) {
          c->cacheUsed += (uint16_t)L.dataLen;
          c->heapBytes += (uint16_t)L.dataLen;
          for (uint8_t f = 0; f < nf; f++) {
            uint16_t fo = pxRd16(L.cache + 3 + f * 2);
            if ((uint32_t)fo + 4 > L.dataLen) {
              pxFail(c, err, errLen, "quadro de sprite pxs fora do limite");
              return nullptr;
            }
            const uint8_t *fb = L.cache + fo;
            if ((uint16_t)fb[0] + fb[2] > sw || (uint16_t)fb[1] + fb[3] > sh) {
              pxFail(c, err, errLen, "recorte de sprite pxs invalido");
              return nullptr;
            }
          }
          continue;
        }
        free(L.cache);
        L.cache = nullptr;
      }
      for (uint8_t f = 0; f < nf; f++) {
        uint8_t fb[2], fh[4];
        if (readFn(readCtx, L.dataOff + 3 + f * 2, fb, 2) != 2) {
          pxFail(c, err, errLen, "sprite pxs truncado");
          return nullptr;
        }
        uint16_t fo = pxRd16(fb);
        if ((uint32_t)fo + 4 > L.dataLen || readFn(readCtx, L.dataOff + fo, fh, 4) != 4 ||
            (uint16_t)fh[0] + fh[2] > sw || (uint16_t)fh[1] + fh[3] > sh) {
          pxFail(c, err, errLen, "quadro de sprite pxs invalido");
          return nullptr;
        }
      }
    }
  }
  return c;
}

static inline void pxCoreEvalPalette(PxCore *c, uint8_t palIdx, uint32_t ms) {
  if (palIdx >= c->palCount) palIdx = 0;
  const uint16_t *base = c->palBase + (size_t)palIdx * c->palColors;
  memcpy(c->palActive, base, (size_t)c->palColors * 2);

  for (uint8_t oi = 0; oi < c->nPalOps; oi++) {
    const PxPalOp &op = c->ops[oi];
    if (op.op == PX_OP_CYCLE) {
      uint32_t t = ms % op.periodMs;
      uint32_t sh = (t * op.count / op.periodMs) % op.count;
      for (uint8_t i = 0; i < op.count; i++) {
        uint8_t src = (uint8_t)((i + op.count - sh) % op.count);
        c->palActive[op.start + i] = base[op.start + src];
      }
    } else if (op.op == PX_OP_PULSE) {
      uint32_t t = ms % op.periodMs;
      uint32_t ph = (t * 64u) / op.periodMs;
      uint16_t wave = pgm_read_byte(&PX_COS_Q8[ph & 63]);
      uint16_t gain = op.param == 2 ? 218 : 184;
      uint16_t k = (uint16_t)((wave * gain) >> 8);
      for (uint8_t i = 0; i < op.count; i++) {
        uint16_t c0 = base[op.start + i];
        uint16_t c1 = base[op.start + (i + 1 < op.count ? i + 1 : i)];
        uint16_t r0 = (c0 >> 11) & 31, g0 = (c0 >> 5) & 63, b0 = c0 & 31;
        uint16_t r1 = (c1 >> 11) & 31, g1 = (c1 >> 5) & 63, b1 = c1 & 31;
        uint16_t rr = (uint16_t)((r0 * (256 - k) + r1 * k + 128) >> 8);
        uint16_t gg = (uint16_t)((g0 * (256 - k) + g1 * k + 128) >> 8);
        uint16_t bb = (uint16_t)((b0 * (256 - k) + b1 * k + 128) >> 8);
        c->palActive[op.start + i] = (uint16_t)((rr << 11) | (gg << 5) | bb);
      }
    }
  }
  if (c->palActiveBE) {
    for (uint16_t i = 0; i < c->palColors; i++) {
      uint16_t v = c->palActive[i];
      c->palActiveBE[i] = (uint16_t)((v << 8) | (v >> 8));
    }
  }
}

static inline int16_t pxScrollPos(int16_t v_q8, uint16_t dim, uint32_t ms) {
  if (!v_q8 || !dim) return 0;
  int32_t d = (int32_t)dim;
  int32_t vp = v_q8;
  int32_t v_int = vp / 256;
  int32_t v_frac = vp - v_int * 256;
  uint32_t sec = ms / 1000u, rem = ms % 1000u;
  int32_t sec_d = (int32_t)(sec % (uint32_t)d);
  int32_t sec_256 = (int32_t)(sec % (uint32_t)(d * 256));
  int32_t px_whole = (sec_d * v_int) % d;
  int32_t q8_frac = (sec_256 * v_frac) % (d * 256) + (int32_t)((int32_t)rem * vp) / 1000;
  int32_t px_frac = q8_frac >= 0 ? (q8_frac + 128) / 256 : -((-q8_frac + 128) / 256);
  int32_t m = (px_whole + px_frac) % d;
  if (m < 0) m += d;
  return (int16_t)m;
}

static inline uint8_t pxSprFrameIdx(uint8_t nf, uint8_t fps, uint32_t ms) {
  if (nf <= 1 || !fps) return 0;
  uint32_t sec = ms / 1000u, rem = ms % 1000u;
  return (uint8_t)(((sec % nf) * (fps % nf) + (rem * fps) / 1000u) % nf);
}

// Compoe uma faixa logica [y0, y0 + bh) reutilizando `rd` entre faixas para leitura sequencial
// e expande em `strip565` (largura `physW` <= 240, RGB565 LE ou BE quando `outBE=true`).
static inline void pxCoreComposeBand(PxCore *c, PxSeqReader &rd,
                                     uint16_t y0, uint16_t bh, uint32_t ms,
                                     uint16_t *strip565, uint16_t physW, bool outBE = false) {
  const uint16_t w = c->w;
  if (!bh || (uint32_t)bh * w > PX_BAND_BYTES) return;
  memset(c->bandIdx, 1, (size_t)bh * w);

  for (uint8_t li = 0; li < c->nLayers; li++) {
    const PxLayer &L = c->layers[li];
    if (L.type == PX_LAY_STATIC) {
      int32_t r0 = (int32_t)y0 > L.y ? (int32_t)y0 - L.y : 0;
      int32_t r1 = (int32_t)(y0 + bh) < (int32_t)L.y + L.h ? (int32_t)(y0 + bh) - L.y : L.h;
      if (r0 >= r1) continue;
      uint32_t rowBase = L.dataOff + (uint32_t)L.h * 2;
      rd.seekSmart(rowBase + L.rowOffs[r0]);
      for (int32_t r = r0; r < r1; r++) {
        uint32_t want = rowBase + L.rowOffs[r];
        if (rd.tell() != want) rd.seekSmart(want);
        if (!pxDecodeRleSeq(rd, c->tmpRow, L.w)) break;
        uint8_t *dst = c->bandIdx + ((uint16_t)(L.y + r) - y0) * w;
        if (li == 0 && L.x == 0 && L.w == w) {
          memcpy(dst, c->tmpRow, w);
        } else {
          for (uint16_t x = 0; x < L.w; x++) {
            uint8_t v = c->tmpRow[x];
            int16_t dx = L.x + (int16_t)x;
            if (v && dx >= 0 && dx < (int16_t)w) dst[dx] = v;
          }
        }
      }
    } else if (L.type == PX_LAY_SCROLL) {
      int32_t r0 = (int32_t)y0 > L.y ? (int32_t)y0 - L.y : 0;
      int32_t r1 = (int32_t)(y0 + bh) < (int32_t)L.y + L.h ? (int32_t)(y0 + bh) - L.y : L.h;
      if (r0 >= r1) continue;
      int16_t ox = pxScrollPos(L.vx, L.w, ms);
      int16_t oy = pxScrollPos(L.vy, L.h, ms);
      uint32_t tabBytes = (uint32_t)L.h * 2;
      for (int32_t r = r0; r < r1; r++) {
        int32_t ty = (r - oy) % (int32_t)L.h;
        if (ty < 0) ty += L.h;
        bool ok = false;
        if (L.cache) {
          size_t ro = tabBytes + pxRd16(L.cache + ty * 2);
          ok = pxDecodeRleMem(L.cache, L.dataLen, ro, c->tmpRow, L.w);
        } else {
          rd.seekSmart(L.dataOff + tabBytes + L.rowOffs[ty]);
          ok = pxDecodeRleSeq(rd, c->tmpRow, L.w);
        }
        if (!ok) continue;
        uint8_t *dst = c->bandIdx + ((uint16_t)(L.y + r) - y0) * w;
        for (uint16_t x = 0; x < w; x++) {
          int32_t tx = ((int32_t)x - ox) % (int32_t)L.w;
          if (tx < 0) tx += L.w;
          uint8_t v = c->tmpRow[tx];
          if (v) dst[x] = v;
        }
      }
    } else {  // PX_LAY_SPRITE
      uint8_t nf = 0, x0 = 0, y0s = 0, cw = 0, ch = 0;
      uint16_t fo = 0;
      if (L.cache) {
        nf = L.cache[2];
        uint8_t fi = pxSprFrameIdx(nf, L.fps, ms);
        fo = pxRd16(L.cache + 3 + fi * 2);
        x0 = L.cache[fo]; y0s = L.cache[fo + 1]; cw = L.cache[fo + 2]; ch = L.cache[fo + 3];
      } else {
        uint8_t hdr3[3], fb[2], fh[4];
        if (rd.fn(rd.ctx, L.dataOff, hdr3, 3) != 3) continue;
        nf = hdr3[2];
        uint8_t fi = pxSprFrameIdx(nf, L.fps, ms);
        if (rd.fn(rd.ctx, L.dataOff + 3 + fi * 2, fb, 2) != 2) continue;
        fo = pxRd16(fb);
        if (rd.fn(rd.ctx, L.dataOff + fo, fh, 4) != 4) continue;
        x0 = fh[0]; y0s = fh[1]; cw = fh[2]; ch = fh[3];
      }
      if (!cw || !ch) continue;
      int32_t sy0 = L.y + (int32_t)y0s;
      int32_t sy1 = sy0 + ch;
      if (sy1 <= (int32_t)y0 || sy0 >= (int32_t)(y0 + bh)) continue;

      size_t moff = (size_t)fo + 4;
      if (!L.cache) rd.seekSmart(L.dataOff + (uint32_t)fo + 4);
      for (uint8_t r = 0; r < ch; r++) {
        bool ok = L.cache ? pxDecodeRleMem(L.cache, L.dataLen, moff, c->tmpRow, cw)
                          : pxDecodeRleSeq(rd, c->tmpRow, cw);
        if (!ok) break;
        int32_t gy = sy0 + r;
        if (gy < (int32_t)y0 || gy >= (int32_t)(y0 + bh)) continue;
        uint8_t *dst = c->bandIdx + ((uint16_t)gy - y0) * w;
        int16_t sx0 = L.x + (int16_t)x0;
        for (uint8_t x = 0; x < cw; x++) {
          uint8_t v = c->tmpRow[x];
          int16_t dx = sx0 + (int16_t)x;
          if (v && dx >= 0 && dx < (int16_t)w) dst[dx] = v;
        }
      }
    }
  }

  // Expande bandIdx para strip565 na escala inteira usando palActive (LE) ou palActiveBE (BE SPI)
  const uint16_t *pal = (outBE && c->palActiveBE) ? c->palActiveBE : c->palActive;
  const uint8_t sc = c->scale;
  const uint16_t offX = physW > w * sc ? (physW - w * sc) / 2 : 0;
  const uint16_t rowStride = physW;
  for (uint16_t ly = 0; ly < bh; ly++) {
    const uint8_t *src = c->bandIdx + ly * w;
    uint16_t *row0 = strip565 + (size_t)ly * sc * rowStride;
    if (offX) memset(row0, 0, rowStride * 2);
    if (sc == 1) {
      for (uint16_t x = 0; x < w; x++) {
        uint8_t idx = src[x];
        row0[offX + x] = idx < c->palColors ? pal[idx] : 0;
      }
    } else if (sc == 2) {
      uint16_t *d = row0 + offX;
      for (uint16_t x = 0; x < w; x++) {
        uint8_t idx = src[x];
        uint16_t col = idx < c->palColors ? pal[idx] : 0;
        d[0] = col;
        d[1] = col;
        d += 2;
      }
    } else {
      uint16_t *d = row0 + offX;
      for (uint16_t x = 0; x < w; x++) {
        uint8_t idx = src[x];
        uint16_t col = idx < c->palColors ? pal[idx] : 0;
        for (uint8_t k = 0; k < sc; k++) *d++ = col;
      }
    }
    for (uint8_t sy = 1; sy < sc; sy++) {
      memcpy(row0 + (size_t)sy * rowStride, row0, rowStride * 2);
    }
  }
}

static inline void pxCoreComposeBand(PxCore *c, PxReadFn readFn, void *readCtx,
                                     uint16_t y0, uint16_t bh, uint32_t ms,
                                     uint16_t *strip565, uint16_t physW) {
  PxSeqReader rd{readFn, readCtx, c->ioBuf, 0, 0, 0};
  pxCoreComposeBand(c, rd, y0, bh, ms, strip565, physW, false);
}
