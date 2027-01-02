// Fotos JPEG, GIFs animados, álbum, pacotes de mostradores e rotação entre mostradores.
#include "../app.h"
#include "../src/JPEGDEC/JPEGDEC.h"
#include "../src/AnimatedGIF/AnimatedGIF.h"
#include "../gifcheck.h"
#include "../qoi565.h"
#include "../album_clock_overlay.h"
#include "../album_gif_renderer.h"
#include "../album_shuffle.h"
#include "../rodizio.h"

// ---------- álbum: fotos (JPG) e GIFs no LittleFS; rodízio de mostradores ----------
// Lista "t:1,p:bento,..." (embutido pelo número, pacote pelo id) em /rotation.txt; a cada cfg.rotMin
// minutos, com o relógio parado (sem Pomodoro nem prévia), passa para o próximo. A troca não grava na
// EEPROM (seria uma gravação a cada troca): vale o que estiver salvo ao reiniciar.
String rotList;
String rotTimes;

// Troca do rodízio: a espera é o tempo DECORRIDO desde a última troca (não um prazo em millis(), que parece "no futuro"
// depois de 24,8 dias sem trocar, por exemplo se o rodízio for ligado só depois disso). Sem troca ainda, a primeira vale já.
static uint32_t rotAt = 0;
static bool rotArmed = false;

AlbumList album;

// 100 limita novos envios antes de pressionar o heap; 128 protege o rebuild se a flash já tiver mais arquivos.
// Cada item foi estimado em ~50 B de heap (String + bloco), mas essa estimativa não foi medida.
static constexpr size_t ALBUM_MAX_UPLOAD = 100;
static constexpr size_t ALBUM_MAX_LISTA = 128;
static bool albumListComplete = true;

static size_t albumIdx = 0;

bool inAlbum = false;

uint32_t viewUntil = 0;

String curFile;

static uint32_t liveImageVer = 0;

uint32_t liveImageVersion() { return liveImageVer; }

void liveImageSet() {
  if (++liveImageVer == 0) liveImageVer = 1;
}

void liveImageClear() {
  liveImageVer = 0;
  if (fsOk) {
    LittleFS.remove(F("/live.jpg"));
    LittleFS.remove(F("/live.tmp"));
  }
}

AnimatedGIF *gif = nullptr;

static File mediaFile;

static int gifOffX = 0, gifOffY = 0, gifScale = 1;

static uint32_t nextFrameAt = 0;
static uint8_t gifNoMemTries = 0;
static AlbumGifRenderState gifRender;
// Alocado no heap apenas durante o álbum (economiza 316 B de .data permanente).
static AlbumClockOverlay *albumClkPtr = nullptr;

static AlbumClockOverlay *albumClkEnsure() {
  if (!albumClkPtr) albumClkPtr = new (std::nothrow) AlbumClockOverlay();
  return albumClkPtr;
}

static void albumClkFree() {
  delete albumClkPtr;
  albumClkPtr = nullptr;
}
static bool jpgClockOnly = false;
static int16_t jpgImgX0 = 0, jpgImgY0 = 0, jpgImgX1 = 0, jpgImgY1 = 0;
static int16_t jpgShiftY = 0, jpgClipY0 = 0, jpgClipY1 = 240;
static uint8_t gifClkMode = 0;  // 0=sincronizado, 1=1o quadro, 2=minuto/slot mudou
static uint32_t gifClkAt = 0;
static uint8_t albumStyleSeq = 255;  // no 1o item vira 0 (barra embaixo no modo 7)
static bool albumKeepStyleSeq = false;
static uint8_t albumPillSlot = 0;
static uint32_t albumPillAt = 0;

static bool albumClockSync() {
  if (cfg.albumClock < 1 || cfg.albumClock > ALBUM_ACLK_MAX) {
    bool had = albumClkPtr && albumClkPtr->kind != ALBUM_OV_NONE;
    albumClkFree();
    return had;
  }
  AlbumClockOverlay *c = albumClkEnsure();
  if (!c) return false;
  struct tm t;
  bool timeOk = localNow(t);
  AlbumOverlayData d;
  d.mode = albumOverlayResolveMode(cfg.albumClock, albumStyleSeq);
  d.infoMode = cfg.albumInfo;
  d.slot = albumPillSlot;
  d.lang = cfg.lang == LANG_PACK ? 1 : cfg.lang;  // pacote de idioma: o relógio sobre as fotos fica em inglês
  d.timeOk = timeOk;
  d.hour12 = cfg.hour12;
  d.hour = timeOk ? (int8_t)t.tm_hour : 0;
  d.min = timeOk ? (int8_t)t.tm_min : 0;
  d.wday = timeOk ? (int8_t)t.tm_wday : 0;
  d.mday = timeOk ? (int8_t)t.tm_mday : 1;
  d.mon = timeOk ? (int8_t)(t.tm_mon + 1) : 1;
  d.wxOk = wx.ok && cfg.weatherOn && cfg.city[0];
  int32_t tp = lroundf(cfg.fahr ? (wx.t * 9.0f / 5.0f + 32.0f) : wx.t);
  if (tp < -99) tp = -99;
  if (tp > 199) tp = 199;
  d.temp = (int16_t)tp;
  d.wxCode = (uint8_t)wx.code;
  d.wxDay = wx.day;
  return albumOverlayPrepare(*c, d);
}

static bool endsWithIgnoreCase(const String &s, const char *suffix) {
  size_t n = s.length(), m = strlen(suffix);
  if (m > n) return false;
  for (size_t i = 0; i < m; i++) {
    char a = s[n - m + i];
    if (a >= 'A' && a <= 'Z') a += 'a' - 'A';
    if (a != suffix[i]) return false;
  }
  return true;
}

bool isGif(const String &n) { return endsWithIgnoreCase(n, ".gif"); }

bool isJpg(const String &n) { return endsWithIgnoreCase(n, ".jpg") || endsWithIgnoreCase(n, ".jpeg"); }

bool isQoi565(const String &n) { return endsWithIgnoreCase(n, ".q565"); }

// Pastas usadas pelo firmware original: /image (fotos e GIFs) e /gif.
static const char *MEDIA_DIRS[] = {"/image", "/gif"};

// GIFs do álbum que já passaram pelo validGif desde que ligou (1 bit por posição da lista). A conferência lê o arquivo
// inteiro; repeti-la a cada exibição parava o relógio a cada troca. Quem não está na lista é conferido sempre.
static uint32_t gifOkBits[(ALBUM_MAX_LISTA + 31) / 32];

void gifOkForget() { memset(gifOkBits, 0, sizeof gifOkBits); }

static bool gifOkOnce(const String &f) {
  size_t i = 0;
  while (i < album.size() && f != album[i]) i++;
  bool listed = i < album.size() && i < ALBUM_MAX_LISTA;
  if (listed && (gifOkBits[i / 32] >> (i % 32) & 1)) return true;
  if (!validGif(f)) return false;
  if (listed) gifOkBits[i / 32] |= 1UL << (i % 32);
  return true;
}

