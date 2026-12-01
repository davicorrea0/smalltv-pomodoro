// Teste dos POST /api/apps/data, /api/apps/show e /api/notify (appdata.cpp) e do {x.campo} nos pacotes (facepack.cpp), com ASan/UBSan (sim/testes.sh).
// Cobre: os envios inválidos recusados (e o armazém intacto depois deles), os limites exatos (30 campos no armazém, 10 por
// envio), ttl por campo, armazém cheio, atomicidade, ttl com a volta do millis() (49,7 dias) e o "ressuscitar" após 24,8 dias, o pacote
// bento-casa desenhado (valor / "--" / vencido) e a equivalência do redesenho incremental com o quadro cheio, e um fuzz
// do parser (corpos estragados; o sanitizer aborta em erro de memória e as invariantes do armazém são conferidas).
// Uso: appdata_test <pacote bento-casa.json> [casos de fuzz]
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <iterator>
#include <string>
#include <vector>
#include <dirent.h>
#include <set>
#include <ArduinoJson.h>
#include "../smalltv-pomodoro/ui_kit.h"
#include "../smalltv-pomodoro/facepack.h"
#include "../smalltv-pomodoro/face_calendar.h"
#include "../smalltv-pomodoro/appdata.h"

static int falhas = 0;
#define CHECK(c, ...) do { if (!(c)) { falhas++; printf("FALHA %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static const char *put(const std::string &s, uint32_t now) { return appDataPut(s.c_str(), s.size(), now); }
static std::string get(const char *k, uint32_t now) { const char *v = appDataGet(k, now); return v ? v : "<nada>"; }

class Tela : public Adafruit_GFX {
 public:
  uint16_t px[240 * 240];
  Tela() : Adafruit_GFX(240, 240) {}
  void drawPixel(int16_t x, int16_t y, uint16_t c) override {
    if (x >= 0 && y >= 0 && x < 240 && y < 240) px[y * 240 + x] = c;
  }
};

static uint32_t semente = 0xA99DA7Au;
static uint32_t rnd(uint32_t n) {
  semente ^= semente << 13; semente ^= semente >> 17; semente ^= semente << 5;
  return n ? semente % n : 0;
}

static const char *showParse(const std::string &s, char *pkg, size_t cap, uint8_t *secs) {
  return appShowParse(s.data(), s.size(), pkg, cap, secs);
}

static void show_parser_basico() {
  char pkg[24] = {};
  uint8_t secs = 0;
  CHECK(!showParse("{\"pkg\":\"casa-lavadora\",\"s\":30}", pkg, sizeof pkg, &secs) && !strcmp(pkg, "casa-lavadora") && secs == 30,
        "show valido");
  CHECK(!showParse(" \n { \"s\" : 5, \"pkg\" : \"a_1-b\" } \t", pkg, sizeof pkg, &secs) && !strcmp(pkg, "a_1-b") && secs == 5,
        "show valido com espacos e ordem inversa");
  CHECK(!showParse("{\"pkg\":\"abcdefghijklmnopqrstuvw\",\"s\":60}", pkg, sizeof pkg, &secs) && strlen(pkg) == 23 && secs == 60,
        "limites validos de pkg e s");

  const char *ruins[] = {
    "", "{}", "[]", "{", "{\"pkg\":\"a\",\"s\":4}", "{\"pkg\":\"a\",\"s\":61}",
    "{\"pkg\":\"abcdefghijklmnopqrstuvwx\",\"s\":30}", "{\"pkg\":\"\",\"s\":30}",
    "{\"pkg\":\"A\",\"s\":30}", "{\"pkg\":\"_novo\",\"s\":30}", "{\"pkg\":\"a\\nb\",\"s\":30}",
    "{\"pkg\":\"a\",\"pkg\":\"b\",\"s\":30}", "{\"pkg\":\"a\",\"s\":30,\"s\":31}",
    "{\"pkg\":\"a\",\"s\":30,\"x\":1}", "{\"pkg\":\"a\",\"s\":\"30\"}",
    "{\"pkg\":\"a\",\"s\":30.5}", "{\"pkg\":\"a\",\"s\":-5}", "{\"pkg\":\"a\",\"s\":1e1}",
    "{\"pkg\":\"a\",\"s\":05}", "{\"pkg\":\"a\",\"s\":999999999999999999999999999999999999}",
    "{\"pkg\":\"a\",\"s\":30", "{\"pkg\":\"a\",\"s\":30}x", "{\"pkg\":\"a\"}", "{\"s\":30}",
  };
  for (const char *r : ruins) CHECK(showParse(r, pkg, sizeof pkg, &secs), "show deveria recusar: %s", r);

  std::string limite = "{\"pkg\":\"a\",\"s\":30}";
  limite.append(APPSHOW_BODY_MAX - limite.size(), ' ');
  CHECK(limite.size() == APPSHOW_BODY_MAX && !showParse(limite, pkg, sizeof pkg, &secs), "show de 64 B valido");
  limite.push_back(' ');
  CHECK(showParse(limite, pkg, sizeof pkg, &secs), "show acima de 64 B");
  CHECK(showParse("{\"pkg\":\"abcdefghijklmnopqrstuvw\",\"s\":30}", pkg, 23, &secs), "buffer curto deveria recusar");
}

static void show_parser_fuzz(long casos) {
  static const char *const PARTES_SHOW[] = {"pkg", "s", "casa-lavadora", "30", "null", "[]", "{}", "\\", "\"", "-5", "1e1"};
  long aceitos = 0;
  for (long c = 0; c < casos; c++) {
    std::string s = "{\"pkg\":\"casa-lavadora\",\"s\":30}";
    for (int k = 1 + rnd(4); k-- && !s.empty();) {
      size_t a = rnd(s.size());
      switch (rnd(6)) {
        case 0: s.resize(a); break;
        case 1: s[a] = "{}[]\",:0123456789-.az_ #\\u"[rnd(26)]; break;
        case 2: s.erase(a, 1 + rnd(6)); break;
        case 3: s.insert(a, PARTES_SHOW[rnd(sizeof PARTES_SHOW / sizeof *PARTES_SHOW)]); break;
        case 4: s.insert(a, s.substr(rnd(s.size()), 1 + rnd(60))); break;
        default: s[a] = (char)rnd(256); break;
      }
    }
    if (rnd(40) == 0) s.append(APPSHOW_BODY_MAX + rnd(32), ' ');
    struct { uint8_t antes; char pkg[24]; uint8_t depois; } out = {0xA5, {}, 0x5A};
    uint8_t secs = 0;
    const char *e = showParse(s, out.pkg, sizeof out.pkg, &secs);
    CHECK(out.antes == 0xA5 && out.depois == 0x5A, "show fuzz alterou guardas");
    if (!e) {
      aceitos++;
      CHECK(s.size() <= APPSHOW_BODY_MAX, "show aceitou corpo de %zu B", s.size());
      CHECK(strlen(out.pkg) >= 1 && strlen(out.pkg) <= 23, "show aceitou pkg com tamanho invalido");
      CHECK(secs >= 5 && secs <= 60, "show aceitou s=%u", (unsigned)secs);
    } else CHECK(*e, "show recusa sem motivo");
  }
  printf("appdata_test: fuzz do parser de show: %ld casos, %ld aceitos\n", casos, aceitos);
}

static const char *notifyParseTest(const std::string &s, char *text, size_t cap, uint8_t *secs, uint8_t *pause) {
  return notifyParse(s.data(), s.size(), text, cap, secs, pause);
}

static void notify_parser_basico() {
  char text[49] = {};
  uint8_t secs = 0, pause = 0;
  CHECK(!notifyParseTest("{\"text\":\"Porta aberta\"}", text, sizeof text, &secs, &pause) &&
        !strcmp(text, "Porta aberta") && secs == 10 && pause == 0, "notify valido com padroes");
  CHECK(!notifyParseTest(" { \"pause\" : 1, \"text\" : \"Ação Привет\", \"s\" : 30 } ", text, sizeof text, &secs, &pause) &&
        !strcmp(text, "Ação Привет") && secs == 30 && pause == 1, "notify valido UTF-8 e ordem livre");
  std::string maximo = "{\"text\":\"" + std::string(48, 'x') + "\",\"s\":3,\"pause\":0}";
  CHECK(!notifyParseTest(maximo, text, sizeof text, &secs, &pause) && strlen(text) == 48 && secs == 3, "notify text de 48 B");

  const std::string ruins[] = {
    "", "{}", "{", "{\"text\":\"\"}", "{\"text\":\"" + std::string(49, 'x') + "\"}",
    std::string("{\"text\":\"") + (char)0xC3 + "(\"}",
    "{\"text\":\"oi\",\"s\":2}", "{\"text\":\"oi\",\"s\":31}", "{\"text\":\"oi\",\"s\":03}",
    "{\"text\":\"oi\",\"pause\":2}", "{\"text\":\"oi\",\"pause\":true}",
    "{\"text\":\"oi\"", "{\"text\":\"oi\",\"extra\":1}", "{\"text\":\"oi\",\"text\":\"x\"}",
    "{\"text\":\"oi\\nla\"}", "{\"text\":1}", "[]",
  };
  for (const std::string &r : ruins) CHECK(notifyParseTest(r, text, sizeof text, &secs, &pause), "notify deveria recusar: %s", r.c_str());

  std::string limite = "{\"text\":\"ok\"}";
  limite.append(NOTIFY_BODY_MAX - limite.size(), ' ');
  CHECK(!notifyParseTest(limite, text, sizeof text, &secs, &pause), "notify de 128 B valido");
  limite.push_back(' ');
  CHECK(notifyParseTest(limite, text, sizeof text, &secs, &pause), "notify acima de 128 B");
  CHECK(notifyParseTest("{\"text\":\"12345678\"}", text, 8, &secs, &pause), "notify buffer curto");
}

