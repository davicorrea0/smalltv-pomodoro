// Renderizador WebAssembly (wasm32-wasi reactor) do SmallTV PomoDesk para Cloudflare Workers.
// Compila exatamente os mesmos arquivos C++ do firmware que sim/previa_miniapp.cpp,
// trocando stdin/stdout por buffers em memoria linear (zero arquivos e zero stdio).
#include <ArduinoJson.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include "ui_kit.h"
#include "facepack.h"
#include "appdata.h"
#include "custo_quadro.h"

#define WASM_EXPORT(name) __attribute__((export_name(name)))

class Tela : public Adafruit_GFX {
 public:
  uint16_t px[240 * 240];
  uint32_t fora = 0;
  long escritos = 0;
  Tela() : Adafruit_GFX(240, 240) { memset(px, 0, sizeof px); }
  void drawPixel(int16_t x, int16_t y, uint16_t cor) override {
    if (x >= 0 && y >= 0 && x < 240 && y < 240) {
      px[y * 240 + x] = cor;
      escritos++;
    } else {
      fora++;
    }
  }
};

static UiState estadoBase() {
  UiState st;
  memset(&st, 0, sizeof st);
  st.theme = THEME_PACK;
  st.timeOk = true;
  st.now.tm_hour = 14;
  st.now.tm_min = 37;
  st.now.tm_sec = 9;
  st.now.tm_mday = 16;
  st.now.tm_mon = 10;
  st.now.tm_wday = 1;
  st.now.tm_year = 126;
  st.accent = 0xFFFF;
  st.city = "Cidade";
  st.ip = "10.0.0.1";
  return st;
}

static constexpr uint32_t kInCap = 256u * 1024u;
static constexpr size_t kMaxStates = 40;
static uint8_t gIn[kInCap + 1];
static char gErr[256];
static uint32_t gErrLen = 0;
static std::vector<uint8_t> gOut;
static Tela gTela;

static void setErr(const char *msg) {
  if (!msg) msg = "";
  size_t n = strlen(msg);
  if (n >= sizeof gErr) n = sizeof gErr - 1;
  memcpy(gErr, msg, n);
  gErr[n] = 0;
  gErrLen = (uint32_t)n;
}

static void appendU32LE(std::vector<uint8_t> &buf, uint32_t v) {
  buf.push_back((uint8_t)(v & 0xff));
  buf.push_back((uint8_t)((v >> 8) & 0xff));
  buf.push_back((uint8_t)((v >> 16) & 0xff));
  buf.push_back((uint8_t)((v >> 24) & 0xff));
}

extern "C" {

WASM_EXPORT("previa_in_ptr")
uint32_t previa_in_ptr() {
  return (uint32_t)(uintptr_t)gIn;
}

WASM_EXPORT("previa_in_cap")
uint32_t previa_in_cap() {
  return kInCap;
}

WASM_EXPORT("previa_out_ptr")
uint32_t previa_out_ptr() {
  return gOut.empty() ? 0u : (uint32_t)(uintptr_t)gOut.data();
}

WASM_EXPORT("previa_out_len")
uint32_t previa_out_len() {
  return (uint32_t)gOut.size();
}

WASM_EXPORT("previa_err_ptr")
uint32_t previa_err_ptr() {
  return (uint32_t)(uintptr_t)gErr;
}

WASM_EXPORT("previa_err_len")
uint32_t previa_err_len() {
  return gErrLen;
}

// Retorno: 0 = ok, 1 = pedido invalido, 2 = pacote/envio recusado pelo firmware.
WASM_EXPORT("previa_run")
int32_t previa_run(uint32_t inLen) {
  gErrLen = 0;
  gErr[0] = 0;
  gOut.clear();

  if (inLen > kInCap) {
    setErr("pedido grande demais");
    return 1;
  }
  gIn[inLen] = 0;

  JsonDocument doc;
  if (deserializeJson(doc, (const char *)gIn, inLen)) {
    setErr("pedido JSON invalido");
    return 1;
  }

  JsonArray estados = doc["estados"].as<JsonArray>();
  if (estados.isNull()) {
    setErr("pedido sem estados");
    return 1;
  }
  if (estados.size() > kMaxStates) {
    setErr("muitos estados no pedido");
    return 1;
  }

  gOut.reserve(estados.size() * (12u + 240u * 240u * 2u));
  uiBegin(&gTela);
  uiSetLang(0);

  for (JsonObject item : estados) {
    const char *pacote = item["pacote"] | (doc["pacote"] | "");
    size_t n = strlen(pacote);
    if (n > 24576) {
      setErr("pacote acima de 24576 bytes");
      return 2;
    }
    std::vector<char> buffer(pacote, pacote + n);
    buffer.push_back(0);
    char erro[128] = "";
    if (!facePackLoad(buffer.data(), n, erro, sizeof erro)) {
      setErr(erro);
      return 2;
    }

    UiState st = estadoBase();
    st.ms = 1000u + (item["ms"] | 0u);
    st.now.tm_hour = item["hora"] | 14;
    st.now.tm_min = item["minuto"] | 37;
    st.today = 3;
    st.dailyGoal = 8;
    st.streak = 5;
    st.best = 12;
    if (!(item["semClima"] | false)) {
      st.weatherOn = true;
      st.wx.ok = true;
      st.wx.t = 23;
      st.wx.tmin = 14;
      st.wx.tmax = 27;
      st.wx.hum = 44;
      st.wx.code = 2;
      st.wx.day = st.now.tm_hour >= 6 && st.now.tm_hour < 18;
    }

    appDataClear();
    for (JsonObject envio : item["envios"].as<JsonArray>()) {
      std::string corpo;
      serializeJson(envio, corpo);
      const char *e = appDataPut(corpo.c_str(), corpo.size(), st.ms);
      if (e) {
        snprintf(gErr, sizeof gErr, "envio recusado: %s", e);
        gErrLen = (uint32_t)strlen(gErr);
        facePackUnload();
        return 2;
      }
    }
    appDataExpire(st.ms);

    memset(gTela.px, 0, sizeof gTela.px);
    gTela.fora = 0;
    gTela.escritos = 0;
    facePackRender(st, true);

    uint32_t numeros[3] = {gTela.fora, 0, 0};
    if (item["custo"] | false) {
      Custo c = medirCusto(gTela, st);
      numeros[1] = (uint32_t)(c.medio * 1000 + 0.5);
      numeros[2] = (uint32_t)(c.pior * 1000 + 0.5);
    }

    appendU32LE(gOut, numeros[0]);
    appendU32LE(gOut, numeros[1]);
    appendU32LE(gOut, numeros[2]);
    for (int i = 0; i < 240 * 240; i++) {
      gOut.push_back((uint8_t)(gTela.px[i] & 255));
      gOut.push_back((uint8_t)(gTela.px[i] >> 8));
    }
    facePackUnload();
  }

  return 0;
}

}