void rebuildAlbum() {
  gifOkForget();  // antes de qualquer saída: arquivo enviado, trocado ou apagado, ou posições novas na lista
  fsInfoAt = 0;  // fotos enviadas, apagadas ou formatação: o espaço livre mudou
  if (!fsOk) {
    albumListComplete = false;
    return;
  }
  AlbumList nova;
  bool falhou = false, atingiuLimite = false;
  for (const char *dir : MEDIA_DIRS) {
    Dir d = LittleFS.openDir(dir);
    while (d.next()) {
      if (d.isDirectory()) continue;
      String n = String(dir) + "/" + d.fileName();
      // a animação de boot do firmware original não entra no álbum
      if ((isJpg(n) || isGif(n) || isQoi565(n)) && d.fileName() != "boot.gif" && d.fileName() != "boot.jpg") {
        if (!nova.push_back(n)) {
          falhou = true;
          break;
        }
        if (nova.size() >= ALBUM_MAX_LISTA) {
          atingiuLimite = true;
          break;
        }
      }
    }
    if (falhou || atingiuLimite) break;
  }
  if (falhou) {
    nova.clear();
    albumListComplete = false;
    return;  // a lista anterior continua válida; uma parcial nunca vira a lista ativa
  }
  char *buf = album.buf;
  album.buf = nova.buf;
  nova.buf = buf;
  uint16_t used = album.used, cap = album.cap;
  album.used = nova.used;
  album.cap = nova.cap;
  nova.used = used;
  nova.cap = cap;
  album.off.swap(nova.off);
  nova.clear();  // libera a lista anterior depois da troca atômica
  albumListComplete = true;
}

// Callbacks de arquivo do álbum (GIF e JPEG na tela, mesmo autor, mesma API): um arquivo aberto por vez, o mediaFile.
static void *mediaOpen(const char *fn, int32_t *size) {
  mediaFile = LittleFS.open(fn, "r");
  if (!mediaFile) return nullptr;
  *size = mediaFile.size();
  return &mediaFile;
}

static void mediaClose(void *) {
  if (mediaFile) mediaFile.close();
}

// Arquivo próprio, no heap só durante a decodificação: para quem decodifica um JPEG enquanto o álbum pode estar tocando
// um GIF (conferência do envio, capa ao vivo, camada de imagem). O GIF lê do mediaFile entre um quadro e outro; abrir
// outro arquivo nele fechava o do GIF, e o álbum parava no quadro seguinte.
static void *ownOpen(const char *fn, int32_t *size) {
  File *fl = new (std::nothrow) File(LittleFS.open(fn, "r"));
  if (!fl) return nullptr;
  if (!*fl) {
    delete fl;
    return nullptr;
  }
  *size = fl->size();
  return fl;
}

static void ownClose(void *h) {
  File *fl = (File *)h;
  if (!fl) return;
  fl->close();
  delete fl;
}

static int32_t mediaRead(File *fl, int32_t &iPos, int32_t iSize, uint8_t *buf, int32_t len) {
  yield();  // inclusive arquivos que gastam muito tempo em códigos LZW sem produzir pixels
  int32_t n = iSize - iPos;
  if (n > len) n = len;
  if (n <= 0) return 0;
  n = fl->read(buf, n);
  iPos = fl->position();
  return n;
}

static int32_t mediaSeek(File *fl, int32_t &iPos, int32_t iSize, int32_t pos) {
  if (pos < 0 || pos > iSize || !fl->seek(pos)) return -1;
  iPos = fl->position();
  return iPos;
}

static int32_t jpgRead(JPEGFILE *f, uint8_t *buf, int32_t len) {
  return mediaRead((File *)f->fHandle, f->iPos, f->iSize, buf, len);
}

static int32_t jpgSeek(JPEGFILE *f, int32_t pos) {
  return mediaSeek((File *)f->fHandle, f->iPos, f->iSize, pos);
}

struct AlbumGifDisplay {
  void startWrite() { tft.startWrite(); }
  void endWrite() { tft.endWrite(); }
  void setAddrWindow(int x, int y, int w, int h) { tft.setAddrWindow(x, y, w, h); }
  void writePixelsBE(uint16_t *p, int n) { tftPixelsBE(p, n); }
  void fillRect(int x, int y, int w, int h, uint16_t c) { tft.fillRect(x, y, w, h, c); }
};

static int jpgDraw(JPEGDRAW *p) {
  if (!uiClip.on) {
    if (inAlbum) {
      int sy0 = p->y + jpgShiftY;
      if (sy0 >= jpgClipY1) return 0;
      if (sy0 + p->iHeight <= jpgClipY0) return 1;
      int rowStart = max(0, (int)jpgClipY0 - sy0);
      int rowEnd = min(p->iHeight, (int)jpgClipY1 - sy0);
      if (rowStart >= rowEnd) return 1;
      if (albumClkPtr && albumClkPtr->active) {
        AlbumClockOverlay &albumClk = *albumClkPtr;
        if (jpgClockOnly &&
            (sy0 + rowEnd <= albumClk.y || sy0 + rowStart >= albumClk.y + ALBUM_CLK_H ||
             p->x + p->iWidth <= albumClk.x || p->x >= albumClk.x + ALBUM_CLK_W)) {
          return 1;
        }
        for (int row = rowStart; row < rowEnd; row++) {
          int sy = sy0 + row;
          uint16_t *src = p->pPixels + row * p->iWidth;
          if (jpgClockOnly && (sy < albumClk.y || sy >= albumClk.y + ALBUM_CLK_H)) continue;
          albumClockBlendRowBE(src, p->x, sy, p->iWidth, albumClk);
          if (jpgClockOnly) {
            int x0 = max(p->x, (int)albumClk.x);
            int x1 = min(p->x + p->iWidth, (int)albumClk.x + ALBUM_CLK_W);
            if (x0 < x1) {
              tft.startWrite();
              tft.setAddrWindow(x0, sy, x1 - x0, 1);
              tftPixelsBE(src + (x0 - p->x), x1 - x0);
              tft.endWrite();
            }
          }
        }
        if (!jpgClockOnly) {
          tftBitmapBE(p->x, sy0 + rowStart, p->pPixels + rowStart * p->iWidth, p->iWidth, rowEnd - rowStart);
        }
        return 1;
      }
      tftBitmapBE(p->x, sy0 + rowStart, p->pPixels + rowStart * p->iWidth, p->iWidth, rowEnd - rowStart);
      return 1;
    }
    if (p->y >= 240) return 0;
    tftBitmapBE(p->x, p->y, p->pPixels, p->iWidth, p->iHeight);
    return 1;
  }
  if (p->y >= 240 || p->y >= uiClip.y1) return 0;
  if (p->y + p->iHeight <= uiClip.y0 || p->x + p->iWidth <= uiClip.x0 || p->x >= uiClip.x1) return 1;
  blit(p->x, p->y, p->pPixels, p->iWidth, p->iHeight);  // recorta para a área suja; fora da tela, cai na faixa
  return 1;
}