static void notify_parser_fuzz(long casos) {
  static const char *const PARTES_NOTIFY[] = {"text", "s", "pause", "recado", "10", "0", "1", "null", "[]", "{}", "\\", "\""};
  long aceitos = 0;
  for (long c = 0; c < casos; c++) {
    std::string s = "{\"text\":\"Porta aberta\",\"s\":10,\"pause\":0}";
    for (int k = 1 + rnd(4); k-- && !s.empty();) {
      size_t a = rnd(s.size());
      switch (rnd(6)) {
        case 0: s.resize(a); break;
        case 1: s[a] = "{}[]\",:0123456789-.az_ #\\u"[rnd(26)]; break;
        case 2: s.erase(a, 1 + rnd(6)); break;
        case 3: s.insert(a, PARTES_NOTIFY[rnd(sizeof PARTES_NOTIFY / sizeof *PARTES_NOTIFY)]); break;
        case 4: s.insert(a, s.substr(rnd(s.size()), 1 + rnd(60))); break;
        default: s[a] = (char)rnd(256); break;
      }
    }
    if (rnd(30) == 0) s.append(NOTIFY_BODY_MAX + rnd(32), ' ');
    struct { uint8_t antes; char text[49]; uint8_t depois; } out = {0xA5, {}, 0x5A};
    uint8_t secs = 77, pause = 77;
    const char *e = notifyParseTest(s, out.text, sizeof out.text, &secs, &pause);
    CHECK(out.antes == 0xA5 && out.depois == 0x5A, "notify fuzz alterou guardas");
    if (!e) {
      aceitos++;
      CHECK(s.size() <= NOTIFY_BODY_MAX, "notify aceitou corpo de %zu B", s.size());
      CHECK(strlen(out.text) >= 1 && strlen(out.text) <= 48, "notify aceitou text com tamanho invalido");
      CHECK(secs >= 3 && secs <= 30 && pause <= 1, "notify aceitou opcoes invalidas");
    } else CHECK(*e, "notify recusa sem motivo");
  }
  printf("appdata_test: fuzz do parser de notify: %ld casos, %ld aceitos\n", casos, aceitos);
}

static void invalidos() {
  appDataClear();
  const uint32_t T = 1000;
  CHECK(!put("{\"ttl\":900,\"values\":{\"temp\":22,\"hum\":58,\"porta\":\"FECHADA\"}}", T), "envio valido recusado");
  const char *ruins[] = {
    // vazio, "{", [], ttl 5, sem values, values vazio, 11 campos num envio, nome com maiúscula, nome de 16, valor de 25 B, array, objeto, float
    "", "{", "[]", "{\"ttl\":5,\"values\":{\"a\":1}}", "{\"ttl\":900}", "{\"ttl\":900,\"values\":{}}",
    "{\"ttl\":900,\"values\":{\"a\":1,\"b\":2,\"c\":3,\"d\":4,\"e\":5,\"f\":6,\"g\":7,\"h\":8,\"i\":9,\"j\":10,\"k\":11}}", "{\"ttl\":900,\"values\":{\"Temp\":1}}",
    "{\"ttl\":900,\"values\":{\"abcdefghijklmnop\":1}}", "{\"ttl\":900,\"values\":{\"a\":\"0123456789abcdefghijklmno\"}}",
    "{\"ttl\":900,\"values\":{\"a\":[1]}}", "{\"ttl\":900,\"values\":{\"a\":{\"b\":1}}}", "{\"ttl\":900,\"values\":{\"a\":1.5}}",
    // além dos 13
    "null", "{\"ttl\":900,\"values\":{\"abcdefghi\":1}}",
    "{\"ttl\":900,\"values\":{\"a\":null}}", "{\"ttl\":900,\"values\":{\"a\":true}}", "{\"ttl\":900,\"values\":{\"\":1}}",
    "{\"ttl\":900,\"values\":{\"a-b\":1}}", "{\"ttl\":900,\"values\":{\"a\":1},\"x\":1}", "{\"ttl\":9.5,\"values\":{\"a\":1}}",
    "{\"ttl\":\"900\",\"values\":{\"a\":1}}", "{\"ttl\":900,\"values\":[1]}", "{\"ttl\":900,\"values\":\"a\"}", "{\"ttl\":86401,\"values\":{\"a\":1}}",
    "{\"ttl\":-10,\"values\":{\"a\":1}}", "{\"ttl\":900,\"values\":{\"a\":2147483648}}", "{\"ttl\":900,\"values\":{\"a\":1e3}}",
    "{\"ttl\":900,\"values\":{\"ok\":1,\"mau\":1.5}}",  // um campo ruim não aplica o bom
    "{\"ttl\":900,\"values\":{\"temp\":99,\"A\":1}}",
  };
  for (const char *r : ruins) {
    const char *e = put(r, T + 5);
    CHECK(e && *e, "deveria recusar com motivo: %s", r);
  }
  CHECK(get("temp", T + 10) == "22" && get("hum", T + 10) == "58" && get("porta", T + 10) == "FECHADA", "recusas mexeram no armazem");
  CHECK(get("ok", T + 10) == "<nada>" && get("a", T + 10) == "<nada>", "campo bom de um envio ruim foi aplicado");
  std::string grande = "{\"ttl\":900,\"values\":{\"temp\":23}}";
  grande.append(APPDATA_BODY_MAX + 1 - grande.size(), ' ');  // 513 B, JSON válido
  CHECK(grande.size() == APPDATA_BODY_MAX + 1 && put(grande, T + 20), "513 B deveria ser recusado");
  CHECK(get("temp", T + 20) == "22", "corpo de 513 B mexeu no armazem");
}

