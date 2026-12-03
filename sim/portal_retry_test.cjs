// Nova tentativa da rede salva no modo configuração (portalRetryLoop, código real de modulos/web_portal.cpp; issue #250)
// com um SDK de mentira: o AP não reinicia mais por tempo; a cada 90 s, só com o AP vazio, um begin() sem esperar; um
// celular que entra cancela; conectou, reinicia; passou do prazo, solta e espera mais 90 s. Também confere no main.cpp que
// o reinício de 5 min saiu.
// Uso: node portal_retry_test.cjs saida.cpp (o sim/testes.sh compila e roda).
const fs = require('fs');
const source = require('./fonte.cjs');
const out = process.argv[2];
if (!out) throw Error('uso: node portal_retry_test.cjs saida.cpp');
const a = source.indexOf('static uint32_t portalRetryAt = 0'), a2 = source.indexOf('\n', source.indexOf('static const uint32_t PORTAL_RETRY_MS', a));
const f = source.indexOf('void portalRetryLoop() {'), b = source.indexOf('\n}', f);
if (a < 0 || a2 < 0 || f < 0 || b < 0) throw Error('não achei portalRetryLoop');
const corpo = source.slice(a, a2 + 1) + source.slice(f, b + 2);
if (/setPhyMode|setOutputPower|persistent\(true\)|delay\(|waitWifi/.test(corpo)) throw Error('portalRetryLoop não mexe no rádio, não grava a flash e não espera');
const main = fs.readFileSync(__dirname + '/../smalltv-pomodoro/main.cpp', 'utf8').replace(/\r\n/g, '\n');
const pm = main.slice(main.indexOf('  if (portalMode) {'), main.indexOf('  server.handleClient();\n  mdnsLoop();'));
if (!pm.includes('portalRetryLoop();') || /300000|safeRestart/.test(pm)) throw Error('main: o portal chama portalRetryLoop e não reinicia por tempo');
const sp = source.slice(source.indexOf('void startPortal() {'), source.indexOf('server.on("/", HTTP_GET', source.indexOf('void startPortal() {')));
if (!sp.includes('portalRetryAt = portalIdleAt = millis() | 1;')) throw Error('startPortal marca o começo da espera de 90 s e dos 60 min');
fs.writeFileSync(out, `#include <cstdint>
#include <cstdio>
#include <string>
struct String { std::string s; String() {} String(const char *p) : s(p) {} const char *c_str() const { return s.c_str(); }
  unsigned length() const { return s.size(); } };
enum { WIFI_SCAN_RUNNING = -1, WIFI_SCAN_FAILED = -2 };
static uint32_t g_ms = 1000;
static int g_stations = 0, g_begins = 0, g_disc = 0, g_restarts = 0, g_scan = WIFI_SCAN_FAILED;
static bool g_up = false, g_persist = true;
static const char *g_ssid = "casa";
static struct {
  int softAPgetStationNum() { return g_stations; }
  int scanComplete() { return g_scan; }
  String SSID() { return String(g_ssid); } String psk() { return String("senha-de-teste"); }
  void persistent(bool p) { g_persist = p; }
  void begin(const char *, const char *) { g_begins++; }
  void disconnect(bool, bool) { g_disc++; }
} WiFi;
uint32_t millis() { return g_ms; }
static bool wifiUp() { return g_up; }
static void safeRestart() { g_restarts++; }
${corpo}
static int falhas = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FALHOU %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\\n"); falhas++; } } while (0)
// avança o relógio de 100 em 100 ms chamando o laço, como o loop() do portal
static void run(uint32_t ms) { for (uint32_t t = 0; t < ms; t += 100) { g_ms += 100; portalRetryLoop(); } }
static void reset() { g_ms = 1000; g_stations = g_begins = g_disc = g_restarts = 0; g_scan = WIFI_SCAN_FAILED; g_up = false; g_persist = true;
  g_ssid = "casa"; portalTryAt = 0; portalRetryAt = portalIdleAt = g_ms | 1; }
int main() {
  // AP vazio: nada antes de 90 s, um begin() aos 90 s, sem gravar a flash
  reset(); run(89000); CHECK(g_begins == 0, "tentou antes de 90 s");
  run(1200); CHECK(g_begins == 1 && !g_persist, "aos 90 s: um begin() só na RAM (%d)", g_begins);
  // conectou: reinicia
  g_up = true; run(200); CHECK(g_restarts >= 1, "conectou e não reiniciou");
  // sem conectar: solta aos 30 s e espera mais 90 s
  reset(); run(90200); CHECK(g_begins == 1, "primeira tentativa");
  run(30200); CHECK(g_disc == 1 && portalTryAt == 0, "não soltou a tentativa no prazo");
  run(89000); CHECK(g_begins == 1, "nova tentativa antes de mais 90 s");
  run(1200); CHECK(g_begins == 2, "não tentou de novo depois de mais 90 s");
  // celular no AP: nunca tenta; celular entra no meio de uma tentativa: cancela na hora
  reset(); g_stations = 1; run(600000); CHECK(g_begins == 0, "tentou com o celular conectado");
  g_stations = 0; run(90200); CHECK(g_begins == 1, "não tentou com o AP vazio");
  g_stations = 1; run(200); CHECK(g_disc == 1 && portalTryAt == 0, "celular entrou e a tentativa continuou");
  run(600000); CHECK(g_begins == 1 && g_restarts == 0, "tentou com o celular conectado");
  // varredura da página em andamento: espera ela acabar
  reset(); g_scan = WIFI_SCAN_RUNNING; run(120000); CHECK(g_begins == 0, "tentou com a varredura em andamento");
  g_scan = 3; run(200); CHECK(g_begins == 1, "não tentou depois da varredura");
  // nada salvo: só espera alguém configurar
  reset(); g_ssid = ""; run(600000); CHECK(g_begins == 0 && g_restarts == 0, "tentou sem rede salva");
  // saída de emergência: 60 min com o AP vazio e a rede salva sem conectar reiniciam (o boot tenta pelo caminho completo)
  reset(); run(3590000); CHECK(g_restarts == 0, "reiniciou antes de 60 min");
  run(20000); CHECK(g_restarts >= 1, "não reiniciou depois de 60 min com o AP vazio");
  // celular conectado o tempo todo: nunca reinicia; ele sai: conta 60 min a partir daí
  reset(); g_stations = 1; run(7200000); CHECK(g_restarts == 0, "reiniciou com o celular conectado");
  g_stations = 0; run(3500000); CHECK(g_restarts == 0, "não contou do momento em que o celular saiu");
  run(200000); CHECK(g_restarts >= 1, "não reiniciou 60 min depois de o celular sair");
  // nada salvo: nunca reinicia
  reset(); g_ssid = ""; run(7300000); CHECK(g_restarts == 0, "reiniciou sem rede salva");
  if (falhas) return 1;
  printf("portal_retry: AP sem reinício por tempo; tentativa a cada 90 s só com o AP vazio, sem esperar, cancelada por um celular, prazo de 30 s, reinício só depois de 60 min com o AP vazio\\n");
  return 0;
}
`);
