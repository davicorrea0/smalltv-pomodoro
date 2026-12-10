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

// Capa sintetica para "$live": versao pura (capaLimpa) e versao com desfoque sutil de baixo para cima + vinheta no topo
// (capaVidro). So aritmetica inteira: com float (powf, sinf) o PNG saia diferente no Windows e no Linux, e o --conferir
// das previas quebrava num dos dois.
static bool capaComVidro = false;

static int limita(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

static bool desenharCapaDemo(const char *arq, int x0, int y0) {
  if (strcmp(arq, "$live") != 0) return false;
  static uint16_t capaLimpa[240 * 240], capaVidro[240 * 240];
  static uint8_t rgb[240 * 240 * 3];
  static bool pronta = false;
  if (!pronta) {
    for (int y = 0; y < 240; y++) {
      for (int x = 0; x < 240; x++) {
        // degrade diagonal (vermelho em cima, azul embaixo), uma lombada verde no meio e um sol claro em (120, 98)
        int r = 34 + 135 * (239 - y) / 239 + 45 * x / 239;
        int g = 26 + 52 * 4 * x * (239 - x) / (239 * 239) + 84 - 84 * (y > 132 ? y - 132 : 132 - y) / 240;
        int b = 72 + 128 * y / 239 + 40 * (239 - x) / 239;
        int dx = x - 120, dy = y - 98, d2 = dx * dx + dy * dy;
        if (d2 < 72 * 72) {
          int sol = 72 * 72 - d2;  // 0..5184
          r += 110 * sol / 5184;
          g += 68 * sol / 5184 * (1000 - dy * 1000 / 240) / 1000;
          b += 18 * sol / 5184;
        }
        r = limita(r); g = limita(g); b = limita(b);
        int o = (y * 240 + x) * 3;
        rgb[o] = (uint8_t)r; rgb[o + 1] = (uint8_t)g; rgb[o + 2] = (uint8_t)b;
        capaLimpa[y * 240 + x] = capaVidro[y * 240 + x] = uiRgb((uint8_t)r, (uint8_t)g, (uint8_t)b);
      }
    }
    // vinheta escura no topo (42 linhas): opacidade de 115/255 na borda caindo com o quadrado da distancia
    for (int y = 0; y < 42; y++) {
      int t = 41 - y, a = 115 * t * t / (41 * 41);  // 0..115 de 255
      for (int x = 0; x < 240; x++) {
        int o = (y * 240 + x) * 3;
        capaVidro[y * 240 + x] = uiRgb((uint8_t)((rgb[o] * (255 - a) + 6 * a) / 255), (uint8_t)((rgb[o + 1] * (255 - a) + 8 * a) / 255),
                                       (uint8_t)((rgb[o + 2] * (255 - a) + 14 * a) / 255));
      }
    }
    // de y = 148 para baixo: mistura com a media de uma janela 9 x 9 (passo 2) e escurece, cada vez mais forte
    for (int y = 148; y < 240; y++) {
      int t = y - 148;                                  // 0..91
      int aBlur = t * 256 * 115 / (91 * 100);           // ate 1,15 (de 256), cortado em 256
      if (aBlur > 256) aBlur = 256;
      int aDark = 205 * (t * t + t * 91) / (2 * 91 * 91);  // ate 205 de 255
      for (int x = 0; x < 240; x++) {
        int sr = 0, sg = 0, sb = 0, cnt = 0;
        for (int ddy = -8; ddy <= 8; ddy += 2) {
          int yy = y + ddy < 0 ? 0 : y + ddy > 239 ? 239 : y + ddy;
          for (int ddx = -8; ddx <= 8; ddx += 2) {
            int xx = x + ddx < 0 ? 0 : x + ddx > 239 ? 239 : x + ddx;
            int o = (yy * 240 + xx) * 3;
            sr += rgb[o]; sg += rgb[o + 1]; sb += rgb[o + 2]; cnt++;
          }
        }
        int o = (y * 240 + x) * 3;
        int mr = (rgb[o] * (256 - aBlur) + sr / cnt * aBlur) / 256;
        int mg = (rgb[o + 1] * (256 - aBlur) + sg / cnt * aBlur) / 256;
        int mb = (rgb[o + 2] * (256 - aBlur) + sb / cnt * aBlur) / 256;
        capaVidro[y * 240 + x] = uiRgb((uint8_t)((mr * (255 - aDark) + 6 * aDark) / 255), (uint8_t)((mg * (255 - aDark) + 8 * aDark) / 255),
                                       (uint8_t)((mb * (255 - aDark) + 14 * aDark) / 255));
      }
    }
    pronta = true;
  }
  blit((int16_t)x0, (int16_t)y0, capaComVidro ? capaVidro : capaLimpa, 240, 240);
  return true;
}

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
  capaComVidro = (strcmp(id, "musica-vidro") == 0);
  uiDrawImage = desenharCapaDemo;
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
  uiDrawImage = nullptr;
  printf("previa_miniapp: %s, %d estado(s)\n", id, indice);
  return 0;
}