static void limites() {
  appDataClear();
  uint32_t t = 5;
  CHECK(!put("{\"ttl\":10,\"values\":{\"a\":1}}", t), "ttl 10");
  CHECK(!put("{\"ttl\":86400,\"values\":{\"a\":1}}", t), "ttl 86400");
  CHECK(put("{\"ttl\":9,\"values\":{\"a\":1}}", t), "ttl 9");
  CHECK(!put("{\"ttl\":900,\"values\":{\"abcdefgh\":\"0123456789abcdefghijklmn\"}}", t), "nome de 8 e valor de 24 B");
  CHECK(get("abcdefgh", t) == "0123456789abcdefghijklmn", "valor de 24 B");
  CHECK(!put("{\"ttl\":900,\"values\":{\"a_1\":-2147483647,\"b\":2147483647}}", t), "inteiros extremos");
  CHECK(get("a_1", t) == "-2147483647" && get("b", t) == "2147483647", "inteiros guardados como texto");
  appDataClear();
  CHECK(!put("{\"ttl\":900,\"values\":{\"f1\":1,\"f2\":2,\"f3\":3,\"f4\":4,\"f5\":5,\"f6\":6,\"f7\":7,\"f8\":8,\"f9\":9,\"f10\":10}}", t), "10 campos num envio");
  CHECK(!put("{\"ttl\":900,\"values\":{\"g1\":1,\"g2\":2,\"g3\":3,\"g4\":4,\"g5\":5,\"g6\":6,\"g7\":7,\"g8\":8,\"g9\":9,\"g10\":10}}", t), "20 no armazem");
  CHECK(!put("{\"ttl\":900,\"values\":{\"h1\":1,\"h2\":2,\"h3\":3,\"h4\":4,\"h5\":5,\"h6\":6,\"h7\":7,\"h8\":8,\"h9\":9,\"h10\":10}}", t), "30 no armazem");
  CHECK(get("f1", t) == "1" && get("g10", t) == "10" && get("h10", t) == "10", "30 campos guardados");
  CHECK(!put("{\"ttl\":900,\"values\":{\"f1\":11,\"h10\":88}}", t), "armazem cheio, mas so campos que ja existem");
  CHECK(put("{\"ttl\":900,\"values\":{\"f1\":12,\"extra\":1}}", t), "31o campo deveria ser recusado");
  CHECK(get("f1", t) == "11" && get("extra", t) == "<nada>", "recusa por armazem cheio aplicou algo");
  appDataClear();
  {  // o maior envio válido: 10 campos com nome de 8 caracteres e valor de APPDATA_VALUE bytes cabe no corpo
    std::string g = "{\"ttl\":86400,\"values\":{";
    for (int k = 0; k < 10; k++)
      g += std::string(k ? "," : "") + "\"campo_" + char('a' + k) + "x\":\"" + std::string(APPDATA_VALUE - 1, '0') + char('a' + k) + "\"";
    g += "}}";
    CHECK(g.size() <= APPDATA_BODY_MAX, "corpo de 10 campos cheios (%d B) passa de APPDATA_BODY_MAX", (int)g.size());
    CHECK(!put(g.c_str(), t), "10 campos de 8+%d num envio", APPDATA_VALUE);
    CHECK(get("campo_jx", t) == std::string(APPDATA_VALUE - 1, '0') + "j", "10 campos cheios guardados");
  }
  appDataClear();
  std::string s = "{\"ttl\":900,\"values\":{\"a\":\"";
  s += std::string(APPDATA_BODY_MAX - s.size() - 3, 'z');  // exatos APPDATA_BODY_MAX: valor passa de 24 B
  s += "\"}}";
  CHECK(s.size() == APPDATA_BODY_MAX, "montagem do corpo de %zu B (%zu)", APPDATA_BODY_MAX, s.size());
  const char *e = put(s, t);
  CHECK(e && strstr(e, "valor"), "corpo de 512 B com valor grande: %s", e ? e : "(aceito)");
  std::string ok = "{\"ttl\":900,\"values\":{\"a\":1}}";
  ok.append(APPDATA_BODY_MAX - ok.size(), ' ');
  CHECK(!put(ok, t), "corpo de 512 B valido");
  CHECK(!put("{\"ttl\":900,\"values\":{\"a\":\"\\u00e7\"}}", t), "UTF-8 curto");
}

static void parcial_e_atomico() {
  appDataClear();
  uint32_t t = 100000;
  CHECK(!put("{\"ttl\":100,\"values\":{\"temp\":22,\"hum\":58}}", t), "1");
  CHECK(!put("{\"ttl\":100,\"values\":{\"porta\":\"ABERTA\"}}", t + 50000), "2");  // parcial: conserva temp e hum
  CHECK(get("temp", t + 50001) == "22" && get("hum", t + 50001) == "58" && get("porta", t + 50001) == "ABERTA", "parcial conserva os outros");
  CHECK(!put("{\"ttl\":100,\"values\":{\"temp\":23}}", t + 60000), "3");
  CHECK(get("temp", t + 60001) == "23" && get("hum", t + 60001) == "58", "troca de um campo");
  // ttl por campo: cada um vence no prazo do envio que o gravou (hum em t+100 s, porta em t+150 s, temp em t+160 s)
  CHECK(get("hum", t + 99999) == "58" && get("hum", t + 100000) == "<nada>", "hum vence no seu prazo");
  CHECK(get("porta", t + 149999) == "ABERTA" && get("porta", t + 150000) == "<nada>", "porta vence no seu prazo");
  CHECK(get("temp", t + 159999) == "23" && get("temp", t + 160000) == "<nada>", "temp renovado pelo envio 3");
  // dois remetentes dividem o armazém: um não apaga o outro
  appDataClear();
  CHECK(!put("{\"ttl\":900,\"values\":{\"estado\":\"LAVANDO\",\"pct\":70,\"min\":18}}", t), "lavadora");
  CHECK(!put("{\"ttl\":900,\"values\":{\"tk_c5\":\"42\",\"tk_c5r\":\"2h13\",\"tk_c7\":\"9%\"}}", t + 10), "tokensmall");
  CHECK(!put("{\"ttl\":900,\"values\":{\"estado\":\"PRONTA\",\"fim\":\"14:52\"}}", t + 20), "campo novo de um remetente");
  CHECK(get("estado", t + 30) == "PRONTA" && get("fim", t + 30) == "14:52" && get("pct", t + 30) == "70" && get("tk_c5", t + 30) == "42",
        "os campos dos outros remetentes ficam");
  // um campo vencido libera o lugar (e não volta com o envio seguinte)
  appDataClear();
  CHECK(!put("{\"ttl\":10,\"values\":{\"a\":1,\"b\":2,\"c\":3,\"d\":4,\"e\":5,\"f\":6,\"g\":7,\"h\":8,\"i\":9,\"j\":10}}", t), "10 curtos");
  CHECK(!put("{\"ttl\":900,\"values\":{\"k\":1,\"l\":2,\"m\":3,\"n\":4,\"o\":5,\"p\":6,\"q\":7,\"r\":8,\"s\":9,\"u\":10}}", t), "10 longos");
  CHECK(!put("{\"ttl\":900,\"values\":{\"v1\":1,\"v2\":2,\"v3\":3,\"v4\":4,\"v5\":5,\"v6\":6,\"v7\":7,\"v8\":8,\"v9\":9,\"v10\":10}}", t), "mais 10 longos (30 no armazem)");
  CHECK(put("{\"ttl\":900,\"values\":{\"novo\":1}}", t + 9999), "ainda cheio");
  CHECK(!put("{\"ttl\":900,\"values\":{\"novo\":1}}", t + 10000), "vencidos liberam lugar");
  CHECK(get("novo", t + 10001) == "1" && get("a", t + 10001) == "<nada>" && get("u", t + 10001) == "10", "lugar reaproveitado");
  CHECK(!put("{\"ttl\":900,\"values\":{\"a\":9}}", t + 10002), "a de novo");
  CHECK(get("a", t + 10003) == "9" && get("b", t + 10003) == "<nada>", "o vencido nao ressuscitou");
  // appDataAt lista só os vivos, com o tempo que falta
  int vivos = 0;
  const char *k, *v;
  uint32_t left;
  for (int i = 0; appDataAt(i, t + 10003, &k, &v, &left); i++) {
    vivos++;
    CHECK(left > 0 && left <= 900, "appDataAt: %s com %u s", k, (unsigned)left);
  }
  CHECK(vivos == 22, "appDataAt: %d vivos (esperado 22)", vivos);
}

static void volta_do_millis() {
  appDataClear();
  uint32_t t0 = 0xFFFFFF00u;
  CHECK(!put("{\"ttl\":600,\"values\":{\"a\":7}}", t0), "envio perto da volta");
  CHECK(get("a", t0) == "7", "no instante do envio");
  CHECK(get("a", t0 + 1000) == "7", "1 s depois (ja deu a volta)");
  CHECK(get("a", t0 + 599000) == "7", "599 s");
  CHECK(get("a", t0 + 600000) == "<nada>", "600 s: vencido");
  CHECK(get("a", t0 + 601000) == "<nada>", "601 s");
  // sem o appDataExpire, passados 2^31 ms o int32 voltaria a ser positivo e o dado reviveria
  uint32_t longe = t0 + 600000u + 0x80000000u + 5000u;
  appDataExpire(t0 + 700000);
  CHECK(get("a", longe) == "<nada>", "dado vencido ressuscitou apos 24,8 dias");
  // o ttl máximo (24 h) cabe com folga na faixa com sinal
  CHECK(!put("{\"ttl\":86400,\"values\":{\"a\":1}}", 0x7FFFFF00u), "ttl maximo");
  CHECK(get("a", 0x7FFFFF00u + 86399000u) == "1" && get("a", 0x7FFFFF00u + 86400000u) == "<nada>", "ttl maximo na virada do sinal");
  CHECK(!put("{\"ttl\":10,\"values\":{\"a\":2}}", 3), "envio apos a volta");
  CHECK(get("a", 5000) == "2", "valor apos a volta");
}

static uint32_t hash(const uint16_t *p) { uint32_t h = 2166136261u; for (int i = 0; i < 240 * 240; i++) h = (h ^ p[i]) * 16777619u; return h; }

static bool carregar(const char *arq) {
  FILE *f = fopen(arq, "rb");
  if (!f) { printf("appdata_test: sem %s\n", arq); return false; }
  std::string s;
  char b[4096];
  for (size_t k; (k = fread(b, 1, sizeof b, f));) s.append(b, k);
  fclose(f);
  std::vector<char> buf(s.begin(), s.end());
  buf.push_back(0);
  char err[96] = "";
  if (!facePackLoad(buf.data(), s.size(), err, sizeof err)) { printf("appdata_test: bento-casa recusado: %s\n", err); return false; }
  return true;
}

