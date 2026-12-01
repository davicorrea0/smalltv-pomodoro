// Teste do pacote pc-tomate (sim/apps-seeds/pc-tomate.json) com os 9 estados do PC + sem dados,
// animacao dos sprites, expiracao do TTL, 3 idiomas, e convivencia no armazem (32 de 36 campos no pior caso).
// Uso: pc_tomate_test [pacote pc-tomate.json]
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <string>
#include <vector>
#include <ArduinoJson.h>
#include "../smalltv-pomodoro/ui_kit.h"
#include "../smalltv-pomodoro/facepack.h"
#include "../smalltv-pomodoro/appdata.h"

static int falhas = 0;
#define CHECK(c, ...) do { if (!(c)) { falhas++; printf("FALHA %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

class Tela : public Adafruit_GFX {
 public:
  uint16_t px[240 * 240];
  Tela() : Adafruit_GFX(240, 240) { memset(px, 0, sizeof px); }
  void drawPixel(int16_t x, int16_t y, uint16_t c) override {
    if (x >= 0 && y >= 0 && x < 240 && y < 240) px[y * 240 + x] = c;
  }
};

static uint32_t hash(const uint16_t *p) { uint32_t h = 2166136261u; for (int i = 0; i < 240 * 240; i++) h = (h ^ p[i]) * 16777619u; return h; }
static const char *put(const char *s, uint32_t now) { return appDataPut(s, strlen(s), now); }

static bool lerTexto(const char *arq, std::string &out) {
  FILE *f = fopen(arq, "rb");
  if (!f) { printf("pc_tomate_test: sem %s\n", arq); return false; }
  char b[4096];
  for (size_t k; (k = fread(b, 1, sizeof b, f));) out.append(b, k);
  fclose(f);
  return true;
}

static bool carregar(const char *arq) {
  std::string s;
  if (!lerTexto(arq, s)) return false;
  std::vector<char> buf(s.begin(), s.end());
  buf.push_back(0);
  char err[96] = "";
  if (!facePackLoad(buf.data(), s.size(), err, sizeof err)) { printf("pc_tomate_test: pacote recusado: %s\n", err); return false; }
  char campos[96];
  facePackFields(campos, sizeof campos);
  std::vector<std::string> v;
  for (const char *p = campos; *p;) { const char *e = strchr(p, ','); v.push_back(e ? std::string(p, e - p) : std::string(p)); p += e ? (e - p) + 1 : strlen(p); }
  std::sort(v.begin(), v.end());
  std::string r;
  for (const std::string &x : v) r += (r.empty() ? "" : ",") + x;
  CHECK(r == "pc_pct,pc_st,pc_sub,pc_tit", "campos lidos '%s', esperado pc_pct,pc_st,pc_sub,pc_tit", campos);
  return true;
}

static UiState estado() {
  UiState st;
  memset(&st, 0, sizeof st);
  st.theme = THEME_PACK;
  st.timeOk = true;
  st.now.tm_hour = 14; st.now.tm_min = 37; st.now.tm_sec = 9; st.now.tm_mday = 16; st.now.tm_mon = 10; st.now.tm_wday = 1; st.now.tm_year = 126;
  st.accent = 0xFFFF; st.city = "Cidade"; st.ip = "10.0.0.1";
  return st;
}

static bool lerCorpos(const char *arq, std::vector<std::string> &corpos) {
  std::string texto;
  if (!lerTexto(arq, texto)) return false;
  JsonDocument doc;
  DeserializationError erro = deserializeJson(doc, texto);
  if (erro) { printf("pc_tomate_test: estados invalidos em %s: %s\n", arq, erro.c_str()); return false; }
  for (JsonObject est : doc["estados"].as<JsonArray>()) {
    JsonArray envios = est["envios"].as<JsonArray>();
    std::string corpo;
    if (!envios.isNull() && envios.size()) serializeJson(envios[0], corpo);
    corpos.push_back(corpo);
  }
  return corpos.size() == 10;
}

