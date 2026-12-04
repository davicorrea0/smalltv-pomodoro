// Conexão do boot (connectStored + waitWifi, código real de modulos/web_portal.cpp) com um SDK de mentira.
// Caso da issue #44: o SDK pode ficar fora de STATION_GOT_IP com a estação já com IP e a rede funcionando (diag.rssi = 0
// com painel e NTP respondendo): vale o IP, e o boot.wf ganha + 8 para o relato seguinte mostrar que aconteceu.
// Desde a 1.26.10 (issue #250) o caminho é o do smalltv-mod: rádio em 11n e 20,5 dBm antes de tudo (o modo só é gravado se
// mudou), varredura, um begin(ssid, senha) do zero e um prazo só; sem rede, o portal abre depois dele.
// Uso: node wifi_ip_test.cjs saida.cpp (o sim/testes.sh compila e roda).
const fs = require('fs');
const source = require('./fonte.cjs');
const out = process.argv[2];
if (!out) throw Error('uso: node wifi_ip_test.cjs saida.cpp');
const a = source.indexOf('static bool wifiUp()'), b = source.indexOf('\n}', source.indexOf('bool connectStored(uint32_t timeoutMs) {'));
if (a < 0 || b < 0) throw Error('não achei wifiUp/connectStored');
if (!source.slice(a, b).includes('static void wifiRadioDefaults()')) throw Error('wifiRadioDefaults precisa ficar entre wifiUp e connectStored');
const corpo = source.slice(a, b + 2).replace(/^static bool bootWifiIpOnly = false;.*$/m, '');
fs.writeFileSync(out, `#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <algorithm>
using std::min;
struct String { std::string s; String() {} String(const char *p) : s(p) {} const char *c_str() const { return s.c_str(); }
  unsigned length() const { return s.size(); } const char *begin() const { return s.data(); } const char *end() const { return s.data() + s.size(); } };
enum { WL_IDLE_STATUS = 0, WL_CONNECTED = 3, WL_DISCONNECTED = 7 };
enum { WIFI_STA = 1 };
enum { WIFI_PHY_MODE_11B = 1, WIFI_PHY_MODE_11G = 2, WIFI_PHY_MODE_11N = 3 };
static uint32_t g_ms = 1000;            // millis()
static int g_begins = 0;                // quantos WiFi.begin() o boot fez
static uint32_t g_beginAt = 0;          // quando foi o último
static bool g_pre = false;              // o SDK já tinha conectado sozinho antes do connectStored
static const char *g_ssid = "casa";     // rede salva no SDK ("" = nenhuma)
static int g_phy = WIFI_PHY_MODE_11N, g_phyWrites = 0, g_scans = 0, g_scanBefore = 0, g_phyBefore = 0;
static float g_tx = 0;
// roteiro do SDK de mentira: em quanto tempo depois do begin chegam o estado GOT_IP e o IP (0 = nunca)
static uint32_t g_got, g_ip;
static uint32_t since() { return g_ms - g_beginAt; }
struct IpStub { bool v; bool isSet() const { return v; } };
static struct {
  int status() { return g_pre || (g_begins && g_got && since() >= g_got) ? WL_CONNECTED : WL_DISCONNECTED; }
  bool isConnected() { return status() == WL_CONNECTED; }
  IpStub localIP() { return {g_pre || (g_begins && g_ip && since() >= g_ip)}; }
  void mode(int) {} void hostname(const char *) {} void persistent(bool) {}
  int getPhyMode() { return g_phy; }
  void setPhyMode(int m) { if (m != g_phy) g_phyWrites++; g_phy = m; }  // o SDK grava a flash quando o modo muda
  void setOutputPower(float d) { g_tx = d; }
  int scanNetworks() { g_scans++; g_ms += 2000; return 3; } void scanDelete() {}
  String SSID() { return String(g_ssid); } String psk() { return String("segredo-de-teste"); }
  void note() { g_begins++; g_beginAt = g_ms; g_scanBefore = g_scans; g_phyBefore = g_tx > 20 && g_phy == WIFI_PHY_MODE_11N; }
  void begin() { note(); }
  void begin(const char *, const char *) { note(); }
} WiFi;
uint32_t millis() { return g_ms; }
void delay(uint32_t ms) { g_ms += ms; }
static int g_anim = 0; void bootAnim(uint8_t) { g_anim++; }
static char netName[16] = "smalltv-abcd";
static bool wifiHarden() { return false; }
static uint8_t bootWifiPath = 0, wifiLastReason = 201, wifiNormalReason = 0;
static bool bootWifiIpOnly = false;
${corpo}
static int falhas = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FALHOU %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\\n"); falhas++; } } while (0)
struct Caso { const char *nome; const char *ssid; bool pre; int phy0; uint32_t got, ip; bool ok; uint8_t wf; uint32_t maxMs; int begins; };
int main() {
  const Caso casos[] = {
    // nome, rede salva, SDK já conectado, modo do rádio antes, GOT_IP/IP depois do begin, resultado, wf, tempo máximo, begins
    {"normal: conecta (IP um instante antes do GOT_IP)", "casa", false, WIFI_PHY_MODE_11N, 3000, 2900, true, 1, 1000 + 2000 + 3100, 1},
    {"issue #44: o SDK não diz GOT_IP com IP", "casa", false, WIFI_PHY_MODE_11N, 0, 2500, true, 1 | 8, 2000 + 3600, 1},
    {"vindo da 1.26.9 com o rádio em 11g: volta ao 11n uma vez", "casa", false, WIFI_PHY_MODE_11G, 2000, 1900, true, 1, 2000 + 2100, 1},
    {"o SDK já tinha conectado", "casa", true, WIFI_PHY_MODE_11N, 0, 0, true, 2, 10, 0},
    {"sem rede no ar: portal depois do prazo, um begin só", "casa", false, WIFI_PHY_MODE_11N, 0, 0, false, 1, 2000 + 30100, 1},
    {"sem rede salva: begin() e prazo", "", false, WIFI_PHY_MODE_11N, 0, 0, false, 0, 30100, 1},
  };
  for (const Caso &c : casos) {
    g_ms = 1000; g_begins = 0; g_beginAt = 0; g_pre = c.pre; g_ssid = c.ssid; g_phy = c.phy0; g_phyWrites = 0; g_scans = 0;
    g_scanBefore = 0; g_phyBefore = 0; g_tx = 0; g_got = c.got; g_ip = c.ip;
    bootWifiPath = 0; bootWifiIpOnly = false; wifiNormalReason = 0;
    uint32_t t0 = g_ms;
    bool ok = connectStored(30000);
    uint32_t used = g_ms - t0;
    CHECK(ok == c.ok, "%s: connectStored = %d", c.nome, ok);
    CHECK(bootWifiPath == c.wf, "%s: wf = %u, esperado %u", c.nome, bootWifiPath, c.wf);
    CHECK(used <= c.maxMs, "%s: levou %u ms (máximo %u)", c.nome, used, c.maxMs);
    CHECK(g_begins == c.begins, "%s: %d begin(), esperado %d", c.nome, g_begins, c.begins);
    CHECK(g_phy == WIFI_PHY_MODE_11N && g_tx > 20, "%s: rádio em 11n e 20,5 dBm", c.nome);
    CHECK(g_phyWrites == (c.phy0 != WIFI_PHY_MODE_11N), "%s: %d gravações do modo do rádio", c.nome, g_phyWrites);
    if (c.begins && c.ssid[0]) CHECK(g_scanBefore == 1 && g_phyBefore, "%s: varredura e rádio antes do begin", c.nome);
    CHECK(wifiNormalReason == (ok ? 0 : 201), "%s: wfr0 = %u", c.nome, wifiNormalReason);
  }
  if (falhas) return 1;
  printf("wifi_ip: caminho do smalltv-mod (11n e 20,5 dBm antes, varredura, um begin, um prazo), IP sem GOT_IP marca wf + 8, modo do rádio gravado só se mudou\\n");
  return 0;
}
`);
