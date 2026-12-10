// Gera quadros RGB565 de um miniapp a partir dos estados usados nos testes e na documentacao.
// "previa_miniapp -" le o pedido do stdin e devolve os quadros no stdout, sem tocar em arquivos (usado por tools/pomo-desk-mcp).
#include <ArduinoJson.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
#include "../smalltv-pomodoro/ui_kit.h"
#include "../smalltv-pomodoro/facepack.h"
#include "../smalltv-pomodoro/appdata.h"
#include "custo_quadro.h"

class Tela : public Adafruit_GFX {
 public:
  uint16_t px[240 * 240];
  uint32_t fora = 0;  // pixels desenhados fora da tela
  long escritos = 0;  // pixels desenhados na tela, a medida de custo de sim/custo_miniapp.cpp
  Tela() : Adafruit_GFX(240, 240) { memset(px, 0, sizeof px); }
  void drawPixel(int16_t x, int16_t y, uint16_t cor) override { if (x >= 0 && y >= 0 && x < 240 && y < 240) { px[y * 240 + x] = cor; escritos++; } else fora++; }
};

static bool ler(const char *arq, std::string &texto) {
  FILE *f = fopen(arq, "rb");
  if (!f) return false;
  char bloco[4096];
  for (size_t n; (n = fread(bloco, 1, sizeof bloco, f));) texto.append(bloco, n);
  bool ok = !ferror(f);
  fclose(f);
  return ok;
}

static UiState estado() {
  UiState st;
  memset(&st, 0, sizeof st);
  st.theme = THEME_PACK; st.timeOk = true;
  st.now.tm_hour = 14; st.now.tm_min = 37; st.now.tm_sec = 9;
  st.now.tm_mday = 16; st.now.tm_mon = 10; st.now.tm_wday = 1; st.now.tm_year = 126;
  st.accent = 0xFFFF; st.city = "Cidade"; st.ip = "10.0.0.1";
  return st;
}

static uint32_t hashQuadro(const uint16_t *px) {
  uint32_t h = 2166136261u;
  for (int i = 0; i < 240 * 240; i++) h = (h ^ px[i]) * 16777619u;
  return h;
}

// stdin: {"pacote": "<texto do .json>", "estados": [{"envios": [...], "pacote"?, "hora"?, "minuto"?, "semClima"?, "ms"?, "custo"?}]}
// stdout: por estado, 3 inteiros de 4 bytes (pixels fora da tela, custo medio e pior em milesimos do desenho completo)
// + 240*240*2 bytes RGB565, tudo little-endian. "ms" avanca a animacao; "custo" mede 300 quadros de 100 ms.
// Recusa do firmware sai no stderr, com codigo 2.
static int pelaEntrada() {
#ifdef _WIN32
  _setmode(_fileno(stdin), _O_BINARY);
  _setmode(_fileno(stdout), _O_BINARY);
#endif
  std::string pedido;
  char bloco[4096];
  for (size_t n; (n = fread(bloco, 1, sizeof bloco, stdin));) {
    pedido.append(bloco, n);
    if (pedido.size() > 4u * 1024 * 1024) { fprintf(stderr, "pedido grande demais"); return 1; }
  }
  JsonDocument doc;
  if (deserializeJson(doc, pedido)) { fprintf(stderr, "pedido JSON invalido"); return 1; }
  static Tela tela;
  uiBegin(&tela); uiSetLang(0);
  for (JsonObject item : doc["estados"].as<JsonArray>()) {
    const char *pacote = item["pacote"] | (doc["pacote"] | "");
    size_t n = strlen(pacote);
    if (n > 24576) { fprintf(stderr, "pacote acima de 24576 bytes"); return 2; }
    std::vector<char> buffer(pacote, pacote + n); buffer.push_back(0);
    char erro[128] = "";
    if (!facePackLoad(buffer.data(), n, erro, sizeof erro)) { fprintf(stderr, "%s", erro); return 2; }
    UiState st = estado(); st.ms = 1000u + (item["ms"] | 0u);
    st.now.tm_hour = item["hora"] | 14; st.now.tm_min = item["minuto"] | 37;
    st.today = 3; st.dailyGoal = 8; st.streak = 5; st.best = 12;
    if (!(item["semClima"] | false)) {
      st.weatherOn = true; st.wx.ok = true; st.wx.t = 23; st.wx.tmin = 14; st.wx.tmax = 27; st.wx.hum = 44; st.wx.code = 2;
      st.wx.day = st.now.tm_hour >= 6 && st.now.tm_hour < 18;
    }
    appDataClear();
    for (JsonObject envio : item["envios"].as<JsonArray>()) {
      std::string corpo; serializeJson(envio, corpo);
      const char *e = appDataPut(corpo.c_str(), corpo.size(), st.ms);
      if (e) { fprintf(stderr, "envio recusado: %s", e); return 2; }
    }
    appDataExpire(st.ms);
    memset(tela.px, 0, sizeof tela.px); tela.fora = 0;
    facePackRender(st, true);
    static unsigned char quadro[240 * 240 * 2];
    for (int i = 0; i < 240 * 240; i++) { quadro[i * 2] = tela.px[i] & 255; quadro[i * 2 + 1] = tela.px[i] >> 8; }
    uint32_t numeros[3] = {tela.fora, 0, 0};
    if (item["custo"] | false) {
      Custo c = medirCusto(tela, st);
      numeros[1] = (uint32_t)(c.medio * 1000 + 0.5);
      numeros[2] = (uint32_t)(c.pior * 1000 + 0.5);
    }
    unsigned char cab[12];
    for (int i = 0; i < 12; i++) cab[i] = numeros[i / 4] >> (i % 4 * 8);
    if (fwrite(cab, 1, 12, stdout) != 12 || fwrite(quadro, 1, sizeof quadro, stdout) != sizeof quadro) return 1;
    facePackUnload();
  }
  return 0;
}

