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
if (/setPhyMode|setOutputPower|delay\(|waitWifi/.test(corpo)) throw Error('portalRetryLoop não mexe no rádio e não espera');
const pTrue = corpo.indexOf('WiFi.persistent(true);'), pUp = corpo.indexOf('if (wifiUp())'), pRst = corpo.indexOf('safeRestart();');
if (pTrue < 0 || pUp < 0 || pTrue < pUp || pTrue > pRst || corpo.indexOf('WiFi.persistent(false);', pTrue) < 0)
  throw Error('portalRetryLoop só liga persistent(true) após wifiUp() e desliga antes de reiniciar');
const main = fs.readFileSync(__dirname + '/../smalltv-pomodoro/main.cpp', 'utf8').replace(/\r\n/g, '\n');
const pm = main.slice(main.indexOf('  if (portalMode) {'), main.indexOf('  server.handleClient();\n  mdnsLoop();'));
if (!pm.includes('portalRetryLoop();') || /300000|safeRestart/.test(pm)) throw Error('main: o portal chama portalRetryLoop e não reinicia por tempo');
const sp = source.slice(source.indexOf('void startPortal() {'), source.indexOf('server.on("/", HTTP_GET', source.indexOf('void startPortal() {')));
if (!sp.includes('portalRetryAt = portalIdleAt = millis() | 1;')) throw Error('startPortal marca o começo da espera de 90 s e dos 60 min');
fs.writeFileSync(out, `#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
struct String { std::string s; String() {} String(const char *p) : s(p) {} const char *c_str() const { return s.c_str(); }
  unsigned length() const { return s.size(); } };
enum { WIFI_SCAN_RUNNING = -1, WIFI_SCAN_FAILED = -2 };
static size_t test_strlcpy(char *d, const char *s, size_t n) { size_t l = strlen(s); if (n) { size_t c = l < n - 1 ? l : n - 1; memcpy(d, s, c); d[c] = 0; } return l; }
#define strlcpy test_strlcpy
const int PREVW_N = 3;
struct PrevWifi { uint32_t magic; char ssid[33]; char psk[65]; };
static PrevWifi g_slots[PREVW_N];
static uint32_t g_ms = 1000;
static int g_stations = 0, g_begins = 0, g_disc = 0, g_restarts = 0, g_scan = WIFI_SCAN_FAILED, g_sdkWrites = 0, g_rem = 0, g_ramRestores = 0;
static bool g_up = false, g_persist = true;
static const char *g_ssid = "casa", *g_psk = "senha-de-teste";
static std::string g_lastBegin, g_flashSsid;
static void wipeMem(void *p, size_t n) { volatile uint8_t *b = (volatile uint8_t *)p; while (n--) *b++ = 0; }
static bool prevWifiLoad(int i, PrevWifi &p) {
  if (i < 0 || i >= PREVW_N || !g_slots[i].ssid[0]) { memset(&p, 0, sizeof p); return false; }
  p = g_slots[i];
  return true;
}
static uint8_t prevWifiCount() { uint8_t n = 0; for (int i = 0; i < PREVW_N; i++) if (g_slots[i].ssid[0]) n++; return n; }
static void readDefaultWifi(char *sOut, size_t sCap, char *pOut, size_t pCap) {
  strlcpy(sOut, g_ssid ? g_ssid : "", sCap);
  strlcpy(pOut, g_psk ? g_psk : "", pCap);
}
static void prevWifiRemember(const char *, const char *, const char *) { g_rem++; }
static struct {
  int softAPgetStationNum() { return g_stations; }
  int scanComplete() { return g_scan; }
  String SSID() { return String(g_ssid); } String psk() { return String(g_psk); }
  void persistent(bool p) { g_persist = p; }
  void begin(const char *s, const char *p) { g_begins++; g_lastBegin = std::string(s ? s : "") + "/" + (p ? p : ""); }
  void begin(const char *s, const char *p, int, const uint8_t *, bool) {
    if (g_persist) { g_sdkWrites++; g_flashSsid = s ? s : ""; }
    else { g_ramRestores++; }
  }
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
static void reset() { g_ms = 1000; g_stations = g_begins = g_disc = g_restarts = g_sdkWrites = g_rem = g_ramRestores = 0;
  g_scan = WIFI_SCAN_FAILED; g_up = false; g_persist = true; g_lastBegin = ""; g_flashSsid = "";
  g_ssid = "casa"; g_psk = "senha-de-teste"; memset(g_slots, 0, sizeof g_slots);
  portalTryAt = 0; portalTrySlot = -1; portalNextSlot = -1; portalRetryAt = portalIdleAt = g_ms | 1; }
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
  // nada salvo (nem SDK nem PrevWifi): nunca reinicia
  reset(); g_ssid = ""; run(7300000); CHECK(g_restarts == 0, "reiniciou sem rede salva");
  // alterna entre a rede do SDK e uma vaga PrevWifi salva, sem gravar flash quando falha e promovendo quando conecta
  reset();
  strlcpy(g_slots[0].ssid, "cafe", sizeof g_slots[0].ssid);
  strlcpy(g_slots[0].psk, "cafe1234", sizeof g_slots[0].psk);
  run(90200); CHECK(g_begins == 1 && g_lastBegin == "casa/senha-de-teste" && g_sdkWrites == 0, "1ª tentativa vai na do SDK (%s)", g_lastBegin.c_str());
  run(30200); CHECK(g_disc == 1 && g_sdkWrites == 0, "falhou SDK sem gravar flash");
  run(90200); CHECK(g_begins == 2 && g_lastBegin == "cafe/cafe1234" && !g_persist && g_sdkWrites == 0, "2ª tentativa vai na vaga salva (%s)", g_lastBegin.c_str());
  run(30200); CHECK(g_disc == 2 && g_ramRestores == 1 && g_sdkWrites == 0, "falha na vaga salva restaura RAM sem gravar flash");
  // na próxima volta pela vaga salva, se conectar, grava no SDK e chama prevWifiRemember
  run(90200); CHECK(g_begins == 3 && g_lastBegin == "casa/senha-de-teste", "3ª tentativa volta para SDK");
  run(30200);
  run(90200); CHECK(g_begins == 4 && g_lastBegin == "cafe/cafe1234", "4ª tentativa volta para cafe");
  g_up = true; run(100);
  CHECK(g_sdkWrites == 1 && g_flashSsid == "cafe" && g_rem == 1 && !g_persist && g_restarts == 1, "conectando na vaga salva promove ao SDK e reinicia");
  // SDK vazio com vaga PrevWifi preenchida: tenta aos 90 s e reinicia em 60 min
  reset(); g_ssid = "";
  strlcpy(g_slots[1].ssid, "trabalho", sizeof g_slots[1].ssid);
  strlcpy(g_slots[1].psk, "trab1234", sizeof g_slots[1].psk);
  run(90200); CHECK(g_begins == 1 && g_lastBegin == "trabalho/trab1234", "SDK vazio ainda tenta PrevWifi");
  run(30200); run(3590000); CHECK(g_restarts >= 1, "SDK vazio com PrevWifi reinicia após 60 min ocioso");
  if (falhas) return 1;
  printf("portal_retry: AP sem reinício por tempo; tentativa a cada 90 s alternando rede atual e conhecidas só na RAM, promove ao conectar, reinício só depois de 60 min com o AP vazio\\n");
  return 0;
}
`);