static UiState estado() {
  UiState st;
  memset(&st, 0, sizeof st);
  st.theme = THEME_PACK;
  st.timeOk = true;
  st.now.tm_hour = 14; st.now.tm_min = 5; st.now.tm_sec = 9; st.now.tm_mday = 13; st.now.tm_mon = 10; st.now.tm_wday = 5; st.now.tm_year = 126;
  st.accent = 0xFFFF; st.city = "Cidade"; st.ip = "10.0.0.1";
  return st;
}

// o pacote desenhado: sem dados, com dados, parcial, vencido; e o incremental igual ao quadro cheio em cada passo
static void pacote(Tela *tela, const char *arq) {
  if (!carregar(arq)) { falhas++; return; }
  appDataClear();
  UiState st = estado();
  st.ms = 4000000000u;  // perto da volta do millis()
  uiSetLang(0);
  facePackRender(st, true);
  uint32_t semDados = hash(tela->px);
  struct Passo { const char *corpo; uint32_t dt; };
  const Passo passos[] = {
    {"{\"ttl\":120,\"values\":{\"temp\":22,\"hum\":58,\"porta\":\"FECHADA\"}}", 300},
    {nullptr, 700},
    {"{\"ttl\":120,\"values\":{\"porta\":\"ABERTA\"}}", 100},
    {"{\"ttl\":120,\"values\":{\"hum\":61}}", 100},
    {nullptr, 119000},  // quase vence
    {"{\"ttl\":10,\"values\":{\"temp\":-3}}", 2000},
    {nullptr, 12000},   // vencido: tudo "--"
    {nullptr, 100},
  };
  uint32_t comDados = 0, vencido = 0;
  int i = 0;
  for (const Passo &p : passos) {
    if (p.corpo) { const char *e = put(p.corpo, st.ms); CHECK(!e, "passo %d recusado: %s", i, e ? e : ""); }
    st.ms += p.dt;
    appDataExpire(st.ms);
    facePackRender(st, false);  // incremental
    uint32_t inc = hash(tela->px);
    facePackRender(st, true);   // quadro cheio do mesmo estado
    uint32_t cheio = hash(tela->px);
    CHECK(inc == cheio, "passo %d: incremental != quadro cheio (areas sujas perderam uma mudanca)", i);
    if (i == 0) comDados = cheio;
    if (i == 6) vencido = cheio;
    i++;
  }
  CHECK(comDados != semDados, "os valores nao mudaram a tela");
  CHECK(vencido == semDados, "vencido deveria ficar igual a sem dados (tudo '--')");
  // idiomas e hora ausente também têm de bater
  for (int lang = 0; lang < 3; lang++) {
    uiSetLang(lang);
    st.timeOk = lang != 1;
    put("{\"ttl\":100,\"values\":{\"temp\":20,\"hum\":50,\"porta\":\"ABERTA\"}}", st.ms);
    st.ms += 50;
    facePackRender(st, false);
    uint32_t inc = hash(tela->px);
    facePackRender(st, true);
    CHECK(inc == hash(tela->px), "idioma %d: incremental != cheio", lang);
  }
  uiSetLang(0);
  facePackUnload();
}

// "when" e "value" ligados a campos: cada camada aparece ou some conforme o dado, a barra acompanha o número, e o
// incremental bate com o quadro cheio em cada passo. Referências inválidas recusam o pacote na carga.
static bool carregarTexto(const std::string &js, char *err, size_t n) {
  std::vector<char> buf(js.begin(), js.end());
  buf.push_back(0);
  return facePackLoad(buf.data(), js.size(), err, n);
}

static tm dataCivil(int year, int month, int day) {
  tm date = {};
  date.tm_year = year - 1900;
  date.tm_mon = month - 1;
  date.tm_mday = day;
  date.tm_hour = 12;
  date.tm_isdst = -1;
  mktime(&date);
  return date;
}

static void calendarioPacote(Tela *tela) {
  const int weeks[][4] = {
    {2015, 12, 31, 53}, {2016, 1, 1, 53}, {2016, 1, 4, 1},
    {2018, 12, 31, 1}, {2021, 1, 1, 53}, {2022, 1, 1, 52},
    {2026, 12, 31, 53}, {2027, 1, 1, 53}, {2027, 1, 4, 1}
  };
  for (const auto &w : weeks)
    CHECK(isoWeek(dataCivil(w[0], w[1], w[2])) == w[3], "semana ISO em %d-%02d-%02d", w[0], w[1], w[2]);

  // USNO, fases principais de dezembro de 2026 (UTC): https://aa.usno.navy.mil/calculated/moon/phases?year=2026
  const int moons[][4] = {
    {1, 6, 40, 60}, {9, 0, 0, 5}, {17, 2, 40, 60},
    {23, 4, 96, 100}, {24, 4, 99, 100}, {25, 4, 96, 100}, {30, 6, 40, 60}
  };
  for (const auto &m : moons) {
    const MoonPhase moon = moonForDate(dataCivil(2026, 12, m[0]));
    CHECK(moon.phase == m[1] && moon.percent >= m[2] && moon.percent <= m[3],
          "lua em 2026-12-%02d: fase %d, iluminação %d", m[0], moon.phase, moon.percent);
  }

  const std::string start = R"({"format":1,"id":"calendario","bg":"#000000","sprites":{"cheia":{"pal":{"x":"#ff0000"},"px":["x"]},"nova":{"pal":{"x":"#0000ff"},"px":["x"]}},"layers":[)";
  const std::string layer = R"({"type":"text","x":0,"y":20,"size":1,"text":")";
  const std::string second = R"("},{"type":"text","x":0,"y":40,"size":1,"text":")";
  const std::string end = R"("},{"type":"sprite","x":0,"y":0,"sprite":"cheia","when":"time.moon=4"},{"type":"sprite","x":0,"y":0,"sprite":"nova","when":"time.moon=0"}]})";
  char err[128];
  for (const char *bad : {"time.moon=", "time.moon=8", "time.moon=40", "!time.moon=4"}) {
    const std::string invalid = start + R"({"type":"rect","w":10,"h":10,"when":")" + bad + R"("}]})";
    CHECK(!carregarTexto(invalid, err, sizeof err), "recusa when inválido: %s", bad);
    facePackUnload();
  }

  UiState st = {};
  st.timeOk = st.weatherOn = st.wx.ok = true;
  st.now = dataCivil(2026, 12, 24);
  st.wx.press = 1013;
  const std::string calendar = start + layer + "{WK}/{time.week}/{time.moon}" + second + "{time.illum}/{PRESS}/{wx.press}" + end;
  const std::string literal = start + layer + "52/52/4" + second + "100/1013/1013" + end;
  if (!carregarTexto(literal, err, sizeof err)) {
    CHECK(false, "pacote de referência: %s", err);
    return;
  }
  facePackRender(st, true);
  const std::vector<uint16_t> expected(std::begin(tela->px), std::end(tela->px));
  if (!carregarTexto(calendar, err, sizeof err)) {
    CHECK(false, "pacote de calendário: %s", err);
    return;
  }
  facePackRender(st, true);
  CHECK(std::equal(expected.begin(), expected.end(), tela->px) && tela->px[0] == 0xf800, "texto e camada de lua cheia");
  st.now = dataCivil(2026, 12, 9);
  st.wx.press = 0;
  facePackRender(st, false);
  CHECK(tela->px[0] == 0x001f, "sprite da Lua nova substitui o da Lua cheia na mudança de data");
  const std::vector<uint16_t> incremental(std::begin(tela->px), std::end(tela->px));
  const std::string moonNew = start + layer + "50/50/0" + second + "0/--/--" + end;
  if (!carregarTexto(moonNew, err, sizeof err)) {
    CHECK(false, "pacote de referência da Lua nova: %s", err);
    return;
  }
  facePackRender(st, true);
  CHECK(std::equal(incremental.begin(), incremental.end(), tela->px), "Lua nova e pressão ausente no redesenho incremental");
  st.timeOk = false;
  facePackRender(st, false);
  CHECK(tela->px[0] == 0, "camadas da Lua somem sem hora válida");
  facePackUnload();
}