int main(int argc, char **argv) {
  if (argc == 2 && !strcmp(argv[1], "-")) return pelaEntrada();
  if (argc != 4) { fprintf(stderr, "Uso: previa_miniapp <pacote.json> <estados.json> <pasta de saida>\n"); return 1; }
  std::string pacote, estados;
  if (!ler(argv[1], pacote)) { fprintf(stderr, "Erro: nao foi possivel ler %s\n", argv[1]); return 1; }
  if (!ler(argv[2], estados)) { fprintf(stderr, "Erro: nao foi possivel ler %s\n", argv[2]); return 1; }
  JsonDocument pacoteDoc, estadosDoc;
  DeserializationError erroJson = deserializeJson(pacoteDoc, pacote);
  if (erroJson) { fprintf(stderr, "Erro: pacote JSON invalido: %s\n", erroJson.c_str()); return 1; }
  erroJson = deserializeJson(estadosDoc, estados);
  if (erroJson) { fprintf(stderr, "Erro: estados JSON invalidos: %s\n", erroJson.c_str()); return 1; }
  const char *id = pacoteDoc["id"] | "";
  JsonArray lista = estadosDoc["estados"].as<JsonArray>();
  if (!*id || lista.isNull() || lista.size() == 0) { fprintf(stderr, "Erro: pacote sem id ou arquivo de estados vazio\n"); return 1; }
  Tela tela;
  uiBegin(&tela); uiSetLang(0);
  std::vector<char> buffer(pacote.begin(), pacote.end()); buffer.push_back(0);
  char erro[128] = "";
  if (!facePackLoad(buffer.data(), pacote.size(), erro, sizeof erro)) { fprintf(stderr, "Erro: pacote recusado: %s\n", erro); return 1; }
  UiState st = estado(); st.ms = 1000;
  std::vector<uint32_t> hashes;
  int indice = 0;
  for (JsonObject item : lista) {
    appDataClear();
    for (JsonObject envio : item["envios"].as<JsonArray>()) {
      std::string corpo; serializeJson(envio, corpo);
      const char *e = appDataPut(corpo.c_str(), corpo.size(), st.ms);
      if (e) { fprintf(stderr, "Erro: estado %d, envio recusado: %s\n", indice, e); facePackUnload(); return 1; }
    }
    appDataExpire(st.ms); facePackRender(st, true);
    uint32_t h = hashQuadro(tela.px);
    for (size_t anterior = 0; anterior < hashes.size(); anterior++) if (hashes[anterior] == h) {
      fprintf(stderr, "Erro: estados %zu e %d geraram quadros identicos\n", anterior, indice); facePackUnload(); return 1;
    }
    hashes.push_back(h);
    std::string destino = std::string(argv[3]) + "/" + id + "-" + std::to_string(indice) + ".raw";
    FILE *f = fopen(destino.c_str(), "wb");
    if (!f) { fprintf(stderr, "Erro: nao foi possivel criar %s\n", destino.c_str()); facePackUnload(); return 1; }
    for (uint16_t px : tela.px) { unsigned char bytes[2] = {(unsigned char)(px & 255), (unsigned char)(px >> 8)}; if (fwrite(bytes, 1, 2, f) != 2) { fclose(f); fprintf(stderr, "Erro ao gravar %s\n", destino.c_str()); facePackUnload(); return 1; } }
    fclose(f); indice++;
  }
  facePackUnload();
  printf("previa_miniapp: %s, %d estado(s)\n", id, indice);
  return 0;
}