static const int MAX_JPEG_DIM = 1920;  // escala máxima 1/8: nunca entrega mais de 240 px ao display

static bool jpgDimensionsOk(JPEGDEC *jpg) {
  return jpg->getWidth() > 0 && jpg->getHeight() > 0 && jpg->getWidth() <= MAX_JPEG_DIM && jpg->getHeight() <= MAX_JPEG_DIM;
}

static int jpgCheckDraw(JPEGDRAW *) {
  yield();
  return 1;
}

// O decodificador (~7,7 KB) + 2 tabelas AC (4 KB cada) cabem sem tabelas de faixa: sem bloco contiguo para JPEGDEC, nullptr (e o arquivo não é culpado).
static JPEGDEC *jpgAlloc() {
  if (ESP.getMaxFreeBlockSize() < sizeof(JPEGDEC) + 1024) return nullptr;
  return new (std::nothrow) JPEGDEC();
}

JpgResult validJpg(const String &path) {
  diagBlkSample();  // minblk: o maior bloco antes de o decodificador pegar ~18 KB
  JPEGDEC *jpg = jpgAlloc();
  if (!jpg) return JPG_NOMEM;
  bool opened = jpg->open(path.c_str(), ownOpen, ownClose, jpgRead, jpgSeek, jpgCheckDraw);
  bool ok = false;
  if (opened && jpgDimensionsOk(jpg)) {
    // 1/8 acelera a checagem do fluxo (~4x) mantendo a deteccao de truncamento/erro de memoria.
    int opt = (jpg->getWidth() >= 16 && jpg->getHeight() >= 16) ? JPEG_SCALE_EIGHTH : 0;
    jpg->setPixelType(RGB565_LITTLE_ENDIAN);
    ok = jpg->decode(0, 0, opt);
  }
  bool noMem = !ok && jpg->getLastError() == JPEG_ERROR_MEMORY;  // as tabelas do decodificador não couberam
  jpg->close();
  delete jpg;
  return ok ? JPG_OK : noMem ? JPG_NOMEM : JPG_BAD;
}

// Camada "image" dos pacotes: JPEG em /faces/<arquivo> (ou /live.jpg para "$live"), no ponto (x, y).
bool drawJpgAt(const char *file, int x, int y) {
  bool isLive = !strcmp(file, "$live");
  char path[40];
  if (isLive) {
    strcpy_P(path, PSTR("/live.jpg"));
    if (!liveImageVer || !fsOk || !LittleFS.exists(path)) return false;
  } else {
    if (strstr(file, "..") || !fsOk) return false;
    int n = snprintf_P(path, sizeof path, PSTR("/faces/%s"), file);
    if (n <= 0 || n >= (int)sizeof path || !LittleFS.exists(path)) return false;
  }
  JPEGDEC *jpg = jpgAlloc();
  if (!jpg) return false;
  bool ok = false;
  if (jpg->open(path, ownOpen, ownClose, jpgRead, jpgSeek, jpgDraw) && jpgDimensionsOk(jpg)) {
    int opt = 0;
    if (isLive) {
      int w = jpg->getWidth(), h = jpg->getHeight(), sc = 1;
      while (sc < 8 && (w / sc > 240 || h / sc > 240)) sc *= 2;
      opt = sc == 2 ? JPEG_SCALE_HALF : sc == 4 ? JPEG_SCALE_QUARTER : sc == 8 ? JPEG_SCALE_EIGHTH : 0;
    }
    jpg->setPixelType(uiClip.on ? RGB565_LITTLE_ENDIAN : RGB565_BIG_ENDIAN);
    ok = jpg->decode(x, y, opt);
  }
  jpg->close();
  delete jpg;
  return ok;
}

static JpgResult drawJpg(const String &f) {
  JPEGDEC *jpg = jpgAlloc();  // ~7,7 KB + 2x4 KB: só existem durante a decodificação
  if (!jpg) return JPG_NOMEM;
  bool ok = false;
  if (jpg->open(f.c_str(), mediaOpen, mediaClose, jpgRead, jpgSeek, jpgDraw) && jpgDimensionsOk(jpg)) {
    int w = jpg->getWidth(), h = jpg->getHeight(), sc = 1;
    while (sc < 8 && (w / sc > 240 || h / sc > 240)) sc *= 2;
    int opt = sc == 2 ? JPEG_SCALE_HALF : sc == 4 ? JPEG_SCALE_QUARTER : sc == 8 ? JPEG_SCALE_EIGHTH : 0;
    int dw = w / sc, dh = h / sc;
    if (inAlbum && !jpgClockOnly) albumClockSync();
    int viewY0 = (inAlbum && albumClkPtr) ? albumClkPtr->viewY0 : 0;
    int viewY1 = (inAlbum && albumClkPtr) ? albumClkPtr->viewY1 : 240;
    int viewH = viewY1 - viewY0;
    int ox = max(0, (240 - dw) / 2);
    int oy = viewY0 + (viewH - dh) / 2;
    jpgShiftY = (int16_t)oy;
    jpgClipY0 = (int16_t)viewY0;
    jpgClipY1 = (int16_t)viewY1;
    jpgImgX0 = (int16_t)ox;
    jpgImgY0 = (int16_t)max(viewY0, oy);
    jpgImgX1 = (int16_t)min(240, ox + dw);
    jpgImgY1 = (int16_t)min(viewY1, oy + dh);
    jpg->setPixelType(RGB565_BIG_ENDIAN);
    ok = jpg->decode(ox, 0, opt);
    if (ok && inAlbum && albumClkPtr) {
      AlbumGifDisplay out;
      if (albumClkPtr->active) albumClockPaintBox(out, uiRowBuf(), *albumClkPtr, 0x0000, jpgImgX0, jpgImgY0, jpgImgX1, jpgImgY1);
      else if (albumClkPtr->isBar()) albumBarPaint(out, uiRowBuf(), *albumClkPtr);
    }
  }
  bool noMem = !ok && jpg->getLastError() == JPEG_ERROR_MEMORY;
  jpg->close();
  delete jpg;
  return ok ? JPG_OK : noMem ? JPG_NOMEM : JPG_BAD;
}

static int32_t gifRead(GIFFILE *f, uint8_t *buf, int32_t len) {
  return mediaRead((File *)f->fHandle, f->iPos, f->iSize, buf, len);
}

static int32_t gifSeek(GIFFILE *f, int32_t pos) {
  return mediaSeek((File *)f->fHandle, f->iPos, f->iSize, pos);
}

static int gifCheckRead(void *ctx, uint8_t *buf, int n) {
  yield();  // a conferência completa de um arquivo grande não pode disparar o watchdog
  return ((File *)ctx)->read(buf, n);
}

bool validGif(const String &path) {
  File file = LittleFS.open(path, "r");
  if (!file) return false;
  const char *error = gifCheck(gifCheckRead, &file, 480, 480);
  file.close();
  return error == nullptr;
}

