// qoi565.h — decodificador QOI adaptado a RGB565 Big-Endian (nativo do ST7789).
// Suporta:
//   "Q565" estático (8 B): "Q565" + uint16_t w (LE, 1..240) + uint16_t h (LE, 1..240) + fluxo QOI-565.
//   "QA65" animado (10 B): "QA65" + uint16_t w + uint16_t h + uint16_t frames (1..600), seguido de
//     `frames` registros [uint16_t fx, uint16_t fy, uint16_t fw, uint16_t fh, uint16_t delayMs]
//     + fluxo QOI-565 do retângulo delta (omitido quando fw == 0 || fh == 0).
// Fluxo: 0 B de alocação dinâmica, pilha ~400 B (idx[64] + buffer de leitura 256 B).
// Opcodes:
//   0xFF          : pixel literal RGB565 Big-Endian (2 bytes seguintes)
//   00xxxxxx      : INDEX idx[tag & 63]
//   01xxxxxx      : DIFF dr, dg, db em [-2..+1] (mod 32/64/32)
//   10xxxxxx      : RUN repete pixel atual (tag & 63) + 1 vezes
//   11xxxxxx      : LUMA dg em [-32..+31], b2: (dr-dg)+8 (4b) | (db-dg)+8 (4b)
#pragma once
#include <stdint.h>
#include <stddef.h>

struct Qoi565Reader {
  int (*readFn)(void *ctx, uint8_t *buf, int n);
  void *ctx;
  uint8_t buf[256];
  int pos = 0, len = 0;
  int next() {
    if (pos >= len) {
      pos = 0;
      len = readFn(ctx, buf, (int)sizeof buf);
      if (len <= 0) return -1;
    }
    return buf[pos++];
  }
  bool readU16LE(uint16_t &v) {
    int lo = next(), hi = next();
    if (lo < 0 || hi < 0) return false;
    v = (uint16_t)lo | ((uint16_t)hi << 8);
    return true;
  }
};

static inline uint8_t qoi565Hash(uint16_t px) {
  unsigned r = px >> 11, g = (px >> 5) & 63u, b = px & 31u;
  return (uint8_t)((r * 3u + g * 5u + b * 7u) & 63u);
}

static inline bool qoi565ReadHeader(Qoi565Reader &rd, bool &isAnim, uint16_t &w, uint16_t &h, uint16_t &frames) {
  uint8_t hdr[4];
  for (int i = 0; i < 4; i++) {
    int c = rd.next();
    if (c < 0) return false;
    hdr[i] = (uint8_t)c;
  }
  if (hdr[0] != 'Q' || hdr[2] != '6' || hdr[3] != '5') return false;
  if (hdr[1] == '5') isAnim = false;
  else if (hdr[1] == 'A') isAnim = true;
  else return false;
  if (!rd.readU16LE(w) || !rd.readU16LE(h)) return false;
  if (w == 0 || h == 0 || w > 240 || h > 240) return false;
  if (isAnim) {
    if (!rd.readU16LE(frames) || frames == 0 || frames > 600) return false;
  } else {
    frames = 1;
  }
  return true;
}

