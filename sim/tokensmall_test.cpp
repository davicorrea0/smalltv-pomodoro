// Teste do pacote tokensmall (sim/apps-seeds/tokensmall.json) com os dados que o companheiro do PC empurra
// (miniapps/tokensmall), com ASan/UBSan (sim/testes.sh). Confere: o pacote carrega; sem dados, com os 4 limites,
// com uma janela que passa a "--" (o envio seguinte do companheiro) e vencido; a régua de ritmo da semana (posição do
// marcador em cada barra de 7 dias, acima e abaixo dela, e sumindo sem leitura); o alerta dos hooks (faixa no cartão do Claude, "0" e vazio = normal,
// o reenvio do laço não o apaga); em cada passo o redesenho incremental dá o mesmo quadro que o quadro cheio, nos 3 idiomas
// e sem hora.
// Uso: tokensmall_test <pacote tokensmall.json>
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
  Tela() : Adafruit_GFX(240, 240) {}
  void drawPixel(int16_t x, int16_t y, uint16_t c) override {
    if (x >= 0 && y >= 0 && x < 240 && y < 240) px[y * 240 + x] = c;
  }
};

static uint32_t hash(const uint16_t *p) { uint32_t h = 2166136261u; for (int i = 0; i < 240 * 240; i++) h = (h ^ p[i]) * 16777619u; return h; }
static const char *put(const char *s, uint32_t now) { return appDataPut(s, strlen(s), now); }