static void gifDraw(GIFDRAW *p) {
  AlbumGifDisplay out;
  albumGifDraw(gifRender, out, uiRowBuf(), gifOffX, gifOffY, gifScale, p,
               (albumClkPtr && albumClkPtr->active) ? albumClkPtr : nullptr,
               albumClkPtr ? albumClkPtr->viewY0 : 0, albumClkPtr ? albumClkPtr->viewY1 : 240);
}

bool qoiAnim = false;
static uint16_t qoiW = 0, qoiH = 0, qoiFrames = 0, qoiFrame = 0;
static int qoiOffX = 0, qoiOffY = 0;
static uint32_t qoiNextAt = 0;
// Alocado no heap apenas enquanto uma animação "QA65" está na tela (4 B de .bss em vez de 272 B fixos).
static Qoi565Reader *qoiRd = nullptr;

static int qoiRead(void *ctx, uint8_t *buf, int n) {
  yield();
  return ((File *)ctx)->read(buf, n);
}

bool validQoi565(const String &path) {
  File f = LittleFS.open(path, "r");
  if (!f) return false;
  bool ok = qoi565Validate(qoiRead, &f);
  f.close();
  return ok;
}

static bool qoiPlayNextFrame() {
  if (!qoiRd) return false;
  if (qoiFrame >= qoiFrames) {
    if (!mediaFile.seek(10)) return false;
    qoiRd->pos = qoiRd->len = 0;
    qoiFrame = 0;
  }
  uint16_t delayMs = 0;
  bool started = false;
  auto drawRectRow = [&](uint16_t fx, uint16_t fy, uint16_t fw, uint16_t fh, uint16_t, uint16_t *row, uint16_t rw) {
    if (!started) {
      tft.startWrite();
      tft.setAddrWindow(qoiOffX + fx, qoiOffY + fy, fw, fh);
      started = true;
    }
    tftPixelsBE(row, rw);
  };
  bool ok = qoi565DecodeFrame(*qoiRd, qoiW, qoiH, uiRowBuf(), drawRectRow, delayMs, true);
  if (started) tft.endWrite();
  if (!ok) return false;
  qoiFrame++;
  uint32_t alvo = qoiNextAt + max<uint32_t>(delayMs, 20);
  uint32_t minimo = millis() + 5;
  qoiNextAt = (int32_t)(alvo - minimo) < 0 ? minimo : alvo;
  return true;
}

static bool drawQoi565(const String &path) {
  mediaFile = LittleFS.open(path, "r");
  if (!mediaFile) return false;
  Qoi565Reader stackRd{qoiRead, &mediaFile};
  bool isAnim = false;
  uint16_t w = 0, h = 0, frames = 0;
  if (!qoi565ReadHeader(stackRd, isAnim, w, h, frames)) {
    mediaFile.close();
    return false;
  }
  qoiW = w;
  qoiH = h;
  int viewY0 = (inAlbum && albumClkPtr) ? albumClkPtr->viewY0 : 0;
  int viewY1 = (inAlbum && albumClkPtr) ? albumClkPtr->viewY1 : 240;
  int viewH = viewY1 - viewY0;
  qoiOffX = max(0, (240 - (int)w) / 2);
  qoiOffY = viewY0 + max(0, (viewH - (int)h) / 2);
  if (!isAnim) {
    bool started = false;
    auto drawRow = [&](uint16_t, uint16_t *row, uint16_t rw) {
      if (!started) {
        tft.startWrite();
        tft.setAddrWindow(qoiOffX, qoiOffY, w, h);
        started = true;
      }
      tftPixelsBE(row, rw);
    };
    bool ok = qoi565DecodePixels(stackRd, w, h, uiRowBuf(), drawRow, true);
    if (started) tft.endWrite();
    mediaFile.close();
    if (ok && inAlbum && albumClkPtr) {
      AlbumGifDisplay out;
      if (albumClkPtr->active) albumClockPaintBox(out, uiRowBuf(), *albumClkPtr, 0x0000, qoiOffX, qoiOffY, qoiOffX + w, qoiOffY + h);
      else if (albumClkPtr->isBar()) albumBarPaint(out, uiRowBuf(), *albumClkPtr);
    }
    return ok;
  }
  qoiRd = new (std::nothrow) Qoi565Reader(stackRd);
  if (!qoiRd) {
    mediaFile.close();
    return false;
  }
  qoiRd->ctx = &mediaFile;
  qoiFrames = frames;
  qoiFrame = 0;
  qoiAnim = true;
  qoiNextAt = millis();
  if (!qoiPlayNextFrame()) {
    qoiAnim = false;
    delete qoiRd;
    qoiRd = nullptr;
    mediaFile.close();
    return false;
  }
  return true;
}

static void releaseGif() {
  if (gif) {
    gif->close();
    delete gif;
    gif = nullptr;
  }
  if (qoiAnim || qoiRd) {
    qoiAnim = false;
    delete qoiRd;
    qoiRd = nullptr;
    mediaClose(nullptr);
  }
  gifNoMemTries = 0;
  albumGifRenderFree(gifRender);  // tabela de cores do filtro (768 B no heap)
  gifRender = AlbumGifRenderState();
}

void stopAlbum() {
  releaseGif();
  inAlbum = false;
  curFile = "";
  albumClkFree();
  jpgClockOnly = false;
  jpgShiftY = 0;
  jpgClipY0 = 0;
  jpgClipY1 = 240;
  gifClkMode = 0;
  uiInvalidate();  // o relógio redesenha tudo ao voltar
}

// O pacote de mostrador ativo (até ~6,6 KB) disputa o heap com o GIF (~676 B residentes + ~15,6 KB temporários
// por quadro em 4 blocos do nosso fork davicorrea0/AnimatedGIF-LowMem com GIF_PROFILE_TRANSIENT) e o JPEG (~7,7 KB + 2x4 KB
// em blocos separados). Esta triagem evita despejos óbvios; se a fragmentação ainda causar OOM, o pacote sai e o decodificador
// repete uma vez antes de contar a tentativa.
static void albumMakeRoom(uint32_t totalNeed, uint32_t maxBlockNeed) {
  uiOffscreenRelease();  // devolve a faixa de 8 KB antes de conferir o heap ou despejar o pacote
  if (facePackLoaded() && (ESP.getFreeHeap() < totalNeed || ESP.getMaxFreeBlockSize() < maxBlockNeed))
    facePackUnload();
}

// Pedidos reais por quadro em GIF_PROFILE_TRANSIENT: 8.192 + 4.096 + 768 + 2.537 = 15.593 B (−3.345 B frente ao fileBuf 4K).
// No umm_malloc do core 3.1.2, o pedido de 8.192 B ocupa 8.200 B: 8 B medidos de cabeçalho/arredondamento.
static constexpr uint32_t GIF_WORK_TOTAL = 15593;
static constexpr uint32_t GIF_WORK_MAX_BLOCK = 8192 + 8;
static_assert(GIF_WORK_TOTAL == GIF_TABLE_BYTES + GIF_PIXELS_BYTES + FILE_BUF_SIZE + GIF_SMALL_WORK_BYTES,
              "os temporários do GIF mudaram: refaça a conta acima (e a do sim/jpg_nomem_test.cjs)");