template <typename DrawRow>
static bool qoi565DecodePixels(Qoi565Reader &rd, uint16_t w, uint16_t h,
                               uint16_t *rowBuf, DrawRow drawRow, bool hasDraw) {
  uint16_t idx[64] = {};
  uint16_t px = 0;
  uint16_t x = 0, y = 0;
  uint32_t left = (uint32_t)w * (uint32_t)h;
  while (left > 0) {
    int tag = rd.next();
    if (tag < 0) return false;
    uint32_t run = 1;
    if (tag == 0xFF) {
      int hi = rd.next(), lo = rd.next();
      if (hi < 0 || lo < 0) return false;
      px = ((uint16_t)hi << 8) | (uint16_t)lo;
      idx[qoi565Hash(px)] = px;
    } else {
      int op = tag & 0xC0;
      if (op == 0x00) {
        px = idx[tag & 63];
      } else if (op == 0x40) {
        unsigned r = ((px >> 11) + ((tag >> 4) & 3) - 2) & 31u;
        unsigned g = (((px >> 5) & 63u) + ((tag >> 2) & 3) - 2) & 63u;
        unsigned b = ((px & 31u) + (tag & 3) - 2) & 31u;
        px = (uint16_t)((r << 11) | (g << 5) | b);
        idx[qoi565Hash(px)] = px;
      } else if (op == 0x80) {
        run = (uint32_t)(tag & 63) + 1u;
        if (run > left) return false;
      } else {
        int b2 = rd.next();
        if (b2 < 0) return false;
        int dg = (tag & 63) - 32;
        int dr = dg + ((b2 >> 4) & 15) - 8;
        int db = dg + (b2 & 15) - 8;
        unsigned r = ((int)(px >> 11) + dr) & 31u;
        unsigned g = ((int)((px >> 5) & 63u) + dg) & 63u;
        unsigned b = ((int)(px & 31u) + db) & 31u;
        px = (uint16_t)((r << 11) | (g << 5) | b);
        idx[qoi565Hash(px)] = px;
      }
    }
    uint16_t be = (uint16_t)((px << 8) | (px >> 8));
    left -= run;
    if (!hasDraw) {
      x = (uint16_t)((x + run) % w);
      continue;
    }
    while (run--) {
      rowBuf[x++] = be;
      if (x == w) {
        drawRow(y, rowBuf, w);
        x = 0;
        y++;
      }
    }
  }
  return true;
}

// Decodifica um arquivo Q565 estático linha a linha.
template <typename DrawRow>
static bool qoi565Decode(int (*readFn)(void *ctx, uint8_t *buf, int n), void *ctx,
                         uint16_t *rowBuf, uint16_t &outW, uint16_t &outH, DrawRow drawRow,
                         bool hasDraw) {
  Qoi565Reader rd{readFn, ctx};
  bool isAnim = false;
  uint16_t frames = 0;
  if (!qoi565ReadHeader(rd, isAnim, outW, outH, frames) || isAnim) return false;
  return qoi565DecodePixels(rd, outW, outH, rowBuf, drawRow, hasDraw);
}

// Decodifica um quadro de animação QA65 a partir da posição atual do stream (sem buffer interno).
// Nota: usa um leitor não-bufferizado quando vários quadros seguem em sequência no mesmo arquivo,
// ou o caller posiciona/lê via Qoi565Reader persistente.
template <typename DrawRectRow>
static bool qoi565DecodeFrame(Qoi565Reader &rd, uint16_t canvasW, uint16_t canvasH,
                              uint16_t *rowBuf, DrawRectRow drawRectRow, uint16_t &outDelayMs,
                              bool hasDraw) {
  uint16_t fx, fy, fw, fh, delayMs;
  if (!rd.readU16LE(fx) || !rd.readU16LE(fy) || !rd.readU16LE(fw) || !rd.readU16LE(fh) ||
      !rd.readU16LE(delayMs))
    return false;
  outDelayMs = delayMs;
  if (fw == 0 || fh == 0) return fw == 0 && fh == 0;
  if ((uint32_t)fx + fw > canvasW || (uint32_t)fy + fh > canvasH) return false;
  return qoi565DecodePixels(
      rd, fw, fh, rowBuf,
      [&](uint16_t ry, uint16_t *r, uint16_t rw) { drawRectRow(fx, fy, fw, fh, ry, r, rw); },
      hasDraw);
}

// Valida um arquivo Q565 estático ou QA65 animado inteiro (dry-run, 0 B de heap).
static inline bool qoi565Validate(int (*readFn)(void *ctx, uint8_t *buf, int n), void *ctx) {
  Qoi565Reader rd{readFn, ctx};
  bool isAnim = false;
  uint16_t w = 0, h = 0, frames = 0;
  if (!qoi565ReadHeader(rd, isAnim, w, h, frames)) return false;
  if (!isAnim) {
    return qoi565DecodePixels(rd, w, h, nullptr, [](uint16_t, uint16_t *, uint16_t) {}, false);
  }
  for (uint16_t i = 0; i < frames; i++) {
    uint16_t d = 0;
    if (!qoi565DecodeFrame(rd, w, h, nullptr,
                           [](uint16_t, uint16_t, uint16_t, uint16_t, uint16_t, uint16_t *, uint16_t) {},
                           d, false))
      return false;
  }
  return true;
}