int main(int argc, char **argv) {
  const char *arq = argc > 1 ? argv[1] : "apps-seeds/pc-tomate.json";
  std::vector<std::string> corpos;
  if (!lerCorpos("miniapps-estados/pc-tomate.json", corpos)) return 1;
  Tela *tela = new Tela();
  uiBegin(tela);
  if (!carregar(arq)) return 1;

  appDataClear();
  UiState st = estado();
  st.ms = 0xFFFF0000u;  // perto da volta do millis()
  uiSetLang(0);
  facePackRender(st, true);
  const uint32_t semDados = hash(tela->px);

  std::vector<uint32_t> hashes;
  hashes.push_back(semDados);

  for (size_t idx = 1; idx < corpos.size(); idx++) {
    const char *e = put(corpos[idx].c_str(), st.ms);
    CHECK(!e, "estado %zu recusado: %s", idx, e ? e : "");
    st.ms += 200;
    appDataExpire(st.ms);
    facePackRender(st, false);
    uint32_t inc = hash(tela->px);
    facePackRender(st, true);
    uint32_t cheio = hash(tela->px);
    CHECK(inc == cheio, "estado %zu: incremental != quadro cheio", idx);
    for (size_t prev = 0; prev < hashes.size(); prev++)
      CHECK(hashes[prev] != cheio, "estado %zu produziu quadro igual ao estado %zu", idx, prev);
    hashes.push_back(cheio);

    // avanca quadros de animacao dos sprites
    for (int f = 0; f < 2; f++) {
      st.ms += 350;
      appDataExpire(st.ms);
      facePackRender(st, false);
      uint32_t incAnim = hash(tela->px);
      facePackRender(st, true);
      CHECK(incAnim == hash(tela->px), "estado %zu anim %d: incremental != quadro cheio", idx, f);
    }
  }

  // expira apos ttl (120 s) -> volta exatamente para semDados
  st.ms += 121000;
  appDataExpire(st.ms);
  facePackRender(st, false);
  uint32_t expInc = hash(tela->px);
  facePackRender(st, true);
  uint32_t expCheio = hash(tela->px);
  CHECK(expInc == expCheio && expCheio == semDados, "expirado deveria voltar ao estado sem dados");

  // idiomas (pt/en/es) e timeOk = false
  for (int lang = 0; lang < 3; lang++) {
    uiSetLang(lang);
    st.timeOk = lang != 1;
    put(corpos[2].c_str(), st.ms);
    st.ms += 50;
    appDataExpire(st.ms);
    facePackRender(st, false);
    uint32_t inc = hash(tela->px);
    facePackRender(st, true);
    CHECK(inc == hash(tela->px), "idioma %d: incremental != quadro cheio", lang);
  }
  uiSetLang(0);
  facePackUnload();

  // convivencia no armazem de 36 campos: 4 exemplos (17) + tokensmall (8 de uso e ritmo) + pc-tomate (4) = 29; com o
  // alerta dos hooks (tk_ale) e o Antigravity (tk_a5, tk_a5r), o pior caso: 32 de 36
  appDataClear();
  st.ms = 10000;
  const char *vizinhos[] = {
    "miniapps-estados/casa-lavadora.json",
    "miniapps-estados/casa-luzes.json",
    "miniapps-estados/casa-tomadas.json",
    "miniapps-estados/musica-player.json",
    "miniapps-estados/tokensmall.json",
  };
  for (const char *v : vizinhos) {
    std::vector<std::string> c;
    std::string txt;
    CHECK(lerTexto(v, txt), "ler %s", v);
    JsonDocument d;
    CHECK(!deserializeJson(d, txt), "json %s", v);
    JsonArray est = d["estados"].as<JsonArray>();
    CHECK(est.size() > 1, "sem estado 1 em %s", v);
    std::string body;
    serializeJson(est[1]["envios"][0], body);
    const char *e = put(body.c_str(), st.ms);
    CHECK(!e, "vizinho %s recusado: %s", v, e ? e : "");
  }
  const char *ePc = put(corpos[2].c_str(), st.ms);
  CHECK(!ePc, "pc-tomate nao coube com vizinhos (esperado 29 de 36): %s", ePc ? ePc : "");
  CHECK(!put("{\"ttl\":120,\"values\":{\"tk_ale\":\"0\",\"tk_a5\":\"40\",\"tk_a5r\":\"2h\"}}", st.ms), "alerta e Antigravity: 32 de 36");
  CHECK(!put("{\"ttl\":120,\"values\":{\"x1\":1,\"x2\":2,\"x3\":3,\"x4\":4}}", st.ms), "4 campos extras fecham 36");
  CHECK(put("{\"ttl\":120,\"values\":{\"x5\":5}}", st.ms), "37o campo deveria ser recusado");

  delete tela;
  if (falhas) { printf("pc_tomate_test: %d falha(s)\n", falhas); return 1; }
  printf("pc_tomate_test: ok\n");
  return 0;
}