bool showAlbumItem(const String &f) {
  cpuBoost(3000);
  stopAlbum();
  if (!LittleFS.exists(f)) return false;
  if (!albumKeepStyleSeq) albumStyleSeq++;
  albumPillSlot = 0;
  albumPillAt = millis();
  const bool gifOk = !isGif(f) || gifOkOnce(f);  // antes de apagar a tela: o item anterior fica enquanto o arquivo é lido
  setLcdView(false);  // fotos e GIFs usam as cores normais mesmo com um LCD salvo em cfg.theme
  tft.fillScreen(0);
  uiInvalidate();
  inAlbum = true;
  curFile = f;
  if (isQoi565(f)) {
    albumClockSync();
    if (!drawQoi565(f)) uiError(tr("Q565 inválido", "Invalid Q565", "Q565 inválido"));
    return true;
  }
  if (isGif(f)) {
    if (!gifOk) {
      uiError(tr("GIF fora do padrão", "Unsupported GIF", "GIF fuera de norma"));
      return false;
    }
    diagBlkSample();  // minblk: o maior bloco antes do GIF (e antes de albumMakeRoom soltar o pacote)
    albumMakeRoom(sizeof(AnimatedGIF) + 1024 + GIF_WORK_TOTAL + 768, GIF_WORK_MAX_BLOCK);
    gif = new (std::nothrow) AnimatedGIF();  // ~676 B residentes (~15,6 KB temporários só durante playFrame())
    // tabela de cores do filtro (768 B) junto com o GIF, antes dos temporários de cada quadro: alocada no meio de um
    // quadro, ficaria presa entre eles e picotaria o heap. Sem memória, o GIF toca sem o filtro.
    if (gif && !gifRender.rgb) gifRender.rgb = (uint8_t *)malloc(256 * 3);
    if (!gif) {
      diagNoMem(1);
      uiError(tr("Sem memória p/ GIF", "No memory for GIF", "Sin memoria p/ GIF"));
      return true;  // mantém a tela de aviso até o próximo item
    }
    gif->begin(GIF_PALETTE_RGB565_BE);
    if (!gif->open(f.c_str(), mediaOpen, mediaClose, gifRead, gifSeek, gifDraw)) {
      gif->close();
      delete gif;
      gif = nullptr;
      albumGifRenderFree(gifRender);
      uiError(tr("GIF inválido", "Invalid GIF", "GIF inválido"));
      return false;
    }
    albumClockSync();
    AlbumClockOverlay emptyClk;
    AlbumClockOverlay &albumClk = albumClkPtr ? *albumClkPtr : emptyClk;
    int viewH = albumClk.viewY1 - albumClk.viewY0;
    gifScale = min(240 / gif->getCanvasWidth(), viewH / gif->getCanvasHeight());
    if (gifScale < 2) gifScale = 1;
    int gw = gif->getCanvasWidth() * gifScale;
    int gh = gif->getCanvasHeight() * gifScale;
    gifOffX = max(0, (240 - gw) / 2);
    gifOffY = gh > 240 ? albumClk.viewY0 : (albumClk.viewY0 + (viewH - gh) / 2);
    if (albumClk.isBar()) {
      AlbumGifDisplay out;
      albumBarPaint(out, uiRowBuf(), albumClk);
    }
    gifClkMode = albumClk.active ? 1 : 0;
    gifClkAt = millis();
    nextFrameAt = millis();  // não 0: com mais de 24,8 dias ligado, (int32_t)(millis() - 0) é negativo e o GIF nunca tocava
  } else {
    diagBlkSample();  // minblk: o maior bloco antes da foto (e antes de albumMakeRoom soltar o pacote)
    albumMakeRoom(sizeof(JPEGDEC) + 1024 + 8192, sizeof(JPEGDEC) + 1024);  // ~7,7 KB + 2x4 KB separados
    jpgClockOnly = false;
    JpgResult r = drawJpg(f);
    if (r == JPG_NOMEM && facePackLoaded()) {
      albumMakeRoom(UINT32_MAX, UINT32_MAX);  // faltou memória de verdade: o pacote sai (sempre por albumMakeRoom)
      r = drawJpg(f);  // uma única repetição com o pacote fora, antes de contar a falta de memória
    }
    if (r == JPG_NOMEM) {
      diagNoMem(0);
      uiError(tr("Sem memória p/ foto", "No memory for photo", "Sin memoria p/ foto"));  // o próximo item tenta de novo
    } else if (r == JPG_BAD) uiError(tr("JPG inválido", "Invalid JPG", "JPG inválido"));
  }
  return true;
}

#ifdef GIF_CRONO
uint32_t gifCronoN = 0, gifCronoSum = 0, gifCronoMax = 0;
uint32_t gifCronoDelay = 0, gifCronoGap = 0, gifCronoLast = 0;  // atraso pedido (ms) e intervalo real entre quadros (ms), somados
#endif

void albumLoop() {
  if (qoiAnim) {
    if ((int32_t)(millis() - qoiNextAt) >= 0 && !qoiPlayNextFrame()) stopAlbum();
    return;
  }
  if (!gif || (int32_t)(millis() - nextFrameAt) < 0) return;
  albumMakeRoom(GIF_WORK_TOTAL, GIF_WORK_MAX_BLOCK);
  int delayMs = 0;
#ifdef GIF_CRONO  // build de medição: tempo de cada quadro (decodificar + mandar à tela), lido no diag
  uint32_t cronoT0 = micros();
#endif
  if (albumClkPtr) albumClkPtr->touched = false;
  int r = gif->playFrame(false, &delayMs);
#ifdef GIF_CRONO
  uint32_t cronoDt = micros() - cronoT0;
  if (r >= 0) {
    gifCronoN++;
    gifCronoSum += cronoDt;
    if (cronoDt > gifCronoMax) gifCronoMax = cronoDt;
    gifCronoDelay += delayMs;
    uint32_t agora = cronoT0 / 1000;
    if (gifCronoLast) gifCronoGap += agora - gifCronoLast;
    gifCronoLast = agora;
  }
#endif
  if (r < 0) {
    if (gif->getLastError() == GIF_ERROR_MEMORY) {
      if (facePackLoaded()) {
        albumMakeRoom(UINT32_MAX, UINT32_MAX);  // faltou memória de verdade: o pacote sai (sempre por albumMakeRoom)
        nextFrameAt = millis() + 200;  // repete uma vez com o pacote fora sem gastar uma das cinco tentativas
        return;
      }
      if (++gifNoMemTries < 5) {
        nextFrameAt = millis() + 200;  // pico passageiro: tenta de novo sem perder a posição no arquivo
        return;
      }
      diagNoMem(1);
      releaseGif();
      curFile = "";
      uiError(tr("Sem memória p/ GIF", "No memory for GIF", "Sin memoria p/ GIF"));  // mantém inAlbum=true até o próximo item
      return;
    }
    stopAlbum();
    return;
  }
  gifNoMemTries = 0;
  if (gifClkMode && albumClkPtr && albumClkPtr->active) {
    AlbumClockOverlay &albumClk = *albumClkPtr;
    if (gifClkMode == 1) {
      AlbumGifDisplay out;
      if (albumClk.touched) {
        albumClockPaintBox(out, uiRowBuf(), albumClk, 0x0000,
                           gifRender.prevX, gifRender.prevY,
                           gifRender.prevX + gifRender.prevW, gifRender.prevY + gifRender.prevH);
      } else {
        albumClockPaintBox(out, uiRowBuf(), albumClk, 0x0000);
      }
      gifClkMode = 0;
    } else if (gifClkMode == 2 && albumClk.touched) {
      gifClkMode = 0;
    }
  }
  if (r == 0) gif->reset();  // último quadro: recomeça
  // O próximo quadro conta a partir da hora prevista deste, não do fim do desenho: antes, um quadro que levava 35 ms
  // para desenhar com 40 ms de atraso saía a cada 75 ms (GIF a ~53% da velocidade). Atrasado, não recupera em rajada:
  // segue com 5 ms de folga para o painel e o Wi-Fi entre um quadro e outro.
  uint32_t alvo = nextFrameAt + (uint32_t)max(delayMs, 20);
  uint32_t minimo = millis() + 5;
  nextFrameAt = (int32_t)(alvo - minimo) < 0 ? minimo : alvo;
}

