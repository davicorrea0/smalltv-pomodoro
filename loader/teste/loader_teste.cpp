// Banco de testes do loader no PC: compila o src/loader.cpp de verdade contra o núcleo de mentira (stub/fake.h),
// Copyright (c) 2026 Davi Mattos (davicorrea0). GPL-3.0, a licença do repositório.
// com um ST7789 emulado que guarda o quadro. Confere o envio e grava as telas em .ppm (teste/teste.sh as junta).
//   g++ -std=c++17 -DLOADER_BUILD -Iteste/stub teste/loader_teste.cpp -o loader_teste && ./loader_teste firmware.bin saida/
// Não substitui o teste no relógio.
#include "fake.h"
#include "../src/loader.cpp"
#include <cstdlib>

uint16_t fb[240 * 240];
FakeSpi SPI;
FakeSerial Serial;
FakeWiFi WiFi;
FakeEsp ESP;
FakeUpdate Update;
int ebootClears = 0, restarts = 0;
void FakeEsp::restart() { restarts++; }

uint32_t crc32(const void *data, size_t length, uint32_t crc) {  // o mesmo do núcleo 3.1.2 (crc32.cpp)
  const uint8_t *p = (const uint8_t *)data;
  while (length--) {
    uint8_t c = *p++;
    for (uint32_t i = 0x80; i > 0; i >>= 1) {
      bool bit = crc & 0x80000000;
      if (c & i) bit = !bit;
      crc <<= 1;
      if (bit) crc ^= 0x04c11db7;
    }
  }
  return crc;
}

// ---- ST7789: CASET, RASET e RAMWR; o resto é ignorado ----
static int dc = 1, cmd = 0, argn = 0, x0, x1, y0, y1, cx, cy, half = -1;
static uint8_t args[4];
void fakePin(int pin, int v) { if (pin == TFT_DC) dc = v; }
void fakeSpi(uint8_t b) {
  if (!dc) { cmd = b; argn = 0; half = -1; if (cmd == 0x2C) { cx = x0; cy = y0; } return; }
  if (cmd == 0x2A || cmd == 0x2B) {
    if (argn < 4) args[argn++] = b;
    if (argn == 4) {
      int a = args[0] << 8 | args[1], z = args[2] << 8 | args[3];
      if (cmd == 0x2A) { x0 = a; x1 = z; } else { y0 = a; y1 = z; }
    }
  } else if (cmd == 0x2C) {
    if (half < 0) { half = b; return; }
    uint16_t c = half << 8 | b;
    half = -1;
    if (cx < 240 && cy < 240) fb[cy * 240 + cx] = c;
    if (++cx > x1) { cx = x0; cy++; }
  }
}

static void shot(const char *dir, const char *name) {
  char path[512];
  snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
  FILE *f = fopen(path, "wb");
  fprintf(f, "P6 240 240 255\n");
  for (int i = 0; i < 240 * 240; i++) {
    uint16_t c = fb[i];
    uint8_t rgb[3] = {uint8_t((c >> 11) * 255 / 31), uint8_t(((c >> 5) & 63) * 255 / 63), uint8_t((c & 31) * 255 / 31)};
    fwrite(rgb, 1, 3, f);
  }
  fclose(f);
}

static int falhas = 0;
static void conf(bool ok, const char *o) {
  printf("%s %s\n", ok ? "ok   " : "FALHA", o);
  if (!ok) falhas++;
}