static void referencias(Tela *tela) {
  const std::string js =
    "{\"format\":2,\"id\":\"ref\",\"bg\":\"#000000\",\"layers\":["
    "{\"type\":\"rect\",\"x\":0,\"y\":0,\"w\":10,\"h\":10,\"color\":\"#ff0000\",\"when\":\"x.a=ON\"},"
    "{\"type\":\"rect\",\"x\":20,\"y\":0,\"w\":10,\"h\":10,\"color\":\"#00ff00\",\"when\":\"!x.a=ON\"},"
    "{\"type\":\"rect\",\"x\":40,\"y\":0,\"w\":10,\"h\":10,\"color\":\"#0000ff\",\"when\":\"x.b\"},"
    "{\"type\":\"rect\",\"x\":60,\"y\":0,\"w\":10,\"h\":10,\"color\":\"#ffff00\",\"when\":\"!x.b\"},"
    "{\"type\":\"bar\",\"x\":0,\"y\":50,\"w\":100,\"h\":10,\"value\":\"x.p\",\"max\":100,\"color\":\"#ffffff\",\"track\":\"#404040\"},"
    "{\"type\":\"text\",\"x\":0,\"y\":80,\"font\":\"pixel\",\"size\":2,\"color\":\"#ffffff\",\"text\":\"{x.a} {x.p}\",\"bg\":\"#000000\",\"when\":\"x.a\"}"
    "]}";
  char err[96] = "";
  if (!carregarTexto(js, err, sizeof err)) { CHECK(false, "pacote de referencias recusado: %s", err); return; }
  const uint16_t VERM = uiRgb(255, 0, 0), VERDE = uiRgb(0, 255, 0), AZUL = uiRgb(0, 0, 255), AMAR = uiRgb(255, 255, 0);
  const uint16_t BRANCO = uiRgb(255, 255, 255), TRILHO = uiRgb(64, 64, 64), FUNDO = 0;
  auto px = [&](int x, int y) { return tela->px[y * 240 + x]; };
  appDataClear();
  UiState st = estado();
  st.ms = 0xFFFFF000u;  // atravessa a volta do millis() no meio do teste
  facePackRender(st, true);
  CHECK(px(5, 5) == FUNDO && px(25, 5) == VERDE && px(45, 5) == FUNDO && px(65, 5) == AMAR, "sem dados: so os negados");
  CHECK(px(10, 55) == TRILHO, "sem dados: barra vazia");
  struct Passo { const char *corpo; uint16_t a, na, b, nb; int cheio, vazio; };  // cores esperadas; colunas da barra
  const Passo passos[] = {
    {"{\"ttl\":60,\"values\":{\"a\":\"ON\",\"b\":\"1\",\"p\":50}}", VERM, FUNDO, AZUL, FUNDO, 40, 60},
    {"{\"ttl\":60,\"values\":{\"a\":\"OFF\",\"b\":\"0\",\"p\":100}}", FUNDO, VERDE, FUNDO, AMAR, 95, -1},
    {"{\"ttl\":60,\"values\":{\"a\":\"on\",\"b\":\"\",\"p\":-7}}", FUNDO, VERDE, FUNDO, AMAR, -1, 5},
    {"{\"ttl\":60,\"values\":{\"a\":\"ON\",\"b\":\"sim\",\"p\":250}}", VERM, FUNDO, AZUL, FUNDO, 95, -1},
    {"{\"ttl\":60,\"values\":{\"p\":\"texto\"}}", VERM, FUNDO, AZUL, FUNDO, -1, 5},
  };
  int i = 0;
  for (const Passo &p : passos) {
    const char *e = put(p.corpo, st.ms);
    CHECK(!e, "referencias, passo %d recusado: %s", i, e ? e : "");
    st.ms += 1000;
    appDataExpire(st.ms);
    facePackRender(st, false);
    uint32_t inc = hash(tela->px);
    CHECK(px(5, 5) == p.a && px(25, 5) == p.na && px(45, 5) == p.b && px(65, 5) == p.nb, "referencias, passo %d: when errado", i);
    if (p.cheio >= 0) CHECK(px(p.cheio, 55) == BRANCO, "referencias, passo %d: barra deveria estar cheia em x=%d", i, p.cheio);
    if (p.vazio >= 0) CHECK(px(p.vazio, 55) == TRILHO, "referencias, passo %d: barra deveria estar vazia em x=%d", i, p.vazio);
    facePackRender(st, true);
    CHECK(inc == hash(tela->px), "referencias, passo %d: incremental != quadro cheio", i);
    i++;
  }
  st.ms += 61000;  // vence: volta tudo ao "sem dados"
  appDataExpire(st.ms);
  facePackRender(st, false);
  CHECK(px(5, 5) == FUNDO && px(25, 5) == VERDE && px(45, 5) == FUNDO && px(65, 5) == AMAR && px(10, 55) == TRILHO,
        "vencido: deveria voltar ao sem dados");
  facePackUnload();

  // carga: referências inválidas recusam o pacote; 9 diferentes cabem (repetidas não contam); formato 1 recusa
  auto pacoteCom = [](int fmt, const std::string &camadas) {
    return "{\"format\":" + std::to_string(fmt) + ",\"id\":\"r\",\"layers\":[" + camadas + "]}";
  };
  auto rect = [](const std::string &when) { return "{\"type\":\"rect\",\"w\":5,\"h\":5,\"when\":\"" + when + "\"}"; };
  const char *ruins[] = {"x.", "x.Abc", "x.a-b", "x.abcdefghi", "x.a=0123456789abcdefghijklmno", "x.a>==1", "x.a>=", "x.a>1.5", "x.a>abc", "x.a!=1", "!day", "!", "!x.", "xa", "y.a"};
  for (const char *w : ruins) {
    CHECK(!carregarTexto(pacoteCom(2, rect(w)), err, sizeof err), "when \"%s\" deveria recusar", w);
    facePackUnload();
  }
  CHECK(!carregarTexto(pacoteCom(2, "{\"type\":\"text\",\"text\":\"a\",\"value\":\"x.a\"}"), err, sizeof err), "value x. em texto deveria recusar");
  CHECK(!carregarTexto(pacoteCom(2, "{\"type\":\"bar\",\"w\":9,\"h\":3,\"value\":\"x.A\"}"), err, sizeof err), "value x.A deveria recusar");
  CHECK(!carregarTexto(pacoteCom(2, "{\"type\":\"bar\",\"w\":9,\"h\":3,\"value\":\"x.a\",\"max\":\"x.b=1\"}"), err, sizeof err), "max com operador deveria recusar");
  CHECK(!carregarTexto(pacoteCom(1, rect("x.a")), err, sizeof err) && strstr(err, "format"), "formato 1 com x. deveria pedir o 2: %s", err);
  std::string doze, treze;
  for (int k = 0; k < 12; k++) doze += (k ? "," : "") + rect("x.c" + std::to_string(k)) + "," + rect("!x.c" + std::to_string(k));
  treze = doze + "," + rect("x.c12");
  CHECK(carregarTexto(pacoteCom(2, doze), err, sizeof err), "12 referencias (e as negadas repetidas) deveriam caber: %s", err);
  facePackUnload();
  CHECK(!carregarTexto(pacoteCom(2, treze), err, sizeof err), "13 referencias deveriam recusar");
  facePackUnload();
  CHECK(carregarTexto(pacoteCom(2, rect("x.a=") + "," + rect("x.abcdefgh=0123456789abcdefghijklmn")), err, sizeof err), "x.a= e limites exatos: %s", err);
  facePackUnload();
}

// a lista de campos de fora de cada pacote (4ª linha do .txt e "x" do /api/faces): when/value e {x.campo}, sem repetir
static void campos() {
  char err[96], l[100];
  auto carrega = [&](const std::string &camadas) {
    std::string js = "{\"format\":2,\"id\":\"c\",\"layers\":[" + camadas + "]}";
    std::vector<char> b(js.begin(), js.end());
    b.push_back(0);
    bool ok = facePackLoad(b.data(), js.size(), err, sizeof err);
    CHECK(ok, "campos: carga recusada: %s", err);
    facePackFields(l, sizeof l);
    facePackUnload();
    return std::string(l);
  };
  auto texto = [](const char *t) { return std::string("{\"type\":\"text\",\"text\":\"") + t + "\"}"; };
  CHECK(carrega(texto("{HH}:{MM}")) == "", "mostrador comum nao tem campos");
  CHECK(carrega(texto("{x.temp} C") + "," + texto("{x.hum}% {x.temp}")) == "temp,hum", "texto: %s", l);
  CHECK(carrega("{\"type\":\"rect\",\"w\":5,\"h\":5,\"when\":\"!x.lv_est=PRONTA\"}," + texto("{x.lv_est}") +
                ",{\"type\":\"bar\",\"w\":9,\"h\":3,\"value\":\"x.lv_pct\"}") == "lv_est,lv_pct", "when/value: %s", l);
  CHECK(carrega(texto("{x.} {x.Abc} {x.abcdefghi}") + "," + texto("{x.a-b} x.solto {x.ok}")) == "ok", "chaves invalidas: %s", l);
  // não passa do tamanho dado
  facePackFields(l, 1);
  CHECK(l[0] == 0, "sem pacote: vazio");
}