void albumClockRefresh(bool full) {
  if (!inAlbum || !curFile.length()) return;
  int16_t prevY0 = albumClkPtr ? albumClkPtr->viewY0 : 0;
  int16_t prevY1 = albumClkPtr ? albumClkPtr->viewY1 : 240;
  bool wasPill = albumClkPtr && albumClkPtr->active;
  bool wasBar = albumClkPtr && albumClkPtr->isBar();
  int16_t prevX = albumClkPtr ? albumClkPtr->x : 0;
  int16_t prevY = albumClkPtr ? albumClkPtr->y : 0;
  bool changed = albumClockSync();
  if (!changed && !full) return;
  int16_t curY0 = albumClkPtr ? albumClkPtr->viewY0 : 0;
  int16_t curY1 = albumClkPtr ? albumClkPtr->viewY1 : 240;
  bool curPill = albumClkPtr && albumClkPtr->active;
  bool curBar = albumClkPtr && albumClkPtr->isBar();
  bool viewChanged = (curY0 != prevY0 || curY1 != prevY1);
  if (viewChanged || (wasPill && !curPill) || (wasBar && !curBar && !curPill) ||
      (wasPill && curPill && (prevX != albumClkPtr->x || prevY != albumClkPtr->y))) {
    albumKeepStyleSeq = true;
    showAlbumItem(curFile);
    albumKeepStyleSeq = false;
    return;
  }
  if (!albumClkPtr) return;
  AlbumClockOverlay &albumClk = *albumClkPtr;
  if (albumClk.isBar()) {
    AlbumGifDisplay out;
    albumBarPaint(out, uiRowBuf(), albumClk);
    return;
  }
  if (!albumClk.active) return;
  if (isGif(curFile)) {
    gifClkMode = full ? 1 : 2;
    gifClkAt = millis();
    if (gifClkMode == 2 && gif) {
      int cw = gif->getCanvasWidth() * gifScale, ch = gif->getCanvasHeight() * gifScale;
      bool outsideCanvas = albumClk.x + ALBUM_CLK_W <= gifOffX || albumClk.x >= gifOffX + cw ||
                           albumClk.y + ALBUM_CLK_H <= gifOffY || albumClk.y >= gifOffY + ch;
      if (outsideCanvas) {
        AlbumGifDisplay out;
        albumClockPaintBox(out, uiRowBuf(), albumClk, 0x0000);
        gifClkMode = 0;
      }
    }
    return;
  }
  if (isQoi565(curFile)) {
    if (!qoiAnim && albumClk.active) {
      AlbumGifDisplay out;
      albumClockPaintBox(out, uiRowBuf(), albumClk, 0x0000, qoiOffX, qoiOffY, qoiOffX + qoiW, qoiOffY + qoiH);
    }
    return;
  }
  albumMakeRoom(sizeof(JPEGDEC) + 1024 + 8192, sizeof(JPEGDEC) + 1024);
  jpgClockOnly = true;
  drawJpg(curFile);
  jpgClockOnly = false;
}

void albumClockTick() {
  if (!inAlbum || !curFile.length()) return;
  if (cfg.albumClock < 1 || cfg.albumClock > ALBUM_ACLK_MAX) {
    if (albumClkPtr && albumClkPtr->kind != ALBUM_OV_NONE) albumClockRefresh(true);
    return;
  }
  if (albumClkPtr && albumClkPtr->active && cfg.albumInfo == 0) {
    uint8_t maxSlots = (wx.ok && cfg.weatherOn && cfg.city[0]) ? 3 : 2;
    uint32_t dur = (albumPillSlot == 0) ? 5000UL : 4000UL;
    if ((uint32_t)(millis() - albumPillAt) >= dur) {
      albumPillSlot = (uint8_t)((albumPillSlot + 1) % maxSlots);
      albumPillAt = millis();
    }
  } else {
    albumPillSlot = 0;
  }
  albumClockRefresh(false);
  if (isGif(curFile) && gifClkMode && albumClkPtr && albumClkPtr->active) {
    if (gifClkMode == 2 && (int32_t)(millis() - gifClkAt) >= 400) {
      AlbumGifDisplay out;
      albumClockPaintBox(out, uiRowBuf(), *albumClkPtr, 0x0842);
      gifClkMode = 0;
    }
  }
}

// Decide o que mostrar quando não há Pomodoro: relógio ou um item do álbum.
void scheduleView() {
  uint32_t now = millis();
  if (viewUntil && (int32_t)(now - viewUntil) < 0) return;
  bool wantAlbum = !album.empty() && (cfg.mode == 1 || (cfg.mode == 2 && !inAlbum));
  if (wantAlbum) {
    size_t index = cfg.albumShuffle == ALBUM_SHUFFLE_ON
                       ? albumRandomNext(album.size(), albumIdx + album.size() - 1, [] { return ESP.random(); })
                       : albumIdx % album.size();
    albumIdx = index + 1;  // albumIdx - 1 é o item da tela; ao desligar o sorteio, a ordem segue dele
    const char *next = album[index];
    // Se o item já está na tela, evita piscar a foto ou reiniciar o GIF.
    if (!(inAlbum && curFile == next)) showAlbumItem(next);
  } else if (inAlbum) {
    stopAlbum();
  }
  viewUntil = now + cfg.albumDelay * 1000UL;
  if (!viewUntil) viewUntil = 1;
}

// ---------- pacotes de mostrador (/faces/<id>.json) ----------
bool idOk(const String &id) {
  if (!id.length() || id.length() > 23) return false;
  for (char c : id)
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
  return true;
}

