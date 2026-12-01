// Gera quadros RGB565 de um miniapp a partir dos estados usados nos testes e na documentacao.
#include <ArduinoJson.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include "../smalltv-pomodoro/ui_kit.h"
#include "../smalltv-pomodoro/facepack.h"
#include "../smalltv-pomodoro/appdata.h"

class Tela : public Adafruit_GFX {
 public:
  uint16_t px[240 * 240];
  Tela() : Adafruit_GFX(240, 240) { memset(px, 0, sizeof px); }
  void drawPixel(int16_t x, int16_t y, uint16_t cor) override { if (x >= 0 && y >= 0 && x < 240 && y < 240) px[y * 240 + x] = cor; }
};

// Capa sintetica para "$live": versao pura (capaLimpa) e versao com desfoque sutil de baixo para cima + vinheta no topo (capaVidro).
static bool capaComVidro = false;

static bool desenharCapaDemo(const char *arq, int x0, int y0) {
  if (strcmp(arq, "$live") != 0) return false;
  static uint16_t capaLimpa[240 * 240], capaVidro[240 * 240];
  static uint8_t rgb[240 * 240 * 3];
  static bool pronta = false;
  if (!pronta) {
    for (int y = 0; y < 240; y++) {
      for (int x = 0; x < 240; x++) {
        float fx = x / 240.0f, fy = y / 240.0f;
        float dx = (x - 120.0f) / 72.0f, dy = (y - 98.0f) / 72.0f, r2 = dx * dx + dy * dy;
        float rf = 34 + 135 * (1.0f - fy) + 45 * fx;
        float gf = 26 + 52 * sinf(fx * 3.14f) + 84 * (1.0f - fabsf(fy - 0.55f));
        float bf = 72 + 128 * fy + 40 * (1.0f - fx);
        if (r2 < 1.0f) {
          float s = 1.0f - r2;
          rf += 110 * s;
          gf += 68 * s * (1.0f - dy * 0.3f);
          bf += 18 * s;
        }
        int r = rf < 0 ? 0 : rf > 255 ? 255 : (int)rf;
        int g = gf < 0 ? 0 : gf > 255 ? 255 : (int)gf;
        int b = bf < 0 ? 0 : bf > 255 ? 255 : (int)bf;
        int o = (y * 240 + x) * 3;
        rgb[o] = (uint8_t)r; rgb[o + 1] = (uint8_t)g; rgb[o + 2] = (uint8_t)b;
        uint16_t c = uiRgb((uint8_t)r, (uint8_t)g, (uint8_t)b);
        capaLimpa[y * 240 + x] = c;
        capaVidro[y * 240 + x] = c;
      }
    }
    for (int y = 0; y < 42; y++) {
      float t = 1.0f - (y / 41.0f);
      float aTop = (115.0f / 255.0f) * powf(t, 1.7f);
      for (int x = 0; x < 240; x++) {
        int o = (y * 240 + x) * 3;
        float r = rgb[o] * (1.0f - aTop) + 6.0f * aTop;
        float g = rgb[o + 1] * (1.0f - aTop) + 8.0f * aTop;
        float b = rgb[o + 2] * (1.0f - aTop) + 14.0f * aTop;
        capaVidro[y * 240 + x] = uiRgb((uint8_t)r, (uint8_t)g, (uint8_t)b);
      }
    }
    for (int y = 148; y < 240; y++) {
      float t = (y - 148) / 91.0f;
      float aBlur = powf(t, 1.15f) * 1.15f;
      if (aBlur > 1.0f) aBlur = 1.0f;
      float aDark = (205.0f / 255.0f) * powf(t, 1.45f);
      for (int x = 0; x < 240; x++) {
        int sr = 0, sg = 0, sb = 0, cnt = 0;
        for (int dy = -8; dy <= 8; dy += 2) {
          int yy = y + dy < 0 ? 0 : y + dy > 239 ? 239 : y + dy;
          for (int dx = -8; dx <= 8; dx += 2) {
            int xx = x + dx < 0 ? 0 : x + dx > 239 ? 239 : x + dx;
            int o = (yy * 240 + xx) * 3;
            sr += rgb[o]; sg += rgb[o + 1]; sb += rgb[o + 2]; cnt++;
          }
        }
        int o = (y * 240 + x) * 3;
        float br = sr / (float)cnt, bg = sg / (float)cnt, bb = sb / (float)cnt;
        float mr = rgb[o] * (1.0f - aBlur) + br * aBlur;
        float mg = rgb[o + 1] * (1.0f - aBlur) + bg * aBlur;
        float mb = rgb[o + 2] * (1.0f - aBlur) + bb * aBlur;
        float r = mr * (1.0f - aDark) + 6.0f * aDark;
        float g = mg * (1.0f - aDark) + 8.0f * aDark;
        float b = mb * (1.0f - aDark) + 14.0f * aDark;
        capaVidro[y * 240 + x] = uiRgb((uint8_t)r, (uint8_t)g, (uint8_t)b);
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

int main(int argc, char **argv) {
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