// o leitor do .json (FieldScan, para os .txt de antes da 4ª linha) acha os mesmos campos que o motor em cada pacote
static std::set<std::string> lista(const char *l) {
  std::set<std::string> r;
  for (const char *p = l; *p;) { const char *e = strchr(p, ','); r.insert(std::string(p, e ? e - p : strlen(p))); p += (e ? e - p + 1 : strlen(p)); }
  return r;
}
static void varredura() {
  int n = 0, iguais = 0;
  for (const char *pasta : {"../faces", "apps-seeds"}) {
    DIR *d = opendir(pasta);
    for (struct dirent *e; d && (e = readdir(d));) {
      std::string nome = e->d_name;
      if (nome.size() < 6 || nome.substr(nome.size() - 5) != ".json" || nome == "catalog.json") continue;
      FILE *f = fopen((std::string(pasta) + "/" + nome).c_str(), "rb");
      std::string s;
      char b[4096];
      for (size_t k; f && (k = fread(b, 1, sizeof b, f));) s.append(b, k);
      if (f) fclose(f);
      FieldScan sc;
      sc.begin();
      for (char c : s) sc.feed(c);
      std::vector<char> buf(s.begin(), s.end());
      buf.push_back(0);
      char err[96], l[100];
      if (!facePackLoad(buf.data(), s.size(), err, sizeof err)) continue;
      facePackFields(l, sizeof l);
      facePackUnload();
      n++;
      std::set<std::string> m = lista(l), v = lista(sc.out);
      for (const std::string &k : m) CHECK(v.count(k), "varredura de %s perdeu %s (motor: %s, varredura: %s)", nome.c_str(), k.c_str(), l, sc.out);
      if (m == v) iguais++;
      else printf("appdata_test: varredura de %s achou a mais: %s (motor: %s)\n", nome.c_str(), sc.out, l);
    }
    if (d) closedir(d);
  }
  CHECK(n > 40, "varredura: poucos pacotes (%d)", n);
  // casos à mão: chave longa, maiúscula, sem fechar, "!x.", "=valor", operadores numéricos, {t.campo}, repetido
  FieldScan sc;
  sc.begin();
  const char *t = "{\"layers\":[{\"text\":\"{x.temp} {t.dur} {x.Temp} {x.nomegrandedemais} {x.ab\"},{\"when\":\"!x.lv_est=PRONTA\"},"
                  "{\"when\":\"x.nivel>=10\"},{\"value\":\"x.pct\",\"max\":\"x.cap\"},{\"when\":\"x.temp\"},{\"text\":\"ax.no x.no\"}]}";
  for (const char *p = t; *p; p++) sc.feed(*p);
  CHECK(!strcmp(sc.out, "temp,dur,lv_est,nivel,pct,cap"), "varredura a mao: %s", sc.out);
  printf("appdata_test: varredura do .json igual ao motor em %d de %d pacotes\n", iguais, n);
}

// os miniapps de docs/exemplos: cada um carrega e, numa sequência de envios como a do Home Assistant (estados que
// trocam, campos que vencem, os três dividindo o armazém), o incremental bate com o quadro cheio e a tela muda
static bool lerEnvios(const char *arq, std::vector<std::vector<std::string>> &envios) {
  FILE *f = fopen(arq, "rb");
  if (!f) { printf("appdata_test: sem %s\n", arq); return false; }
  std::string texto; char bloco[4096];
  for (size_t n; (n = fread(bloco, 1, sizeof bloco, f));) texto.append(bloco, n);
  fclose(f);
  JsonDocument doc;
  DeserializationError erro = deserializeJson(doc, texto);
  if (erro) { printf("appdata_test: estados invalidos em %s: %s\n", arq, erro.c_str()); return false; }
  for (JsonObject estado : doc["estados"].as<JsonArray>()) {
    std::vector<std::string> doEstado;
    for (JsonObject envio : estado["envios"].as<JsonArray>()) { std::string corpo; serializeJson(envio, corpo); doEstado.push_back(corpo); }
    envios.push_back(doEstado);
  }
  return !envios.empty();
}

// "b,a,c" -> "a,b,c": a ordem dos campos depende da ordem das camadas, o conjunto é o contrato
static std::string camposOrdenados(const char *lista) {
  std::vector<std::string> v;
  for (const char *p = lista; *p;) {
    const char *e = strchr(p, ',');
    v.push_back(e ? std::string(p, e - p) : std::string(p));
    p += e ? (e - p) + 1 : strlen(p);
  }
  std::sort(v.begin(), v.end());
  std::string r;
  for (const std::string &x : v) r += (r.empty() ? "" : ",") + x;
  return r;
}

static void exemplos(Tela *tela) {
  struct Caso { const char *arq; const char *estados; const char *campos; };
  const Caso casos[] = {
    // campos = contrato congelado de cada miniapp (receitas do Home Assistant): redesenhar a tela não pode mudar a lista
    {"../docs/exemplos/casa-lavadora.json", "miniapps-estados/casa-lavadora.json", "lv_est,lv_min,lv_pct,lv_txt"},
    {"../docs/exemplos/casa-luzes.json", "miniapps-estados/casa-luzes.json", "lz_1,lz_2,lz_3,lz_n"},
    {"../docs/exemplos/casa-tomadas.json", "miniapps-estados/casa-tomadas.json", "tm_1,tm_2,tm_w1,tm_w2"},
    {"../docs/exemplos/musica-player.json", "miniapps-estados/musica-player.json", "mu_art,mu_dur,mu_pos,mu_st,mu_tit"},
    {"../docs/exemplos/musica-vidro.json", "miniapps-estados/musica-vidro.json", "mu_art,mu_dur,mu_pos,mu_st,mu_tit"},
    {"../docs/exemplos/musica-mini.json", "miniapps-estados/musica-mini.json", "mu_art,mu_dur,mu_pos,mu_st,mu_tit"},
  };
  std::vector<std::vector<std::string>> enviosCasos[6];
  appDataClear();
  UiState st = estado();
  st.ms = 0xFFFF0000u;  // atravessa a volta do millis()
  int caso = 0;
  for (const Caso &c : casos) {
    if (!lerEnvios(c.estados, enviosCasos[caso])) { falhas++; caso++; continue; }
    if (!carregar(c.arq)) { falhas++; caso++; continue; }
    char campos[96];
    facePackFields(campos, sizeof campos);
    CHECK(camposOrdenados(campos) == c.campos, "%s: campos lidos '%s', esperado '%s' (contrato congelado)", c.arq, campos, c.campos);
    facePackRender(st, true);
    uint32_t antes = hash(tela->px), primeiro = 0;
    int i = 0;
    for (const std::vector<std::string> &estadoEnvios : enviosCasos[caso]) {
      if (estadoEnvios.empty()) continue;
      for (const std::string &corpo : estadoEnvios) {
        const char *e = put(corpo, st.ms);
        CHECK(!e, "%s, envio %d recusado: %s", c.arq, i, e ? e : "");
      }
      st.ms += 1000;
      appDataExpire(st.ms);
      facePackRender(st, false);
      uint32_t inc = hash(tela->px);
      facePackRender(st, true);
      CHECK(inc == hash(tela->px), "%s, envio %d: incremental != quadro cheio", c.arq, i);
      if (i == 0) primeiro = inc;
      i++;
    }
    // envio parcial (so alguns campos; os outros mantem o valor anterior): fica fora do sidecar porque nao e um estado
    // que o miniapp mostre sozinho, mas o incremental tem de bater com o quadro cheio
    if (strstr(c.arq, "casa-luzes")) {
      CHECK(!put("{\"ttl\":60,\"values\":{\"lz_n\":1,\"lz_2\":\"ACESA\"}}", st.ms), "%s: envio parcial recusado", c.arq);
      st.ms += 1000;
      appDataExpire(st.ms);
      facePackRender(st, false);
      uint32_t parcial = hash(tela->px);
      facePackRender(st, true);
      CHECK(parcial == hash(tela->px), "%s, envio parcial: incremental != quadro cheio", c.arq);
    }
    CHECK(primeiro != antes, "%s: os valores nao mudaram a tela", c.arq);
    st.ms += 61000;  // tudo vence: volta ao desenho sem dados
    appDataExpire(st.ms);
    facePackRender(st, false);
    uint32_t inc = hash(tela->px);
    facePackRender(st, true);
    CHECK(inc == hash(tela->px) && inc == antes, "%s: vencido deveria voltar ao sem dados", c.arq);
    facePackUnload();
    caso++;
  }
  // os quatro exemplos (casa 12 + música 5 = 17 campos). O Uso de IA usa 9: 8 de uso e ritmo (um envio) e tk_ale, dos
  // hooks do Claude Code (o Antigravity, quando aparece, soma mais 2 no mesmo envio). 17 + 9 = 26 de 30. O envio recusado é
  // recusado inteiro, e o que já estava gravado fica como está.
  appDataClear();
  for (int k = 0; k < 4; k++) {
    CHECK(enviosCasos[k].size() > 1 && !enviosCasos[k][1].empty(), "%s sem primeiro estado de dados", casos[k].estados);
    if (enviosCasos[k].size() > 1 && !enviosCasos[k][1].empty()) CHECK(!put(enviosCasos[k][1][0], st.ms), "%s nao coube junto com os outros", casos[k].arq);
  }
  std::vector<std::vector<std::string>> ia;
  if (lerEnvios("miniapps-estados/tokensmall.json", ia) && ia.size() > 7 && ia[1].size() == 1 && ia[7].size() == 2) {
    const bool cabeUso = 17 + 8 <= APPDATA_FIELDS, cabeAlerta = 17 + 9 <= APPDATA_FIELDS;
    const char *uso = put(ia[1][0], st.ms);
    CHECK((uso == nullptr) == cabeUso, "tokensmall (8 campos) junto com a casa e a musica: armazem de %d campos, esperado %s", (int)APPDATA_FIELDS, cabeUso ? "caber" : "recusar");
    if (uso == nullptr) {
      const char *alerta = put(ia[7][1], st.ms);
      CHECK((alerta == nullptr) == cabeAlerta, "tk_ale junto com a casa, a musica e o tokensmall: armazem de %d campos, esperado %s", (int)APPDATA_FIELDS, cabeAlerta ? "caber" : "recusar");
      CHECK(!put("{\"ttl\":900,\"values\":{\"ex1\":1,\"ex2\":2,\"ex3\":3,\"ex4\":4}}", st.ms), "4 extras fecham 30");
      CHECK(put("{\"ttl\":900,\"values\":{\"extra31\":1}}", st.ms), "o 31o campo deveria ser recusado");
    }
    appDataClear();
    CHECK(!put(ia[7][0], st.ms) && !put(ia[7][1], st.ms), "tokensmall com o alerta, sozinho, nao coube");
  } else {
    CHECK(false, "miniapps-estados/tokensmall.json sem os estados de dados e de alerta");
  }
}