uint16_t packLoadMs = 0;  // ms da última carga que deu certo (0 = nenhuma desde que ligou)

// Lê o arquivo e carrega no motor. Em erro, msg recebe o motivo.
bool loadPackFile(const String &path, String &msg) {
  File f = fsOk ? LittleFS.open(path, "r") : File();
  if (!f) {
    msg = F("arquivo nao encontrado");
    return false;
  }
  size_t n = f.size();
  if (n == 0 || n > 24576) {
    f.close();
    msg = F("pacote vazio ou maior que 24 KB");
    return false;
  }
  char err[96];
  // Cache binário pré-compilado (.fpk): só para /faces/<id>.json (nunca _novo.json).
  // Sem chamada extra a diagBlkSample() no caminho rápido (sim/telemetria_test.cjs).
  String fpkPath;
  bool useFpk = path.startsWith(F("/faces/")) && path.endsWith(F(".json")) && !path.startsWith(F("/faces/_"));
  if (useFpk) {
    fpkPath = path.substring(0, path.length() - 5) + F(".fpk");
    File cf = fsOk ? LittleFS.open(fpkPath, "r") : File();
    if (cf) {
      uint32_t t0 = millis();
      bool cok = facePackLoadBinFile(cf, n);
      cf.close();
      if (cok) {
        packLoadMs = min<uint32_t>(millis() - t0, 65535);
        f.close();
        uiInvalidate();
        return true;
      }
    }
  }
  diagBlkSample();  // minblk: o maior bloco antes de o pacote ocupar a RAM
  uint32_t t0 = millis();
  bool ok = facePackLoadFile(f, err, sizeof err);  // em passadas: o JSON não cabe inteiro na RAM
  if (ok) {
    packLoadMs = min<uint32_t>(millis() - t0, 65535);  // diag.pack
    if (useFpk && fsOk && !fsWriterBusy()) {
      File wf = LittleFS.open(fpkPath, "w");
      if (wf) {
        if (!facePackSaveBinFile(wf, n)) { wf.close(); LittleFS.remove(fpkPath); }
        else wf.close();
      }
    }
  }
  f.close();
  if (!ok) msg = err;
  uiInvalidate();
  return ok;
}

bool loadPack(const String &id) {
  String msg;
  return idOk(id) && loadPackFile("/faces/" + id + ".json", msg);
}

static uint32_t packRetryAt;  // próxima tentativa de packEnsureLoaded() depois de faltar memória (só vale com packRetryWait)
static bool packRetryWait;  // sem isso, o 0 inicial parecia "no futuro" depois de 24,8 dias ligado e o pacote nunca recarregava

// Volta o motor ao pacote salvo nas configurações (ou o libera, se o ativo é um embutido). Pacote ausente ou inválido
// volta ao Matriz; se o que faltou foi memória agora, o mostrador fica e packEnsureLoaded() tenta de novo em 2 s (antes,
// uma falta de RAM passageira depois de instalar um pacote trocava o mostrador da pessoa pelo Matriz).
void restoreActivePack() {
  String msg;
  if (cfg.theme == THEME_PACK && idOk(cfg.facePkg) && loadPackFile("/faces/" + String(cfg.facePkg) + ".json", msg)) return;
  facePackUnload();
  if (cfg.theme == THEME_PACK && (msg.indexOf(F("sem memoria")) >= 0 || msg.indexOf(F("NoMemory")) >= 0)) {
    packRetryAt = millis() + 2000;
    packRetryWait = true;
    uiInvalidate();
    return;
  }
  if (cfg.theme == THEME_PACK && fsOk) cfg.theme = THEME_MATRIX;  // memória que não abriu: a escolha fica para quando ela voltar
  uiInvalidate();
}

// Recarrega o pacote ativo que o álbum ou o OTA tiraram da RAM (só o relógio precisa dele). Diferente de
// restoreActivePack(), nunca mexe em cfg.theme: se faltar memória agora, tenta de novo em 2 s e a tela mostra
// "Pacote ausente" até lá. Pacote apagado de verdade já é tratado na hora da remoção (/api/facedelete).

void packEnsureLoaded() {
  if (cfg.theme != THEME_PACK || previewActive() || facePackLoaded()) return;
  if (packRetryWait && (int32_t)(millis() - packRetryAt) < 0) return;
  packRetryWait = false;
  if (!loadPack(cfg.facePkg)) { packRetryAt = millis() + 2000; packRetryWait = true; }
}

String packUploadError;

static UploadGate packGate;

bool packFaceReady = false;

// Recebe "face" (o .json) e, opcional, "preview" (o .png) em arquivos temporários.
void handlePackUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    if (uploadFile) uploadFile.close();
    packGate.begin(false, 0);
    if (up.name == "face") { packUploadError = ""; packFaceReady = false; }
    if (!panelOk() || !uploadAuthed()) {
      packUploadError = F("Proibido");
      server.client().stop();  // sem login: não lê o pacote recusado (com login, a mensagem de erro chega ao painel)
      return;
    }
    if (up.name != "face" && up.name != "preview") { packUploadError = F("Campo invalido"); return; }
    if (packUploadError.length()) return;
    if (!fsOk) {
      packUploadError = F("Sistema de arquivos indisponivel");
      return;
    }
    if (!LittleFS.exists(F("/faces"))) LittleFS.mkdir(F("/faces"));
    if (up.name == "face") { LittleFS.remove(F("/faces/_novo.json")); LittleFS.remove(F("/faces/_novo.png")); }
    uploadFile = LittleFS.open(up.name == "preview" ? String(F("/faces/_novo.png")) : String(F("/faces/_novo.json")), "w");
    if (!uploadFile) { packUploadError = F("Falha ao criar arquivo"); return; }
    packGate.begin(true, up.name == "face" ? 24576 : 65536);
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!packGate.active) return;
    if (!packGate.take(up.currentSize)) packUploadError = F("Arquivo grande demais");
    else if (uploadFile.write(up.buf, up.currentSize) != up.currentSize) packUploadError = F("Memoria cheia");
    if (packUploadError.length()) { uploadFile.close(); packGate.stop(); }
  } else if (up.status == UPLOAD_FILE_END || up.status == UPLOAD_FILE_ABORTED) {
    if (uploadFile) uploadFile.close();
    if (up.status == UPLOAD_FILE_ABORTED) {
      if (packGate.active || packFaceReady) {
        LittleFS.remove(F("/faces/_novo.json"));
        LittleFS.remove(F("/faces/_novo.png"));
      }
      packUploadError = F("Envio interrompido");
    }
    if (packGate.active && !packUploadError.length() && up.name == "face") packFaceReady = true;
    packGate.stop();
    if (packUploadError.length()) packFaceReady = false;
  }
}

