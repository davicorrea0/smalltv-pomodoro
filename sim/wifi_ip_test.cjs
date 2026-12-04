// Conexão do boot (connectStored + waitWifi + connectPrev) e troca de rede pelo painel (wifiTryNew), código real de
// modulos/web_portal.cpp, com um SDK de mentira que separa a rede gravada (flash) da rede da RAM.
// Caso da issue #44: o SDK pode ficar fora de STATION_GOT_IP com a estação já com IP e a rede funcionando (diag.rssi = 0
// com painel e NTP respondendo): vale o IP, e o boot.wf ganha + 8 para o relato seguinte mostrar que aconteceu.
// Desde a 1.26.10 (issue #250) o caminho é o do smalltv-mod: rádio em 11n e 20,5 dBm antes de tudo (o modo só é gravado se
// mudou), varredura, um begin(ssid, senha) do zero e um prazo só. Rede anterior (PrevWifi na EEPROM): a troca pelo painel
// guarda a que estava gravada; no boot, sem a atual, a anterior tem o mesmo prazo e, conectando, as duas trocam de lugar
// (boot.wf + 32). Sem nenhuma das duas, o portal abre depois.
// Uso: node wifi_ip_test.cjs saida.cpp (o sim/testes.sh compila e roda).
const fs = require('fs');
const source = require('./fonte.cjs');
const out = process.argv[2];
if (!out) throw Error('uso: node wifi_ip_test.cjs saida.cpp');
const a = source.indexOf('static bool wifiUp()'), b = source.indexOf('\n}', source.indexOf('bool connectStored(uint32_t timeoutMs) {'));
if (a < 0 || b < 0) throw Error('não achei wifiUp/connectStored');
if (!source.slice(a, b).includes('static void wifiRadioDefaults()')) throw Error('wifiRadioDefaults precisa ficar entre wifiUp e connectStored');
if (!source.slice(a, b).includes('static bool connectPrev(')) throw Error('connectPrev precisa ficar entre wifiUp e connectStored');
const corpo = source.slice(a, b + 2).replace(/^static bool bootWifiIpOnly = false;.*$/m, '');
const ta = source.indexOf('void wifiTryNew(const String &ssid, const String &psk) {');
if (ta < 0) throw Error('não achei wifiTryNew');
const tryNew = source.slice(ta, source.indexOf('\n}', ta) + 2);
const linha = (re) => { const m = source.match(re); if (!m) throw Error('não achei ' + re); return m[0]; };
const prevStruct = linha(/^struct PrevWifi \{.*\};$/m), prevMagic = linha(/^const uint32_t PREVW_MAGIC = .*;/m);
fs.writeFileSync(out, `#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>
#include <algorithm>
using std::min;
struct String { std::string s; String() {} String(const char *p) : s(p) {} const char *c_str() const { return s.c_str(); }
  unsigned length() const { return s.size(); } const char *begin() const { return s.data(); } const char *end() const { return s.data() + s.size(); }
  bool operator==(const char *p) const { return s == p; } bool operator!=(const char *p) const { return s != p; }
  bool operator==(const String &o) const { return s == o.s; } };
enum { WL_IDLE_STATUS = 0, WL_CONNECTED = 3, WL_DISCONNECTED = 7 };
enum { WIFI_STA = 1 };
enum { WIFI_PHY_MODE_11B = 1, WIFI_PHY_MODE_11G = 2, WIFI_PHY_MODE_11N = 3 };
${prevStruct}
${prevMagic}
const int PREVW_OFF = 460;  // app.h confere com static_assert
static uint8_t g_ee[PREVW_OFF + sizeof(PrevWifi)];
static int g_commits = 0;
static struct {
  template <class T> void get(int at, T &v) { memcpy(&v, g_ee + at, sizeof v); }
  template <class T> void put(int at, const T &v) { memcpy(g_ee + at, &v, sizeof v); }
  void commit() { g_commits++; }
} EEPROM;
static size_t test_strlcpy(char *d, const char *s, size_t n) { size_t l = strlen(s); if (n) { size_t c = l < n - 1 ? l : n - 1; memcpy(d, s, c); d[c] = 0; } return l; }
#define strlcpy test_strlcpy
static uint32_t g_ms = 1000;            // millis()
static int g_begins = 0;                // quantos WiFi.begin() que associam
static uint32_t g_beginAt = 0;          // quando foi o último
static bool g_pre = false;              // o SDK já tinha conectado sozinho antes do connectStored
static std::string g_flashSsid, g_flashPsk, g_ramSsid, g_ramPsk;  // rede gravada (flash) e da RAM
static std::string g_air;               // redes no ar, ",nome:senha," (a senha tem de bater)
static std::string g_cur;               // rede do último begin que associa ("" depois do disconnect)
static int g_sdkWrites = 0;             // gravações da rede na flash do SDK
static bool g_persist = false, g_restarted = false;
static int g_phy = WIFI_PHY_MODE_11N, g_phyWrites = 0, g_scans = 0, g_scanBefore = 0, g_phyBefore = 0;
static float g_tx = 0;
// roteiro do SDK de mentira: em quanto tempo depois do begin chegam o estado GOT_IP e o IP (0 = nunca), se a rede está no ar
static uint32_t g_got, g_ip;
static uint32_t since() { return g_ms - g_beginAt; }
static uint8_t bootWifiPath = 0, wifiLastReason = 201, wifiNormalReason = 0;
static bool onAir() { return g_cur.size() && g_air.find("," + g_cur + ":" + g_ramPsk + ",") != std::string::npos; }
struct IpStub { bool v; bool isSet() const { return v; } };
static struct {
  int status() { return g_pre || (g_begins && onAir() && g_got && since() >= g_got) ? WL_CONNECTED : WL_DISCONNECTED; }
  bool isConnected() { return status() == WL_CONNECTED; }
  IpStub localIP() { return {g_pre || (g_begins && onAir() && g_ip && since() >= g_ip)}; }
  void mode(int) {} void hostname(const char *) {} void persistent(bool p) { g_persist = p; }
  int getPhyMode() { return g_phy; }
  void setPhyMode(int m) { if (m != g_phy) g_phyWrites++; g_phy = m; }  // o SDK grava a flash quando o modo muda
  void setOutputPower(float d) { g_tx = d; }
  int scanNetworks() { g_scans++; g_ms += 2000; return 3; } void scanDelete() {}
  String SSID() { return String(g_ramSsid.c_str()); } String psk() { return String(g_ramPsk.c_str()); }
  void note() { g_begins++; g_beginAt = g_ms; g_scanBefore = g_scans; g_phyBefore = g_tx > 20 && g_phy == WIFI_PHY_MODE_11N;
    // motivo com que esta rede vai falhar: no ar com outra senha = 15 (handshake), fora do ar = 201 (sem AP)
    if (g_cur.size() && !onAir()) wifiLastReason = g_air.find("," + g_cur + ":") != std::string::npos ? 15 : 201; }
  void cfg(const char *s, const char *p) { g_ramSsid = s; g_ramPsk = p; if (g_persist) { g_flashSsid = s; g_flashPsk = p; g_sdkWrites++; } }
  void begin() { g_cur = g_ramSsid; note(); }
  void begin(const char *s, const char *p) { cfg(s, p); g_cur = s; g_pre = false; note(); }
  void begin(const char *s, const char *p, int, const uint8_t *, bool connect) { cfg(s, p); if (connect) { g_cur = s; note(); } }
  void disconnect(bool, bool) { g_cur = ""; g_pre = false; }
} WiFi;
struct station_config { uint8_t ssid[32]; uint8_t password[64]; };
static bool wifi_station_get_config_default(station_config *c) {
  memset(c, 0, sizeof *c);
  memcpy(c->ssid, g_flashSsid.data(), std::min(g_flashSsid.size(), sizeof c->ssid));
  memcpy(c->password, g_flashPsk.data(), std::min(g_flashPsk.size(), sizeof c->password));
  return true;
}
uint32_t millis() { return g_ms; }
void delay(uint32_t ms) { g_ms += ms; }
static int g_anim = 0; void bootAnim(uint8_t) { g_anim++; }
static void message(const char *, const char *, const char *) {}
static const char *tr(const char *p, const char *, const char *) { return p; }
static void safeRestart() { g_restarted = true; }
static char netName[16] = "smalltv-abcd";
static bool wifiHarden() { return false; }
static bool bootWifiIpOnly = false;
${corpo}
${tryNew}
static int falhas = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FALHOU %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\\n"); falhas++; } } while (0)
static void reset(const char *flashSsid, const char *flashPsk, const char *air, uint32_t got, uint32_t ip) {
  g_ms = 1000; g_begins = 0; g_beginAt = 0; g_pre = false; g_flashSsid = g_ramSsid = flashSsid; g_flashPsk = g_ramPsk = flashPsk;
  g_air = std::string(",") + air + ","; g_cur = ""; g_sdkWrites = 0; g_persist = false; g_restarted = false; g_commits = 0;
  g_phy = WIFI_PHY_MODE_11N; g_phyWrites = 0; g_scans = 0; g_scanBefore = 0; g_phyBefore = 0; g_tx = 0; g_got = got; g_ip = ip;
  bootWifiPath = 0; bootWifiIpOnly = false; wifiNormalReason = 0; wifiLastReason = 201;
}
static void setPrev(const char *s, const char *p) {
  PrevWifi r; memset(&r, 0, sizeof r); r.magic = PREVW_MAGIC; strlcpy(r.ssid, s, sizeof r.ssid); strlcpy(r.psk, p, sizeof r.psk);
  EEPROM.put(PREVW_OFF, r);
}
static bool prevIs(const char *s, const char *p) {
  PrevWifi r; EEPROM.get(PREVW_OFF, r);
  return r.magic == PREVW_MAGIC && !strcmp(r.ssid, s) && !strcmp(r.psk, p);
}
static bool prevZero() { for (size_t i = 0; i < sizeof(PrevWifi); i++) if (g_ee[PREVW_OFF + i]) return false; return true; }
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
    memset(g_ee, 0, sizeof g_ee);
    reset(c.ssid, "senha-de-teste-1", "casa:senha-de-teste-1", c.got, c.ip);
    g_pre = c.pre; g_phy = c.phy0;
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
    CHECK(g_sdkWrites == 0 && g_commits == 0 && !g_persist, "%s: o boot sem rede anterior não grava nada", c.nome);
  }

  // ---- rede anterior: troca pelo painel ----
  // casa -> hotspot pelo painel: a casa (lida da flash do SDK) vira a anterior, uma gravação na EEPROM
  memset(g_ee, 0, sizeof g_ee);
  reset("casa", "senha-de-teste-1", "casa:senha-de-teste-1,hotspot:senha-de-teste-2", 2000, 1900);
  g_ramSsid = "outra-da-ram"; g_ramPsk = "x";  // a RAM não é a gravada: tem de valer a da flash
  wifiTryNew(String("hotspot"), String("senha-de-teste-2"));
  CHECK(g_flashSsid == "hotspot" && g_flashPsk == "senha-de-teste-2", "troca: hotspot gravado no SDK (%s)", g_flashSsid.c_str());
  CHECK(prevIs("casa", "senha-de-teste-1"), "troca: a casa virou a anterior");
  CHECK(g_commits == 1 && g_sdkWrites == 1 && g_restarted, "troca: %d gravações na EEPROM, %d no SDK, reinício %d", g_commits, g_sdkWrites, g_restarted);
  // mesma rede com senha nova: nada de rede anterior (seria a mesma)
  memset(g_ee, 0, sizeof g_ee);
  reset("casa", "senha-de-teste-1", "casa:senha-de-teste-3", 2000, 1900);
  wifiTryNew(String("casa"), String("senha-de-teste-3"));
  CHECK(g_flashPsk == "senha-de-teste-3" && prevZero() && g_commits == 0, "mesmo nome: senha nova gravada, sem rede anterior");
  // a nova não conecta: nada muda (nem o SDK nem a anterior que já existia)
  memset(g_ee, 0, sizeof g_ee);
  setPrev("trabalho", "senha-de-teste-4");
  reset("casa", "senha-de-teste-1", "casa:senha-de-teste-1", 2000, 1900);
  wifiTryNew(String("hotspot"), String("senha-de-teste-2"));
  CHECK(g_flashSsid == "casa" && prevIs("trabalho", "senha-de-teste-4") && g_commits == 0 && g_sdkWrites == 0 && g_restarted, "troca falhou: nada gravado");
  // sem rede gravada antes (veio do portal sem rede): a nova é gravada, a anterior fica como estava
  memset(g_ee, 0, sizeof g_ee);
  reset("", "", "hotspot:senha-de-teste-2", 2000, 1900);
  wifiTryNew(String("hotspot"), String("senha-de-teste-2"));
  CHECK(g_flashSsid == "hotspot" && prevZero() && g_commits == 0, "sem rede gravada: nenhuma anterior");
  // nome de 32 letras e senha de 64 (sem o zero no fim na configuração do SDK)
  memset(g_ee, 0, sizeof g_ee);
  const std::string n32(32, 'n'), p64(64, 'p');
  reset(n32.c_str(), p64.c_str(), (n32 + ":" + p64 + ",hotspot:senha-de-teste-2").c_str(), 2000, 1900);
  wifiTryNew(String("hotspot"), String("senha-de-teste-2"));
  CHECK(prevIs(n32.c_str(), p64.c_str()), "nome de 32 e senha de 64 guardados inteiros");

  // ---- rede anterior: boot ----
  // o teste do Davi: o hotspot (atual) sumiu, a casa (anterior) está no ar: volta para casa e as duas trocam de lugar
  memset(g_ee, 0, sizeof g_ee);
  setPrev("casa", "senha-de-teste-1");
  reset("hotspot", "senha-de-teste-2", "casa:senha-de-teste-1", 3000, 2900);
  {
    uint32_t t0 = g_ms;
    bool ok = connectStored(30000);
    uint32_t used = g_ms - t0;
    CHECK(ok, "volta: conectou pela anterior");
    CHECK(bootWifiPath == (1 | 32), "volta: wf = %u", bootWifiPath);
    CHECK(used <= 2000 + 30100 + 3100, "volta: levou %u ms", used);
    CHECK(g_begins == 2 && g_cur == "casa", "volta: %d begin(), na %s", g_begins, g_cur.c_str());
    CHECK(g_flashSsid == "casa" && g_flashPsk == "senha-de-teste-1" && g_sdkWrites == 1, "volta: casa gravada no SDK (%d)", g_sdkWrites);
    CHECK(prevIs("hotspot", "senha-de-teste-2") && g_commits == 1, "volta: o hotspot virou a anterior (%d gravações)", g_commits);
    CHECK(!g_persist, "volta: persistent desligado de novo");
    CHECK(wifiNormalReason == 201, "volta: wfr0 = motivo da atual (%u)", wifiNormalReason);
  }
  // nenhuma das duas no ar: portal depois dos dois prazos, nada gravado
  memset(g_ee, 0, sizeof g_ee);
  setPrev("casa", "senha-de-teste-1");
  reset("hotspot", "senha-de-teste-2", "", 3000, 2900);
  {
    uint32_t t0 = g_ms;
    bool ok = connectStored(30000);
    uint32_t used = g_ms - t0;
    CHECK(!ok && g_begins == 2 && used <= 2000 + 60200, "nenhuma: portal depois de %u ms, %d begin()", used, g_begins);
    CHECK(g_sdkWrites == 0 && g_commits == 0 && prevIs("casa", "senha-de-teste-1") && g_flashSsid == "hotspot", "nenhuma: nada gravado");
    CHECK(wifiNormalReason == 201 && bootWifiPath == 1, "nenhuma: wfr0 %u, wf %u", wifiNormalReason, bootWifiPath);
    // o portal tenta a rede da RAM (WiFi.SSID()): tem de ser a atual de novo, não a anterior
    CHECK(g_ramSsid == "hotspot" && g_ramPsk == "senha-de-teste-2" && !g_persist, "nenhuma: a atual voltou para a RAM (%s)", g_ramSsid.c_str());
  }
  // senha da atual errada e a anterior fora do ar: a frase do portal fala da senha da atual (15), não do sumiço da anterior
  memset(g_ee, 0, sizeof g_ee);
  setPrev("casa", "senha-de-teste-1");
  reset("hotspot", "senha-de-teste-2", "hotspot:senha-de-teste-9", 3000, 2900);
  CHECK(!connectStored(30000) && g_begins == 2 && wifiLastReason == 15 && wifiNormalReason == 15, "senha errada: motivo %u / wfr0 %u", wifiLastReason, wifiNormalReason);
  // a atual conecta: a anterior nem é lida
  memset(g_ee, 0, sizeof g_ee);
  setPrev("casa", "senha-de-teste-1");
  reset("hotspot", "senha-de-teste-2", "casa:senha-de-teste-1,hotspot:senha-de-teste-2", 3000, 2900);
  CHECK(connectStored(30000) && g_begins == 1 && g_cur == "hotspot" && g_commits == 0 && g_sdkWrites == 0, "atual no ar: fica nela");
  // anterior com o mesmo nome da atual: não tenta de novo
  memset(g_ee, 0, sizeof g_ee);
  setPrev("casa", "senha-de-teste-9");
  reset("casa", "senha-de-teste-1", "casa:senha-de-teste-9", 3000, 2900);
  CHECK(!connectStored(30000) && g_begins == 1 && g_commits == 0, "mesmo nome: um begin só");
  // registro estragado (sem o zero no fim do nome) ou sem a marca: não vale
  memset(g_ee, 0, sizeof g_ee);
  setPrev("casa", "senha-de-teste-1");
  g_ee[PREVW_OFF + offsetof(PrevWifi, ssid) + sizeof(PrevWifi::ssid) - 1] = 'x';
  reset("hotspot", "senha-de-teste-2", "casa:senha-de-teste-1", 3000, 2900);
  CHECK(!connectStored(30000) && g_begins == 1, "registro estragado: não usado");
  memset(g_ee, 0xFF, sizeof g_ee);  // setor apagado (vindo de uma versão sem o registro)
  reset("hotspot", "senha-de-teste-2", "casa:senha-de-teste-1", 3000, 2900);
  CHECK(!connectStored(30000) && g_begins == 1, "EEPROM apagada: sem rede anterior");

  // ---- esquecer: apaga o registro inteiro, e sem registro não grava ----
  memset(g_ee, 0, sizeof g_ee);
  setPrev("casa", "senha-de-teste-1");
  g_commits = 0;
  CHECK(prevWifiHas(), "diag pw = 1 com rede anterior");
  prevWifiClear();
  CHECK(prevZero() && g_commits == 1 && !prevWifiHas(), "esquecer: registro zerado com uma gravação, diag pw = 0");
  prevWifiClear();
  CHECK(g_commits == 1, "esquecer sem registro: nenhuma gravação");

  if (falhas) return 1;
  printf("wifi_ip: caminho do smalltv-mod (11n e 20,5 dBm antes, varredura, um begin, um prazo), IP sem GOT_IP marca wf + 8, modo do rádio gravado só se mudou; rede anterior guardada na troca, tentada no boot (wf + 32) e trocada de lugar, apagada ao esquecer\\n");
  return 0;
}
`);