static void contadores_vivos() {
  appDataClear();
  uint32_t t = 10000;
  // +1 e -1 com limites [lo, hi]
  CHECK(!put("{\"ttl\":60,\"values\":{\"pos\":10,\"rem\":5},\"live\":{\"pos\":[1,0,15],\"rem\":[-1,2,20]}}", t), "live valido");
  CHECK(get("pos", t) == "10" && get("rem", t) == "5", "live em t+0");
  CHECK(get("pos", t + 999) == "10" && get("pos", t + 1000) == "11" && get("rem", t + 1000) == "4", "tick em t+1s");
  CHECK(get("pos", t + 20000) == "15" && get("rem", t + 20000) == "2", "travado em hi e lo");

  // appDataAt reflete o valor vivo
  const char *ak, *av;
  uint32_t left = 0;
  bool achouPos = false;
  for (int i = 0; appDataAt(i, t + 3000, &ak, &av, &left); i++)
    if (!strcmp(ak, "pos")) { achouPos = !strcmp(av, "13"); break; }
  CHECK(achouPos, "appDataAt deve devolver o valor vivo");

  // passo 0 ou novo envio sem "live" desliga o contador do campo, sem apagar o outro contador vivo
  CHECK(!put("{\"ttl\":60,\"values\":{\"pos\":12}}", t + 4000), "pausa pos sem live");
  CHECK(get("pos", t + 7000) == "12" && get("rem", t + 5000) == "2", "pos parou em 12 e rem seguiu vivo");

  // volta do millis(): 0xFFFFFC00 -> 0x00000400 (2048 ms -> +2s)
  appDataClear();
  CHECK(!put("{\"ttl\":60,\"values\":{\"p\":100},\"live\":{\"p\":[1,0,200]}}", 0xFFFFFC00u), "live antes da volta");
  CHECK(get("p", 0x00000400u) == "102", "live na volta do millis");

  // validacoes e limite de 4 contadores vivos
  appDataClear();
  CHECK(!put("{\"ttl\":10,\"values\":{\"l1\":1,\"l2\":1,\"l3\":1,\"l4\":1},\"live\":{\"l1\":[1,0,9],\"l2\":[1,0,9],\"l3\":[1,0,9],\"l4\":[1,0,9]}}", t), "4 lives cabem");
  CHECK(put("{\"ttl\":60,\"values\":{\"l5\":1},\"live\":{\"l5\":[1,0,9]}}", t + 100), "5o live deveria recusar");
  CHECK(get("l5", t + 100) == "<nada>", "recusa de live cheio deve ser atomica");
  const char *badLives[] = {
    "{\"ttl\":60,\"values\":{\"a\":1},\"live\":{\"b\":[1,0,10]}}",
    "{\"ttl\":60,\"values\":{\"a\":\"1\"},\"live\":{\"a\":[1,0,10]}}",
    "{\"ttl\":60,\"values\":{\"a\":1},\"live\":{\"a\":[2,0,10]}}",
    "{\"ttl\":60,\"values\":{\"a\":1},\"live\":{\"a\":[1,20,10]}}",
    "{\"ttl\":60,\"values\":{\"a\":1},\"live\":{\"a\":[1,0]}}",
    "{\"ttl\":60,\"values\":{\"a\":1},\"live\":[]}",
  };
  for (const char *b : badLives) CHECK(put(b, t + 100), "live ruim deveria recusar: %s", b);
  CHECK(!put("{\"ttl\":60,\"values\":{\"l1\":5},\"live\":{\"l1\":[0,0,9]}}", t + 100), "step 0 libera vaga de live");
  CHECK(!put("{\"ttl\":60,\"values\":{\"l5\":1},\"live\":{\"l5\":[1,0,9]}}", t + 100), "5o agora entra na vaga liberada");
  appDataExpire(t + 10000);  // l2..l4 vencem (ttl=10)
  CHECK(!put("{\"ttl\":60,\"values\":{\"l6\":1,\"l7\":1,\"l8\":1},\"live\":{\"l6\":[1,0,9],\"l7\":[1,0,9],\"l8\":[1,0,9]}}", t + 10000), "lives vencidos liberaram vagas");
}

static int occDrawCalls = 0;
static uint32_t occLiveVer = 0;
static bool occFakeDrawImage(const char *path, int, int) {
  if (strcmp(path, "$live") || !occLiveVer) return false;
  occDrawCalls++;
  if (G) G->fillRect(0, 0, 240, 240, uiRgb(30 + occLiveVer * 40, 80, 140));
  return true;
}
static uint32_t occFakeLiveVer() { return occLiveVer; }