bool telaLivre(bool comAlbum, bool comPausa) {
  uint32_t now = millis();
  bool faseLivre = phase == IDLE || (comPausa && (phase == SHORT_BREAK || phase == LONG_BREAK));
  return faseLivre && !previewActive() && (comAlbum || !inAlbum) && !vcomTestUntil && !colorTestRequested && !colorTestUntil &&
         !(bootHoldUntil && (int32_t)(now - bootHoldUntil) < 0) && !(alertUntil && (int32_t)(now - alertUntil) < 0) &&
         !recoveryMode && !portalMode && !screenDark();
}

static uint32_t rotDadosAgora;

static bool rotTemCampo(const char *campo) { return appDataGet(campo, rotDadosAgora) != nullptr; }

static bool rotPularPacote(const char *id) {
  char path[40];
  snprintf(path, sizeof path, "/faces/%s.txt", id);
  File f = LittleFS.open(path, "r");
  if (!f) return false;
  f.setTimeout(0);
  char linha[104];
  for (int i = 0; i < 3; i++) {
    if (!f.available()) { f.close(); return false; }
    size_t n = f.readBytesUntil('\n', linha, sizeof linha - 1);
    if (n == sizeof linha - 1) { f.close(); return false; }
  }
  if (!f.available()) { f.close(); return false; }
  size_t n = f.readBytesUntil('\n', linha, sizeof linha - 1);
  f.close();
  if (n && linha[n - 1] == '\r') n--;
  linha[n] = 0;
  rotDadosAgora = millis();
  return rodPularMiniapp(linha, rotTemCampo);
}

// chave do mostrador que está na tela, no formato da lista: "t:N" ou "p:id"
static void rotChave(char *out, size_t n) {
  if (cfg.theme == THEME_PACK) snprintf(out, n, "p:%s", cfg.facePkg);
  else snprintf(out, n, "t:%u", (unsigned)cfg.theme);
}

// Quanto o mostrador que está na tela fica (ms): o tempo dele em /rotime.txt (só vale para item que está na lista) ou o
// "Trocar de mostrador". Cacheado por (theme, facePkg, rotMin) e invalidado em rotSet/rotTimesSet/rotTimesLoad: mudar
// qualquer um deles vale na hora, sem varrer rotList e rotTimes em toda volta do loop().
static uint32_t rotCacheMs = 0;
static uint8_t rotCacheTheme = 255, rotCacheMin = 0;
static char rotCachePkg[24] = "";
static bool rotCacheOk = false;

static uint32_t rotEspera() {
  if (rotCacheOk && rotCacheTheme == cfg.theme && rotCacheMin == cfg.rotMin &&
      (cfg.theme != THEME_PACK || !strcmp(rotCachePkg, cfg.facePkg)))
    return rotCacheMs;
  char cur[32];
  rotChave(cur, sizeof cur);
  uint16_t padrao = (uint16_t)cfg.rotMin * 60;
  rotCacheMs = (uint32_t)(rodNaLista(rotList.c_str(), cur) ? rodSegundos(rotTimes.c_str(), cur, padrao) : padrao) * 1000UL;
  rotCacheTheme = cfg.theme;
  rotCacheMin = cfg.rotMin;
  if (cfg.theme == THEME_PACK) strlcpy(rotCachePkg, cfg.facePkg, sizeof rotCachePkg);
  else rotCachePkg[0] = 0;
  rotCacheOk = true;
  return rotCacheMs;
}

// recomeça a contagem agora (a espera vem de rotEspera())
static void rotRecomecar() {
  rotAt = millis();
  rotArmed = true;
}

void rotSet(const String &v) {
  String s;
  s.reserve(min((size_t)300, v.length()) + 1);
  for (char c : v)  // só o formato da lista: nada de aspas ou barras no JSON do estado
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == ':' || c == ',' || c == '-' || c == '_') s += c;
  if (s.length() > 300) {  // corta na última vírgula até o 300º; sem vírgula (lastIndexOf = -1, que o substring lê como "tudo") a lista é inválida
    int cut = s.lastIndexOf(',', 300);
    s = cut > 0 ? s.substring(0, cut) : String();
  }
  rotList = s;
  rotCacheOk = false;
  rotRecomecar();
  if (!fsOk) return;
  if (!s.length()) LittleFS.remove("/rotation.txt");
  else {
    File f = LittleFS.open("/rotation.txt", "w");
    if (f) {
      f.print(s);
      f.close();
    }
  }
}

void rotLoop() {
  if (!cfg.rotMin || !rotList.length() || !telaLivre()) return;
  if (rotArmed && (uint32_t)(millis() - rotAt) < rotEspera()) return;
  char cur[32];
  rotChave(cur, sizeof cur);
  static String rotParou;
  char anterior[32], primeiro[32] = "";
  strlcpy(anterior, rotParou.length() ? rotParou.c_str() : cur, sizeof anterior);
  int cargas = 0;
  for (int tries = 0; tries < 32; tries++) {
    char item[32];
    if (!rodProximo(rotList.c_str(), anterior, item, sizeof item)) break;
    if (!primeiro[0]) strlcpy(primeiro, item, sizeof primeiro);
    else if (!strcmp(item, primeiro)) break;
    strlcpy(anterior, item, sizeof anterior);
    if (!strcmp(item, cur)) {
      rotParou = "";
      rotRecomecar();
      return;
    }
    if (item[0] == 't' && item[1] == ':') {
      int t = atoi(item + 2);
      if (t < 0 || t >= THEME_COUNT) continue;
      cfg.theme = t;
      facePackUnload();
    } else if (item[0] == 'p' && item[1] == ':') {
      const char *id = item + 2;
      if (rotPularPacote(id)) continue;
      cargas++;
      if (!loadPack(id)) {
        rotParou = item;
        if (cargas >= 2) { rotAt = millis() - (rotEspera() - 2000); rotArmed = true; return; }  // tenta de novo em ~2 s
        continue;
      }
      cfg.theme = THEME_PACK;
      strlcpy(cfg.facePkg, id, sizeof cfg.facePkg);
    } else continue;
    rotParou = "";
    rotRecomecar();
    uiInvalidateSlide();
    return;
  }
  rotParou = "";
  rotRecomecar();
}

void rotTimesSet(const String &v) {
  char limpo[301];
  rodLimparTempos(v.c_str(), limpo, sizeof limpo);
  rotTimes = limpo;
  rotCacheOk = false;
  rotRecomecar();
  if (!fsOk) return;
  if (!rotTimes.length()) LittleFS.remove("/rotime.txt");
  else {
    File f = LittleFS.open("/rotime.txt", "w");
    if (f) {
      f.print(rotTimes);
      f.close();
    }
  }
}

// Só no início: lê o /rotime.txt sem regravá-lo (o rotTimesSet grava) e sem rearmar a contagem.
void rotTimesLoad() {
  File f = fsOk ? LittleFS.open("/rotime.txt", "r") : File();
  if (!f) return;
  f.setTimeout(0);
  char buf[301], limpo[301];
  size_t n = f.readBytes(buf, sizeof buf - 1);
  f.close();
  buf[n] = 0;
  rodLimparTempos(buf, limpo, sizeof limpo);
  rotTimes = limpo;
  rotCacheOk = false;
}
