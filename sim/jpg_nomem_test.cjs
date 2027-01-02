// Foto sem memória × foto estragada: compila drawJpg/jpgAlloc/showAlbumItem reais do firmware (sim/fonte.cjs) com um JPEGDEC
// de mentira e confere que a falta de memória (alocação nula ou maior bloco livre pequeno) mostra
// "Sem memoria p/ foto" e NÃO "JPG invalido", e que só o decodificador recusando o arquivo dá "JPG invalido".
// Uso: node sim/jpg_nomem_test.cjs saida.cpp [fonte.cpp]; depois g++ -std=c++17 saida.cpp.
const fs = require('fs'), path = require('path');
const source = (process.argv[3] ? fs.readFileSync(process.argv[3], 'utf8') : require('./fonte.cjs'));
const out = process.argv[2];
if (!out) throw Error('output.cpp required');
function fn(sig) { const a = source.indexOf(sig), b = source.indexOf('\n}', a); if (a < 0 || b < 0) throw Error(sig); return source.slice(a, b + 2); }
const enumLine = source.match(/enum JpgResult[^\n]*\n/)[0];
if (!/validJpg/.test(source) || !/r != JPG_OK/.test(source)) throw Error('upload deve tratar JpgResult');
const header = path.relative(path.dirname(path.resolve(out)), path.resolve(__dirname, '../smalltv-pomodoro/album_clock_overlay.h')).replaceAll('\\', '/');
fs.writeFileSync(out, `#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <new>
#include <string>
#include <vector>
#include <algorithm>
#include "${header}"
using std::lroundf;
using std::max;
using String = std::string;
#define tr(pt, en, es) (pt)
static bool g_alloc = true, g_open = true, g_decode = true; static int g_err = 0; static uint32_t g_maxBlock = 100000, g_freeHeap = 100000;
static int g_decodes = 0, g_unloads = 0, g_loads = 0; static bool g_packLoaded = false, g_packAtAlloc = false, g_loadOk = true, g_isGif = false, g_preview = false, g_recoverOnUnload = false;
static int g_gifPlayR = 1, g_gifErr = 0, g_gifResets = 0, g_gifDelay = 50;
static uint32_t g_now = 0;
uint32_t millis() { return g_now; }
bool previewActive() { return g_preview; }
static int g_samples = 0, g_nomem[2] = {0, 0};
void diagBlkSample() { g_samples++; }
void diagNoMem(uint8_t what) { g_nomem[what]++; }
enum { THEME_MATRIX = 0, THEME_PACK = 200 };
static const uint8_t LANG_PACK = 6;  // lang_pack.h
struct { int theme = THEME_MATRIX; char facePkg[24] = "koi"; uint8_t albumClock = 0, albumInfo = 0, lang = 0, hour12 = 0, weatherOn = 0, fahr = 0; char city[32] = ""; } cfg;
static struct { bool ok = false; float t = 0; uint8_t code = 0; bool day = true; } wx;
bool facePackLoaded() { return g_packLoaded; }
void uiOffscreenRelease() {}
void facePackUnload() { if (g_packLoaded) { g_packLoaded = false; g_unloads++; g_maxBlock += 6627; g_freeHeap += 6627; if (g_recoverOnUnload) { g_alloc = g_open = g_decode = true; g_gifPlayR = 1; g_gifErr = 0; } } }  // libera ~6,6 KB de bloco
bool loadPack(const String &) { g_loads++; g_packLoaded = g_loadOk; return g_loadOk; }
struct { uint32_t getMaxFreeBlockSize() { return g_maxBlock; } uint32_t getFreeHeap() { return g_freeHeap < g_maxBlock ? g_maxBlock : g_freeHeap; } } ESP;
enum { JPEG_ERROR_MEMORY = 5, JPEG_DECODE_ERROR = 2 };
enum { RGB565_LITTLE_ENDIAN = 1, RGB565_BIG_ENDIAN = 2, JPEG_SCALE_HALF = 2, JPEG_SCALE_QUARTER = 4, JPEG_SCALE_EIGHTH = 8 };
struct JPEGDEC {
  uint8_t pad[7652];
  static void *operator new(size_t n, const std::nothrow_t &) noexcept { g_packAtAlloc = g_packLoaded; return g_alloc ? malloc(n) : nullptr; }
  static void operator delete(void *p) { free(p); }
  template <class... A> bool open(A...) { return g_open; }
  int getWidth() { return 100; } int getHeight() { return 100; }
  void setPixelType(int) {}
  bool decode(int, int, int) { g_decodes++; return g_decode; }
  int getLastError() { return (g_open && g_decode) ? 0 : g_err; }
  void close() {}
};
struct JPEGDRAW; int mediaOpen, mediaClose, ownOpen, ownClose, jpgRead, jpgSeek, jpgDraw;
enum { GIF_PALETTE_RGB565_LE = 1, GIF_PALETTE_RGB565_BE = 2, GIF_SUCCESS = 0, GIF_DECODE_ERROR = 1, GIF_ERROR_MEMORY = 9 };
struct AnimatedGIF {
  uint8_t pad[668];
  static void *operator new(size_t n, const std::nothrow_t &) noexcept { g_packAtAlloc = g_packLoaded; return g_alloc && g_maxBlock >= n ? malloc(n) : nullptr; }
  static void operator delete(void *p) { free(p); }
  void begin(int) {} template <class... A> bool open(A...) { return true; } void close() {}
  int getCanvasWidth() { return 1; } int getCanvasHeight() { return 1; }
  int playFrame(bool, int *d) { if (d) *d = g_gifDelay; return g_gifPlayR; }
  int getLastError() { return g_gifErr; }
  void reset() { g_gifResets++; }
};
struct AlbumGifRenderState { uint8_t *rgb = nullptr; int16_t prevX = 0, prevY = 0, prevW = 0, prevH = 0; };  // tabela de cores do filtro (album_gif_renderer.h)
static AlbumGifRenderState gifRender;
static AlbumClockOverlay *albumClkPtr = nullptr;
static AlbumClockOverlay *albumClkEnsure() { if (!albumClkPtr) albumClkPtr = new (std::nothrow) AlbumClockOverlay(); return albumClkPtr; }
static void albumClkFree() { delete albumClkPtr; albumClkPtr = nullptr; }
static bool jpgClockOnly = false;
static int16_t jpgImgX0 = 0, jpgImgY0 = 0, jpgImgX1 = 0, jpgImgY1 = 0;
static int16_t jpgShiftY = 0, jpgClipY0 = 0, jpgClipY1 = 240;
static uint8_t gifClkMode = 0; static uint32_t gifClkAt = 0;
static uint8_t albumStyleSeq = 255; static bool albumKeepStyleSeq = false;
static uint8_t albumPillSlot = 0; static uint32_t albumPillAt = 0;
static uint16_t g_rowBuf[240];
uint16_t *uiRowBuf() { return g_rowBuf; }
struct AlbumGifDisplay { void startWrite() {} void endWrite() {} void setAddrWindow(int, int, int, int) {} void writePixelsBE(uint16_t *, int) {} void fillRect(int, int, int, int, uint16_t) {} };
bool localNow(struct tm &t) { memset(&t, 0, sizeof t); return false; }
${fn('static bool albumClockSync(')}
static void albumGifRenderFree(AlbumGifRenderState &st) { free(st.rgb); st.rgb = nullptr; }
using std::min;
AnimatedGIF *gif = nullptr; static int gifOffX, gifOffY, gifScale = 1; static uint32_t nextFrameAt; static uint8_t gifNoMemTries = 0, gifPrevDisp = 0; int gifRead, gifSeek, gifDraw;
static std::string lastErr; static bool inAlbum = false; static String curFile;
void uiError(const char *m) { lastErr = m; }
void uiInvalidate() {} void setLcdView(bool) {}
bool isQoi565(const String &) { return false; }
static bool drawQoi565(const String &) { return false; }
static void cpuBoost(uint32_t) {}
static bool qoiAnim = false;
static uint32_t qoiNextAt = 0;
static struct QoiDummy {} *qoiRd = nullptr;
static bool qoiPlayNextFrame() { return false; }
static void qoiMediaCloseStub(void *) {}
#define mediaClose qoiMediaCloseStub
${fn('static void releaseGif(')}
#undef mediaClose
${fn('void stopAlbum(')}
static bool g_black = false;
struct { void fillScreen(int) { g_black = true; } } tft;
struct { bool exists(const String &) { return true; } } LittleFS;
bool isGif(const String &) { return g_isGif; }
static int g_gifChecks = 0; static bool g_gifValid = true, g_blackAtCheck = false;
bool validGif(const String &) { g_gifChecks++; g_blackAtCheck = g_black; return g_gifValid; }
struct { std::vector<String> v; size_t size() const { return v.size(); } const char *operator[](size_t i) const { return v[i].c_str(); } } album;
static constexpr size_t ALBUM_MAX_LISTA = 128;
${source.match(/static uint32_t gifOkBits[^\n]*\n/)[0]}${source.match(/void gifOkForget\(\)[^\n]*\n/)[0]}${fn('static bool gifOkOnce(')}
const int MAX_JPEG_DIM = 1920;
${fn('bool jpgDimensionsOk(')}
static int jpgCheckDraw(JPEGDRAW *) { return 1; }
${enumLine}${fn('JPEGDEC *jpgAlloc() {')}
${fn('JpgResult validJpg(')}
${fn('static void albumMakeRoom(')}
${(source.match(/static constexpr uint32_t GIF_WORK_TOTAL[^;]*;[^;]*GIF_WORK_MAX_BLOCK[^;]*;/) || [''])[0]}
static uint32_t packRetryAt;
static bool packRetryWait;
${fn('JpgResult drawJpg(')}
${fn('bool showAlbumItem(')}
${fn('void albumLoop(')}
${fn('void packEnsureLoaded(')}
#define CHECK(c) do { if (!(c)) { printf("FALHA linha %d: %s (msg='%s')\\n", __LINE__, #c, lastErr.c_str()); return 1; } } while (0)
static void reset() { releaseGif(); g_err = 0; g_unloads = g_loads = 0; g_packLoaded = g_packAtAlloc = g_isGif = g_preview = g_recoverOnUnload = false; g_loadOk = true; g_now = 100000; packRetryAt = 0; packRetryWait = false; cfg.theme = THEME_MATRIX; cfg.albumClock = 0; cfg.albumInfo = 0; albumClkFree(); jpgClockOnly = false; jpgImgX0 = jpgImgY0 = jpgImgX1 = jpgImgY1 = 0; jpgShiftY = 0; jpgClipY0 = 0; jpgClipY1 = 240; gifClkMode = 0; gifClkAt = 0; albumStyleSeq = 255; albumKeepStyleSeq = false; albumPillSlot = 0; albumPillAt = 0; g_alloc = g_open = g_decode = true; g_maxBlock = g_freeHeap = 100000; lastErr.clear(); g_decodes = 0; g_nomem[0] = g_nomem[1] = 0; g_samples = 0; g_gifPlayR = 1; g_gifErr = 0; g_gifResets = 0; g_gifDelay = 50; inAlbum = false; curFile.clear(); }
int main() {
  reset(); CHECK(showAlbumItem("/a.jpg") && lastErr.empty() && g_decodes == 1);                    // arquivo bom: sem aviso
  reset(); g_alloc = false; CHECK(drawJpg("/a.jpg") == JPG_NOMEM);                                // new nothrow nulo
  reset(); g_alloc = false; CHECK(showAlbumItem("/a.jpg") && lastErr == "Sem memória p/ foto" && g_decodes == 0);
  reset(); g_maxBlock = 4000; CHECK(drawJpg("/a.jpg") == JPG_NOMEM && g_decodes == 0);            // maior bloco livre pequeno
  reset(); g_maxBlock = 4000; CHECK(showAlbumItem("/a.jpg") && lastErr == "Sem memória p/ foto");
  reset(); g_maxBlock = sizeof(JPEGDEC) + 1024; CHECK(drawJpg("/a.jpg") == JPG_OK);              // limite exato basta
  reset(); g_maxBlock = sizeof(JPEGDEC) + 1023; CHECK(drawJpg("/a.jpg") == JPG_NOMEM);
  reset(); g_open = false; CHECK(drawJpg("/b.jpg") == JPG_BAD);                                   // arquivo recusado ao abrir
  reset(); g_open = false; CHECK(showAlbumItem("/b.jpg") && lastErr == "JPG inválido");
  reset(); g_decode = false; CHECK(showAlbumItem("/b.jpg") && lastErr == "JPG inválido");         // recusado ao decodificar
  // tabelas do decodificador sem memória (open ou DecodeJPEG devolve JPEG_ERROR_MEMORY): é falta de RAM, não arquivo ruim
  reset(); g_decode = false; g_err = JPEG_ERROR_MEMORY; CHECK(drawJpg("/a.jpg") == JPG_NOMEM && validJpg("/a.jpg") == JPG_NOMEM);
  reset(); g_decode = false; g_err = JPEG_ERROR_MEMORY; CHECK(showAlbumItem("/a.jpg") && lastErr == "Sem memória p/ foto");
  reset(); g_open = false; g_err = JPEG_ERROR_MEMORY; CHECK(drawJpg("/a.jpg") == JPG_NOMEM && validJpg("/a.jpg") == JPG_NOMEM);
  reset(); g_open = false; g_err = JPEG_ERROR_MEMORY; CHECK(showAlbumItem("/a.jpg") && lastErr == "Sem memória p/ foto");
  reset(); g_decode = false; g_err = JPEG_DECODE_ERROR; CHECK(drawJpg("/b.jpg") == JPG_BAD && validJpg("/b.jpg") == JPG_BAD);  // estragado continua BAD
  reset(); CHECK(validJpg("/a.jpg") == JPG_OK);
  reset(); g_open = false; CHECK(validJpg("/b.jpg") == JPG_BAD);
  reset(); g_alloc = false; CHECK(validJpg("/a.jpg") == JPG_NOMEM);
  // a falta de memória some sozinha: o próximo item, com memória, mostra a foto sem nenhum aviso
  reset(); g_alloc = false; showAlbumItem("/a.jpg"); lastErr.clear(); g_alloc = true;
  CHECK(showAlbumItem("/a.jpg") && lastErr.empty() && g_decodes == 1);
  // ---- pacote de mostrador × álbum: só sai da RAM sob pressão, e a ordem importa (liberar ANTES de alocar) ----
  const uint32_t JPG_NEED = sizeof(JPEGDEC) + 1024 + 8192, JPG_BLK = sizeof(JPEGDEC) + 1024;
  const uint32_t GIF_NEED = sizeof(AnimatedGIF) + 1024 + GIF_WORK_TOTAL + 768, GIF_BLK = 8192 + 8;  // pedidos reais + overhead medido do umm_malloc (album.cpp)
  reset(); g_packLoaded = true; g_freeHeap = g_maxBlock = JPG_NEED; CHECK(showAlbumItem("/a.jpg") && g_unloads == 0 && g_packLoaded && lastErr.empty());  // folga: o pacote fica
  reset(); g_packLoaded = true; g_freeHeap = JPG_NEED; g_maxBlock = JPG_BLK; CHECK(showAlbumItem("/a.jpg") && g_unloads == 0 && g_packLoaded && lastErr.empty());  // heap fragmentado mas cabe: pacote fica
  reset(); g_packLoaded = true; g_freeHeap = JPG_NEED - 1; g_maxBlock = JPG_BLK; CHECK(showAlbumItem("/a.jpg") && g_unloads == 1 && !g_packLoaded && !g_packAtAlloc && lastErr.empty()); // aperto no total: libera antes
  reset(); g_packLoaded = true; g_freeHeap = g_maxBlock = sizeof(JPEGDEC) + 1024; CHECK(showAlbumItem("/a.jpg") && !g_packLoaded && lastErr.empty());  // só cabia o decodificador: com o pacote fora, a foto aparece
  reset(); g_packLoaded = true; g_decode = false; g_err = JPEG_ERROR_MEMORY; g_recoverOnUnload = true; CHECK(showAlbumItem("/a.jpg") && g_unloads == 1 && g_decodes == 2 && g_nomem[0] == 0 && lastErr.empty());  // OOM real: repete uma vez antes de contar
  reset(); g_freeHeap = g_maxBlock = JPG_NEED - 1; CHECK(showAlbumItem("/a.jpg") && g_unloads == 0);                       // sem pacote carregado, nada a liberar
  reset(); g_isGif = true; g_packLoaded = true; g_freeHeap = g_maxBlock = GIF_NEED; CHECK(showAlbumItem("/a.gif") && g_unloads == 0 && g_packLoaded);
  reset(); g_isGif = true; g_packLoaded = true; g_freeHeap = GIF_NEED; g_maxBlock = GIF_BLK; CHECK(showAlbumItem("/a.gif") && g_unloads == 0 && g_packLoaded);  // 4 blocos separados cabem sem despejar o pacote
  reset(); g_isGif = true; g_packLoaded = true; g_freeHeap = GIF_NEED; g_maxBlock = GIF_BLK - 1; CHECK(showAlbumItem("/a.gif") && g_unloads == 1 && !g_packAtAlloc && lastErr.empty() && gif != nullptr);
  reset(); g_isGif = true; g_packLoaded = true; g_freeHeap = GIF_NEED - 1; g_maxBlock = GIF_BLK; CHECK(showAlbumItem("/a.gif") && g_unloads == 1 && !g_packAtAlloc && lastErr.empty() && gif != nullptr);
  reset(); g_isGif = true; g_packLoaded = true; g_freeHeap = g_maxBlock = 100; g_alloc = false; CHECK(showAlbumItem("/a.gif") && g_unloads == 1 && lastErr == "Sem memória p/ GIF");  // nem sem o pacote: aviso, sem travar
  // ---- volta ao relógio: recarrega sem mexer no tema, com nova tentativa em 2 s ----
  reset(); cfg.theme = THEME_MATRIX; packEnsureLoaded(); CHECK(g_loads == 0);                                  // mostrador embutido: nada a recarregar
  reset(); cfg.theme = THEME_PACK; g_packLoaded = true; packEnsureLoaded(); CHECK(g_loads == 0);               // já carregado
  reset(); cfg.theme = THEME_PACK; g_preview = true; packEnsureLoaded(); CHECK(g_loads == 0);                  // prévia manda no motor
  reset(); cfg.theme = THEME_PACK; packEnsureLoaded(); CHECK(g_loads == 1 && g_packLoaded && cfg.theme == THEME_PACK);
  reset(); cfg.theme = THEME_PACK; g_loadOk = false; packEnsureLoaded(); CHECK(g_loads == 1 && cfg.theme == THEME_PACK);  // falha: tema intacto
  g_now += 1999; packEnsureLoaded(); CHECK(g_loads == 1);                                                      // antes de 2 s não tenta de novo
  g_now += 1; g_loadOk = true; packEnsureLoaded(); CHECK(g_loads == 2 && g_packLoaded && cfg.theme == THEME_PACK);
  packEnsureLoaded(); CHECK(g_loads == 2);                                                                     // já carregado: não relê
  // ligado há 30 dias (> 24,8: (int32_t)(millis() - 0) é negativo): o 0 inicial não pode parecer prazo no futuro e travar a recarga
  reset(); g_now = 30u * 86400000u; cfg.theme = THEME_PACK; packEnsureLoaded(); CHECK(g_loads == 1 && g_packLoaded);
  // ---- telemetria (diag.minblk, diag.nomem): amostra o maior bloco ANTES de gastá-lo e conta só a falta de memória ----
  reset(); g_samples = g_nomem[0] = g_nomem[1] = 0; g_alloc = false; showAlbumItem("/a.jpg"); CHECK(g_samples == 1 && g_nomem[0] == 1 && g_nomem[1] == 0);
  reset(); g_samples = g_nomem[0] = g_nomem[1] = 0; g_isGif = true; g_maxBlock = 100; showAlbumItem("/a.gif"); CHECK(g_samples == 1 && g_nomem[1] == 1 && g_nomem[0] == 0);
  reset(); g_samples = g_nomem[0] = g_nomem[1] = 0; showAlbumItem("/a.jpg"); CHECK(g_samples == 1 && g_nomem[0] == 0 && g_nomem[1] == 0);  // com memória: nada contado
  reset(); g_samples = g_nomem[0] = g_nomem[1] = 0; g_open = false; showAlbumItem("/b.jpg"); CHECK(g_nomem[0] == 0);  // arquivo ruim não é falta de memória
  reset(); g_samples = 0; validJpg("/a.jpg"); CHECK(g_samples == 1);
  // ---- OOM transitório por quadro em albumLoop(): tenta 4 vezes e só desiste na 5a ----
  reset(); g_isGif = true; CHECK(showAlbumItem("/a.gif") && gif != nullptr && inAlbum);
  g_gifPlayR = -1; g_gifErr = GIF_ERROR_MEMORY;
  for (int i = 0; i < 4; i++) {
    albumLoop();
    CHECK(gif != nullptr && inAlbum && g_nomem[1] == 0 && lastErr.empty() && nextFrameAt == g_now + 200);
    g_now += 200;
  }
  albumLoop();
  CHECK(gif == nullptr && inAlbum && g_nomem[1] == 1 && lastErr == "Sem memória p/ GIF");
  reset(); g_isGif = true; g_packLoaded = true; g_recoverOnUnload = true; CHECK(showAlbumItem("/a.gif") && gif != nullptr && inAlbum);
  g_gifPlayR = -1; g_gifErr = GIF_ERROR_MEMORY; albumLoop(); CHECK(g_unloads == 1 && gif != nullptr && g_nomem[1] == 0 && nextFrameAt == g_now + 200);
  g_now += 200; albumLoop(); CHECK(gif != nullptr && g_nomem[1] == 0 && lastErr.empty());  // a repetição com o pacote fora funcionou
  reset(); g_isGif = true; CHECK(showAlbumItem("/a.gif") && gif != nullptr && inAlbum);
  g_gifPlayR = -1; g_gifErr = GIF_DECODE_ERROR; albumLoop();
  CHECK(gif == nullptr && !inAlbum && g_nomem[1] == 0 && lastErr.empty());
  // ---- conferência do GIF: uma vez por boot para o que está no álbum, com a tela anterior ainda no lugar ----
  reset(); g_isGif = true; g_gifPlayR = 1; album.v.assign(40, "/image/x.gif"); album.v[39] = "/image/b.gif"; gifOkForget();
  g_gifChecks = 0; g_black = false; CHECK(showAlbumItem("/image/b.gif") && g_gifChecks == 1 && !g_blackAtCheck);
  CHECK(showAlbumItem("/image/b.gif") && g_gifChecks == 1);                     // já conferido (posição 39: segunda palavra de bits)
  CHECK(showAlbumItem("/image/x.gif") && g_gifChecks == 2);                     // outro arquivo confere
  CHECK(showAlbumItem("/gif/fora.gif") && showAlbumItem("/gif/fora.gif") && g_gifChecks == 4);  // fora da lista: sempre
  gifOkForget(); g_gifValid = false; CHECK(!showAlbumItem("/image/b.gif") && !showAlbumItem("/image/b.gif") && g_gifChecks == 6);  // trocado por um ruim: recusado, e o recusado nunca é lembrado
  g_gifValid = true;
  puts("jpg_nomem: ok"); return 0;
}
`);