static void novos_recursos_pacote(Tela *tela) {
  const std::string js =
    "{\"format\":2,\"id\":\"numfmt\",\"bg\":\"#000000\",\"layers\":["
    "{\"type\":\"rect\",\"x\":0,\"y\":0,\"w\":10,\"h\":10,\"color\":\"#ff0000\",\"when\":\"x.n>5\"},"
    "{\"type\":\"rect\",\"x\":15,\"y\":0,\"w\":10,\"h\":10,\"color\":\"#00ff00\",\"when\":\"x.n>=5\"},"
    "{\"type\":\"rect\",\"x\":30,\"y\":0,\"w\":10,\"h\":10,\"color\":\"#0000ff\",\"when\":\"x.n<5\"},"
    "{\"type\":\"rect\",\"x\":45,\"y\":0,\"w\":10,\"h\":10,\"color\":\"#ffff00\",\"when\":\"!x.n<=5\"},"
    "{\"type\":\"bar\",\"x\":0,\"y\":25,\"w\":100,\"h\":10,\"value\":\"x.p\",\"max\":\"x.d\",\"color\":\"#ffffff\",\"track\":\"#404040\"},"
    "{\"type\":\"arc\",\"x\":180,\"y\":120,\"r\":30,\"size\":8,\"value\":\"x.p\",\"max\":\"x.d\",\"color\":\"#00ff00\",\"track\":\"#202020\"},"
    "{\"type\":\"text\",\"x\":0,\"y\":60,\"font\":\"pixel\",\"size\":2,\"color\":\"#ffffff\",\"text\":\"{t.p} / {t.d}\",\"bg\":\"#000000\"}"
    "]}";
  char err[96] = "";
  CHECK(carregarTexto(js, err, sizeof err), "numfmt recusado: %s", err);
  auto px = [&](int x, int y) { return tela->px[y * 240 + x]; };
  const uint16_t VERM = uiRgb(255, 0, 0), VERDE = uiRgb(0, 255, 0), AZUL = uiRgb(0, 0, 255), AMAR = uiRgb(255, 255, 0);
  const uint16_t BRANCO = uiRgb(255, 255, 255), TRILHO = uiRgb(64, 64, 64), FUNDO = 0;

  appDataClear();
  UiState st = estado();
  st.ms = 1000;
  // sem dados: >5, >=5, <5 sao falsos; !x.n<=5 eh verdadeiro; d ausente -> barra e arco vazios sem dividir por zero
  facePackRender(st, true);
  CHECK(px(5, 5) == FUNDO && px(20, 5) == FUNDO && px(35, 5) == FUNDO && px(50, 5) == AMAR, "when numerico sem dados");
  CHECK(px(50, 30) == TRILHO, "barra vazia com max dinamico ausente");

  // n=5, p=50, d=100 -> >=5 true, >5 false, <5 false, !<=5 false; barra metade
  CHECK(!put("{\"ttl\":60,\"values\":{\"n\":5,\"p\":50,\"d\":100}}", st.ms), "numfmt n=5");
  facePackRender(st, false);
  uint32_t h1 = hash(tela->px);
  CHECK(px(5, 5) == FUNDO && px(20, 5) == VERDE && px(35, 5) == FUNDO && px(50, 5) == FUNDO, "when numerico n=5");
  CHECK(px(40, 30) == BRANCO && px(60, 30) == TRILHO, "barra 50/100");
  facePackRender(st, true);
  CHECK(h1 == hash(tela->px), "numfmt n=5 incremental != cheio");

  // n=10, p=3661, d=0 -> d=0 nao divide por zero
  CHECK(!put("{\"ttl\":60,\"values\":{\"n\":10,\"p\":3661,\"d\":0}}", st.ms), "numfmt d=0");
  facePackRender(st, false);
  uint32_t h2 = hash(tela->px);
  CHECK(px(5, 5) == VERM && px(20, 5) == VERDE && px(35, 5) == FUNDO && px(50, 5) == AMAR, "when numerico n=10");
  CHECK(px(5, 30) == TRILHO, "max dinamico 0 mantem barra vazia");
  facePackRender(st, true);
  CHECK(h2 == hash(tela->px), "numfmt d=0 incremental != cheio");

  // n nao numerico ("abc"), max negativo ou texto -> comparacoes numericas falsas
  CHECK(!put("{\"ttl\":60,\"values\":{\"n\":\"abc\",\"p\":65,\"d\":\"xyz\"}}", st.ms), "numfmt texto");
  facePackRender(st, false);
  uint32_t h3 = hash(tela->px);
  CHECK(px(5, 5) == FUNDO && px(20, 5) == FUNDO && px(35, 5) == FUNDO && px(50, 5) == AMAR, "when numerico com texto");
  facePackRender(st, true);
  CHECK(h3 == hash(tela->px), "numfmt texto incremental != cheio");
  facePackUnload();
}

static void musica_player_occlusion(Tela *tela) {
  uiDrawImage = occFakeDrawImage;
  uiLiveImageVer = occFakeLiveVer;
  occLiveVer = 1;
  occDrawCalls = 0;
  appDataClear();
  CHECK(carregar("../docs/exemplos/musica-player.json"), "carregar musica-player");
  UiState st = estado();
  st.ms = 1000;
  CHECK(!put("{\"ttl\":120,\"values\":{\"mu_st\":\"PLAY\",\"mu_tit\":\"Time\",\"mu_art\":\"Pink Floyd\",\"mu_pos\":10,\"mu_dur\":200},\"live\":{\"mu_pos\":[1,0,200]}}", st.ms), "envio musica");
  facePackRender(st, true);
  CHECK(occDrawCalls == 1, "quadro cheio inicial deve desenhar $live uma vez (got %d)", occDrawCalls);

  // Nos 5 segundos seguintes, apenas barra inferior e texto mudam dentro do rect opaco (0,192,240,48):
  // o culling deve pular a camada "$live" inteira (occDrawCalls == 0).
  occDrawCalls = 0;
  for (int k = 0; k < 5; k++) {
    st.ms += 1000;
    appDataExpire(st.ms);
    facePackRender(st, false);
  }
  CHECK(occDrawCalls == 0, "o culling do rect opaco deve pular $live nos ticks do rodape (got %d)", occDrawCalls);
  uint32_t inc = hash(tela->px);
  facePackRender(st, true);
  CHECK(inc == hash(tela->px), "musica-player: incremental != quadro cheio apos ticks vivos");

  // Nova capa ($live version sobe) precisa redesenhar as faixas visíveis (as faixas abaixo de y=192 continuam puladas)
  occLiveVer = 2;
  occDrawCalls = 0;
  facePackRender(st, false);
  CHECK(occDrawCalls >= 1 && occDrawCalls <= 12, "troca de $live deve redesenhar so as faixas visiveis (got %d)", occDrawCalls);
  uint32_t incNovaCapa = hash(tela->px);
  facePackRender(st, true);
  CHECK(incNovaCapa == hash(tela->px), "musica-player: incremental != quadro cheio apos troca de capa");

  facePackUnload();
  uiDrawImage = nullptr;
  uiLiveImageVer = nullptr;
  occLiveVer = 0;
}

static const char *PARTES[] = {"ttl", "values", "temp", "hum", "porta", "ABERTA", "a", "x", "900", "10", "86400", "-1", "1.5", "null", "[]", "{}", "\"\"", "true"};

static void fuzz(long casos) {
  appDataClear();
  const std::string base[] = {
    "{\"ttl\":900,\"values\":{\"temp\":22,\"hum\":58,\"porta\":\"FECHADA\"}}",
    "{\"ttl\":10,\"values\":{\"a\":1}}",
    "{\"ttl\":86400,\"values\":{\"abcdefgh\":\"0123456789abcde\",\"b\":-5,\"c_1\":0,\"d\":\"\"}}",
  };
  static const char *const NOMES[] = {"temp", "hum", "porta", "a", "abcdefgh", "b", "c_1", "d"};
  long aceitos = 0;
  uint32_t now = 1;
  for (long c = 0; c < casos; c++) {
    std::string s = base[rnd(3)];
    for (int k = 1 + rnd(4); k-- && !s.empty();) {
      size_t a = rnd(s.size());
      switch (rnd(6)) {
        case 0: s.resize(a); break;
        case 1: s[a] = "{}[]\",:0123456789-.aztx #\\u"[rnd(27)]; break;
        case 2: s.erase(a, 1 + rnd(6)); break;
        case 3: s.insert(a, PARTES[rnd(sizeof PARTES / sizeof *PARTES)]); break;
        case 4: s.insert(a, s.substr(rnd(s.size()), 1 + rnd(60))); break;
        default: s[a] = (char)rnd(256); break;
      }
    }
    if (rnd(40) == 0) s.append(APPDATA_BODY_MAX + rnd(64), ' ');
    now += rnd(3) ? rnd(5000) : rnd(0x40000000u);
    const char *e = put(s, now);
    if (!e) {
      aceitos++;
      CHECK(s.size() <= APPDATA_BODY_MAX, "aceitou corpo de %zu B", s.size());
    } else CHECK(*e, "recusa sem motivo");
    for (const char *k : NOMES) {
      const char *v = appDataGet(k, now);
      CHECK(!v || strlen(v) <= (size_t)APPDATA_VALUE, "valor grande demais guardado em %s", k);
    }
  }
  printf("appdata_test: fuzz do parser: %ld casos, %ld aceitos\n", casos, aceitos);
}

int main(int argc, char **argv) {
  const char *arq = argc > 1 ? argv[1] : "apps-seeds/bento-casa.json";
  long casos = argc > 2 ? atol(argv[2]) : 5000;
  Tela *tela = new Tela();
  uiBegin(tela);
  show_parser_basico();
  notify_parser_basico();
  invalidos();
  limites();
  parcial_e_atomico();
  volta_do_millis();
  pacote(tela, arq);
  calendarioPacote(tela);
  referencias(tela);
  campos();
  varredura();
  exemplos(tela);
  contadores_vivos();
  novos_recursos_pacote(tela);
  musica_player_occlusion(tela);
  fuzz(casos);
  show_parser_fuzz(casos);
  notify_parser_fuzz(casos);
  delete tela;
  if (falhas) { printf("appdata_test: %d falha(s)\n", falhas); return 1; }
  printf("appdata_test: ok\n");
  return 0;
}