static bool carregar(const char *arq) {
  FILE *f = fopen(arq, "rb");
  if (!f) { printf("tokensmall_test: sem %s\n", arq); return false; }
  std::string s;
  char b[4096];
  for (size_t k; (k = fread(b, 1, sizeof b, f));) s.append(b, k);
  fclose(f);
  std::vector<char> buf(s.begin(), s.end());
  buf.push_back(0);
  char err[96] = "";
  if (!facePackLoad(buf.data(), s.size(), err, sizeof err)) { printf("tokensmall_test: pacote recusado: %s\n", err); return false; }
  // contrato congelado com o companheiro (miniapps/tokensmall): redesenhar a tela não pode mudar a lista de campos
  char campos[96];
  facePackFields(campos, sizeof campos);
  std::vector<std::string> v;
  for (const char *p = campos; *p;) { const char *e = strchr(p, ','); v.push_back(e ? std::string(p, e - p) : std::string(p)); p += e ? (e - p) + 1 : strlen(p); }
  std::sort(v.begin(), v.end());
  std::string r;
  for (const std::string &x : v) r += (r.empty() ? "" : ",") + x;
  const char *esperado = "tk_ale,tk_c5,tk_c5r,tk_c7,tk_c7p,tk_x5,tk_x5r,tk_x7,tk_x7p";
  CHECK(r == esperado, "campos lidos '%s', esperado %s (contrato com o companheiro e os hooks)", campos, esperado);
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

typedef std::vector<std::string> Envios;  // os envios de um estado, na ordem (os números do companheiro e, às vezes, o dos hooks)

// os estados de sim/miniapps-estados/tokensmall.json: os mesmos envios que o companheiro e os hooks fazem
static bool lerEstados(const char *arq, std::vector<Envios> &estados) {
  FILE *f = fopen(arq, "rb");
  if (!f) { printf("tokensmall_test: sem %s\n", arq); return false; }
  std::string texto; char bloco[4096];
  for (size_t n; (n = fread(bloco, 1, sizeof bloco, f));) texto.append(bloco, n);
  fclose(f);
  JsonDocument doc;
  DeserializationError erro = deserializeJson(doc, texto);
  if (erro) { printf("tokensmall_test: estados invalidos: %s\n", erro.c_str()); return false; }
  for (JsonObject estado : doc["estados"].as<JsonArray>()) {
    Envios e;
    for (JsonObject envio : estado["envios"].as<JsonArray>()) { std::string corpo; serializeJson(envio, corpo); e.push_back(corpo); }
    estados.push_back(e);
  }
  return estados.size() >= 10 && estados[1].size() == 1 && estados[2].size() == 1 && estados[3].size() == 1 && estados[7].size() == 2 && estados[8].size() == 2;
}

static std::string trocar(const std::string &corpo, const char *campo, const char *valor) {
  JsonDocument doc;
  if (deserializeJson(doc, corpo)) return std::string();
  doc["values"][campo] = valor;
  std::string alterado;
  serializeJson(doc, alterado);
  return alterado;
}

static void enviar(const Envios &envios, uint32_t ms, const char *quem) {
  for (const std::string &corpo : envios) {
    const char *e = put(corpo.c_str(), ms);
    CHECK(!e, "%s: envio recusado (%s): %s", quem, e ? e : "", corpo.c_str());
    CHECK(corpo.size() <= 512, "%s: envio com %d bytes (o relogio aceita ate 512)", quem, (int)corpo.size());
  }
}

static uint16_t c565(uint32_t rgb) { return (uint16_t)((((rgb >> 16) & 0xF8) << 8) | (((rgb >> 8) & 0xFC) << 3) | ((rgb & 0xFF) >> 3)); }
static uint16_t at(const Tela *t, int x, int y) { return t->px[y * 240 + x]; }

// quantos pixels da linha y (de x0 a x1) têm a cor c
static int contar(const Tela *t, int y, int x0, int x1, uint16_t c) {
  int n = 0;
  for (int x = x0; x <= x1; x++) n += at(t, x, y) == c;
  return n;
}

// o quadro cheio de um estado: o armazém começa vazio, os envios entram e o quadro é desenhado
static uint32_t quadro(Tela *tela, UiState &st, const Envios &envios, const char *quem) {
  appDataClear();
  enviar(envios, st.ms, quem);
  appDataExpire(st.ms);
  facePackRender(st, true);
  return hash(tela->px);
}

int main(int argc, char **argv) {
  const char *arq = argc > 1 ? argv[1] : "apps-seeds/tokensmall.json";
  std::vector<Envios> estados;
  if (!lerEstados("miniapps-estados/tokensmall.json", estados)) return 1;
  Tela *tela = new Tela();
  uiBegin(tela);
  if (!carregar(arq)) return 1;
  appDataClear();
  UiState st = estado();
  st.ms = 4000000000u;  // perto da volta do millis()
  uiSetLang(0);
  facePackRender(st, true);
  const uint32_t semDados = hash(tela->px);

  // o que o companheiro manda: sempre os 8 campos ("" nos dois campos do 5H sem leitura, "--" no texto do 7D e "" no ritmo)
  struct Passo { Envios envios; uint32_t dt; };
  Envios c43 = estados[1];
  c43[0] = trocar(c43[0], "tk_c5", "43");
  const Passo passos[] = {
    {estados[1], 300},
    {Envios(), 700},
    {c43, 60000},
    {estados[2], 60000},
    {estados[3], 1000},
    {Envios(), 899000},  // quase vence
    {Envios(), 2000},    // venceu: tudo "--"
    {Envios(), 100},
  };
  uint32_t comDados = 0, venceuC5 = 0, vencido = 0, antesC5 = 0;
  int i = 0;
  for (const Passo &p : passos) {
    enviar(p.envios, st.ms, "passo");
    st.ms += p.dt;
    appDataExpire(st.ms);
    facePackRender(st, false);  // incremental
    uint32_t inc = hash(tela->px);
    facePackRender(st, true);   // quadro cheio do mesmo estado
    uint32_t cheio = hash(tela->px);
    CHECK(inc == cheio, "passo %d: incremental != quadro cheio (uma area suja perdeu uma mudanca)", i);
    if (i == 0) comDados = cheio;
    if (i == 2) antesC5 = cheio;
    if (i == 3) venceuC5 = cheio;
    if (i == 6) vencido = cheio;
    i++;
  }
  CHECK(comDados != semDados, "os valores nao mudaram a tela");
  CHECK(antesC5 != comDados, "c5 novo nao mudou a tela");
  CHECK(venceuC5 != antesC5, "c5 sem leitura nao mudou a tela");
  CHECK(vencido == semDados, "vencido deveria ficar igual a sem dados");

  const uint16_t CARTAO_C = c565(0xef7d32), TINTA_C = c565(0x2b1306), CARTAO_X = c565(0x38d392), TINTA_X = c565(0x052b1b);
  const uint16_t TRILHO_C = c565(0x7c3410);
  st.ms += 1000;
  uiSetLang(0);
  // régua de ritmo da semana: o marcador fica na posição de tk_?7p (2 px por ponto, a partir de x = 19), mais alto que a
  // barra de uso (aparece acima e abaixo dela), e some quando a janela não tem leitura
  const uint32_t base = quadro(tela, st, estados[1], "estado 1");  // c7p 57, x7p 29
  CHECK(contar(tela, 96, 19, 222, TINTA_C) == 2 && at(tela, 133, 96) == TINTA_C && at(tela, 134, 96) == TINTA_C,
        "Claude 7d: marcador em 57 deveria ocupar x 133-134 acima da barra");
  CHECK(at(tela, 133, 103) == TINTA_C && at(tela, 134, 103) == TINTA_C, "Claude 7d: o marcador tambem aparece abaixo da barra");
  CHECK(at(tela, 132, 96) == CARTAO_C && at(tela, 135, 96) == CARTAO_C, "Claude 7d: o marcador tem 2 px de largura");
  CHECK(at(tela, 133, 99) == c565(0xfff6e6) && at(tela, 170, 99) == TRILHO_C, "Claude 7d: dentro da barra o marcador nao cobre o uso (71%%) nem o trilho");
  CHECK(contar(tela, 200, 19, 222, TINTA_X) == 2 && at(tela, 77, 200) == TINTA_X && at(tela, 78, 207) == TINTA_X,
        "Codex 7d: marcador em 29 deveria ocupar x 77-78");
  CHECK(contar(tela, 64, 19, 222, TINTA_C) == 0 && contar(tela, 168, 19, 222, TINTA_X) == 0, "as barras de 5 h nao tem marcador");
  // o marcador anda com o campo
  Envios mais = estados[1];
  mais[0] = trocar(mais[0], "tk_c7p", "80");
  const uint32_t andou = quadro(tela, st, mais, "ritmo 80");
  CHECK(andou != base && contar(tela, 96, 19, 222, TINTA_C) == 2 && at(tela, 179, 96) == TINTA_C && at(tela, 133, 96) == CARTAO_C,
        "Claude 7d: marcador deveria ir para x 179-180 e deixar o 133 limpo");
  // limites do campo: 1 (começo da janela) e 100 (fim)
  Envios pontas = estados[1];
  pontas[0] = trocar(trocar(pontas[0], "tk_c7p", "1"), "tk_x7p", "100");
  quadro(tela, st, pontas, "pontas");
  CHECK(at(tela, 21, 96) == TINTA_C && at(tela, 22, 96) == TINTA_C && at(tela, 219, 200) == TINTA_X && at(tela, 220, 200) == TINTA_X,
        "ritmo 1 deveria ficar em x 21-22 e ritmo 100 em x 219-220");
  // semana sem leitura ("--" e ritmo vazio): nenhum marcador nela; o outro assistente segue com o dele
  Envios semSemana = estados[1];
  semSemana[0] = trocar(trocar(semSemana[0], "tk_c7", "--"), "tk_c7p", "");
  quadro(tela, st, semSemana, "7d do Claude sem leitura");
  CHECK(contar(tela, 96, 19, 222, TINTA_C) == 0 && contar(tela, 103, 19, 222, TINTA_C) == 0, "Claude 7d sem leitura: nenhum marcador");
  CHECK(contar(tela, 200, 19, 222, TINTA_X) == 2, "Codex 7d continua com o marcador");
  // 5h sem leitura: o SEM DADOS segue como antes (depende de tk_?5r, nao do ritmo), e o marcador da semana continua
  quadro(tela, st, estados[2], "estado 2");
  CHECK(at(tela, 25, 50) == c565(0xffb020) && contar(tela, 96, 19, 222, TINTA_C) == 2, "5h sem leitura: SEM DADOS e o marcador da semana");
  // acima do ritmo: o marcador fica à frente do uso, e ainda aparece
  quadro(tela, st, estados[9], "acima do ritmo");  // 7d do Claude: 80% com ritmo 14 (marcador em x 47-48); Codex 10% com ritmo 86
  CHECK(at(tela, 47, 96) == TINTA_C && at(tela, 48, 96) == TINTA_C && at(tela, 191, 200) == TINTA_X,
        "ritmo 14 deveria ficar em x 47-48, atras do uso de 80%");
  CHECK(at(tela, 47, 99) != TINTA_C, "dentro da barra o marcador nao aparece nem por cima do uso");
  // sem leitura no 5h do Claude e o alerta dos hooks ligado: o SEM DADOS e a faixa aparecem juntos
  quadro(tela, st, estados[8], "alerta sem leitura");
  CHECK(at(tela, 25, 50) == c565(0xffb020) && at(tela, 150, 10) == c565(0xffe14d), "alerta sem leitura: SEM DADOS e faixa amarela");

  // alerta dos hooks: faixa amarela com "SUA VEZ" no cabeçalho do Claude; "0" e ausente não mostram nada
  const uint16_t AMARELO = c565(0xffe14d);
  const uint32_t semAlerta = quadro(tela, st, estados[1], "sem alerta");
  CHECK(at(tela, 150, 10) == CARTAO_C, "sem alerta o cabecalho fica laranja");
  const uint32_t comAlerta = quadro(tela, st, estados[7], "alerta");
  CHECK(comAlerta != semAlerta && at(tela, 150, 10) == AMARELO, "o alerta deveria pintar a faixa amarela");
  CHECK(contar(tela, 20, 135, 222, TINTA_C) > 0, "o alerta deveria ter texto");
  CHECK(at(tela, 150, 112) == CARTAO_X, "o alerta e so do Claude: o cabecalho do Codex nao muda");
  Envios normal = estados[1];
  normal.push_back("{\"ttl\":300,\"values\":{\"tk_ale\":\"0\"}}");
  CHECK(quadro(tela, st, normal, "normal") == semAlerta, "tk_ale=0 (estado normal) deveria ficar igual a sem alerta");
  Envios vazio = estados[1];
  vazio.push_back("{\"ttl\":300,\"values\":{\"tk_ale\":\"\"}}");
  CHECK(quadro(tela, st, vazio, "vazio") == semAlerta, "tk_ale vazio deveria ficar igual a sem alerta");
  // o alerta com os dados no ar nao some quando o companheiro reenvia os numeros (o envio dos hooks e do hook, o do laco nao o toca)
  appDataClear();
  enviar(estados[7], st.ms, "alerta");
  enviar(estados[1], st.ms + 60000, "reenvio do laco");
  appDataExpire(st.ms + 60000);
  st.ms += 60000;
  facePackRender(st, true);
  CHECK(hash(tela->px) == comAlerta && at(tela, 150, 10) == AMARELO, "o reenvio do laco nao pode apagar o alerta");
  // alerta e normal em sequência: incremental = quadro cheio em cada passo, nos 3 idiomas e sem hora
  const char *alertas[] = {"1", "0", "1", "", "1"};
  for (int lang = 0; lang < 3; lang++) {
    uiSetLang(lang);
    st.timeOk = lang != 1;
    appDataClear();
    enviar(estados[1], st.ms, "alerta e idioma");
    for (const char *a : alertas) {
      std::string corpo = std::string("{\"ttl\":3600,\"values\":{\"tk_ale\":\"") + a + "\"}}";
      enviar(Envios(1, corpo), st.ms, "tk_ale");
      st.ms += 100;
      facePackRender(st, false);
      uint32_t inc = hash(tela->px);
      facePackRender(st, true);
      CHECK(inc == hash(tela->px), "idioma %d, tk_ale=\"%s\": incremental != cheio", lang, a);
    }
  }
  st.timeOk = true;
  uiSetLang(0);

  // idiomas e hora ausente também têm de bater
  for (int lang = 0; lang < 3; lang++) {
    uiSetLang(lang);
    st.timeOk = lang != 1;
    appDataClear();
    Envios idioma = estados[1];
    idioma[0] = trocar(trocar(idioma[0], "tk_c5", "100"), "tk_x5", "");
    enviar(idioma, st.ms, "idioma");
    st.ms += 50;
    facePackRender(st, false);
    uint32_t inc = hash(tela->px);
    facePackRender(st, true);
    CHECK(inc == hash(tela->px), "idioma %d: incremental != cheio", lang);
  }
  uiSetLang(0);
  facePackUnload();
  delete tela;
  if (falhas) { printf("tokensmall_test: %d falha(s)\n", falhas); return 1; }
  printf("tokensmall_test: ok\n");
  return 0;
}