// Um envio pelo /update, em pedaços de 2 KB. stopAt: tira a tela quando a barra passa dessa %; cut: aborta ali.
static void envio(const std::vector<uint8_t> &img, const char *lang, const char *dir = nullptr, const char *nome = nullptr,
                  int stopAt = -1, long cut = -1) {
  auto *r = server.find("/update", HTTP_POST);
  server.lang = lang;
  HTTPUpload &u = server.up;
  u = HTTPUpload{};
  u.filename = "firmware.bin";
  u.contentLength = img.size() + 300;  // o multipart tem um pouco mais que o arquivo
  u.status = UPLOAD_FILE_START;
  r->up();
  bool tirada = false;
  for (size_t o = 0; o < img.size(); o += 2048) {
    if (cut >= 0 && (long)o >= cut) { u.status = UPLOAD_FILE_ABORTED; r->up(); return; }
    u.currentSize = img.size() - o < 2048 ? img.size() - o : 2048;
    memcpy(u.buf, img.data() + o, u.currentSize);
    u.status = UPLOAD_FILE_WRITE;
    r->up();
    u.totalSize += u.currentSize;
    if (dir && stopAt >= 0 && !tirada && u.totalSize * 100 / u.contentLength >= (size_t)stopAt) { shot(dir, nome); tirada = true; }
  }
  u.status = UPLOAD_FILE_END;
  r->up();
  r->fn();
}

int main(int argc, char **argv) {
  if (argc < 3) { fprintf(stderr, "uso: loader_teste firmware.bin pasta\n"); return 2; }
  FILE *f = fopen(argv[1], "rb");
  if (!f) { perror(argv[1]); return 2; }
  std::vector<uint8_t> bin;
  for (int c; (c = fgetc(f)) != EOF;) bin.push_back(c);
  fclose(f);
  const char *dir = argv[2];

  setup();
  shot(dir, "1_inicio_en");
  conf(server.find("/", HTTP_GET) && server.find("/update", HTTP_GET), "/ e /update abrem a página");
  server.lang = "pt-BR,pt;q=0.9";
  server.find("/", HTTP_GET)->fn();
  shot(dir, "1_inicio_pt");
  conf(server.body.find("SmallTV Loader") != std::string::npos, "página servida");

  // arquivo bom: agenda a troca e reinicia
  envio(bin, "pt-BR", dir, "2_envio_pt", 40);
  shot(dir, "3_reiniciando_pt");
  conf(Update.scheduled && restarts == 1, "firmware válido agendado e reinício pedido");

  struct Caso { const char *nome; std::vector<uint8_t> img; long cut; };
  std::vector<Caso> casos;
  auto gz = bin; gz[0] = 0x1F; gz[1] = 0x8B;
  casos.push_back({"bin.gz recusado", gz, -1});
  auto curto = bin; curto.resize(bin.size() - 1000);
  casos.push_back({"arquivo cortado recusado", curto, -1});
  auto bit = bin; bit[bin.size() / 2] ^= 0x10;
  casos.push_back({"bit trocado recusado", bit, -1});
  auto extra = bin; extra.push_back(0);
  casos.push_back({"byte a mais recusado", extra, -1});
  auto esp32 = bin; esp32[6] = 0x08;  // ponto de entrada fora de 0x4010xxxx
  casos.push_back({"imagem de outro chip recusada", esp32, -1});
  auto magia = bin; magia[0] = 0x00;
  casos.push_back({"sem 0xE9 recusado", magia, -1});
  casos.push_back({"envio interrompido no meio", bin, (long)bin.size() / 2});
  bool primeira = true;
  for (auto &c : casos) {
    Update = FakeUpdate{};
    int r0 = restarts, e0 = ebootClears;
    envio(c.img, primeira ? "es" : "en", nullptr, nullptr, -1, c.cut);
    if (c.cut >= 0) server.find("/update", HTTP_POST)->fn();  // o servidor responde mesmo assim
    bool ok = !Update.scheduled && restarts == r0 && server.body.find("Update error") != std::string::npos;
    bool limpou = Update.begins == 0 || ebootClears > e0;
    conf(ok && limpou, c.nome);
    if (primeira) { shot(dir, "4_falha_es"); primeira = false; }
  }
  // depois de uma falha, nova tentativa funciona sem desligar
  Update = FakeUpdate{};
  envio(bin, "de", dir, "2_envio_de", 70);
  conf(Update.scheduled && restarts == 2, "nova tentativa funciona depois da falha");
  shot(dir, "3_reiniciando_de");
  printf("%s\n", falhas ? "loader_teste: FALHOU" : "loader_teste: ok");
  return falhas != 0;
}
