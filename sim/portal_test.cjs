// Portal de Wi-Fi: compila os handlers REAIS de GET / e POST /save (extraídos do fonte) com dublês do servidor e do Wi-Fi,
// e confere o HTML (lista de redes visível, escapes, varredura em andamento, sem rede, três idiomas) e a gravação.
const fs = require('fs'), path = require('path');
const source = require('./fonte.cjs');
function between(a, b, from = 0) {
  const i = source.indexOf(a, from), j = source.indexOf(b, i + a.length);
  if (i < 0 || j < 0) throw Error('não achei: ' + a + ' ... ' + b);
  return source.slice(i, j);
}
const helpers = between('static void htmlEscapeAppend(', '\n}\n') + '\n}\n' + between('static void addTr(', 'void startPortal() {');   // htmlEscapeAppend, addTr, ADD_TR, PORTAL_HEAD
const whyNote = between('void portalWhyNote(String &c) {', '\n}\n') + '\n}\n';   // frase do motivo da última falha (código real)
const secBody = between('void secHeaders() {', '\n}') + '\n}';
const pageLangStruct = between('struct PageLang {', '\n};') + '\n};';
const startPortal = source.indexOf('void startPortal() {');
const indexBody = between('server.on("/", HTTP_GET, [] {\n', '\n  });\n  server.on("/scan"', startPortal).replace(/^server\.on\("\/", HTTP_GET, \[\] \{\n/, '');
const saveBody = between('server.on("/save", HTTP_POST, [] {\n', '\n  });\n  // qualquer outro', startPortal).replace(/^server\.on\("\/save", HTTP_POST, \[\] \{\n/, '');
// o pageLang real devolve inglês (1) para alemão e russo: a página do portal e da recuperação ainda não tem esses textos
if (!source.includes('uint8_t pageLang() {\n  if (cfg.lang >= 3) return 1;')) throw Error('pageLang precisa devolver inglês para lang 3, 4 e 5');
const wifiFallbackHeader = path.relative(path.dirname(path.resolve(process.argv[2] || '.')), path.resolve(__dirname, '../smalltv-pomodoro/wifi_fallback.h')).split(path.sep).join('/');
const out = process.argv[2];
if (!out) throw Error('output.cpp required');
const header = path.relative(path.dirname(path.resolve(out)), path.resolve(__dirname, '../smalltv-pomodoro/security.h')).replaceAll('\\', '/');
fs.writeFileSync(out, `#include "${header}"
#include <string>
#include <cstring>
#include <vector>
#include <map>
#include <cassert>
#include <cstdio>
#include "${wifiFallbackHeader}"
#define F(s) (s)
#define FPSTR(s) (s)
#define PSTR(s) (s)
#define PROGMEM
typedef const char *PGM_P;
struct String : std::string {
 using std::string::string; using std::string::operator=;
 String(const std::string &s) : std::string(s) {}
 void reserve(size_t n) { std::string::reserve(n); }
 size_t length() const { return size(); }
 String &operator+=(int v) { append(std::to_string(v)); return *this; }
 using std::string::operator+=;
};
#define strlcpy(d, s, n) (snprintf((d), (n), "%s", (s)))
const int CONTENT_LENGTH_UNKNOWN = -1, WIFI_SCAN_RUNNING = -1, WIFI_SCAN_FAILED = -2;
static uint8_t uiLang = 0, browserLang = 0;
uint8_t pageLang() { return browserLang; }
String formTokenField() { return "<input type=hidden name=csrf value=\\"tok\\">"; }
static std::vector<std::string> chunks, heapChunks, calls;
static std::map<std::string, std::string> headers, args;
static int status = 0;
struct { void sendHeader(const String &k, const String &v) { headers[k] = v; }
 void setContentLength(int) { calls.push_back("len"); }
 void send(int code, const char *, const char *body) { status = code; calls.push_back(std::string("send:") + body); }
 void send(int code, const char *t, const String &body) { send(code, t, body.c_str()); }
 void sendContent(const String &c) { chunks.push_back(c); heapChunks.push_back(c); }
 void sendContent_P(PGM_P p) { chunks.push_back(p); }
 String arg(const char *k) { return args[k]; } } server;
struct {
 int8_t state = WIFI_SCAN_FAILED; std::vector<std::pair<std::string, int>> nets;
 int scanComplete() { return state; }
 String SSID(int i) { return nets[i].first; }
 int RSSI(int i) { return nets[i].second; }
 void setAutoReconnect(bool b) { calls.push_back(b ? "ar1" : "ar0"); }
 void persistent(bool b) { calls.push_back(b ? "p1" : "p0"); }
 void begin(const char *s, const char *p) { calls.push_back(std::string("begin:") + s + "/" + p); }
} WiFi;
bool formOk() { return true; }
bool deny() { calls.push_back("deny"); return false; }
static std::string g_oldSsid, g_oldPsk;
static std::map<std::string, std::string> g_savedMap;
static std::vector<std::string> g_rem;
static void wipeMem(void *p, size_t n) { volatile uint8_t *b = (volatile uint8_t *)p; while (n--) *b++ = 0; }
static void readDefaultWifi(char *sOut, size_t sCap, char *pOut, size_t pCap) {
 strlcpy(sOut, g_oldSsid.c_str(), sCap);
 strlcpy(pOut, g_oldPsk.c_str(), pCap);
}
static bool prevWifiGet(const char *name, char *pOut, size_t pCap) {
 auto it = g_savedMap.find(name ? name : "");
 if (it == g_savedMap.end()) return false;
 strlcpy(pOut, it->second.c_str(), pCap);
 return true;
}
static void prevWifiRemember(const char *old, const char *oldPsk, const char *nowCur) {
 g_rem.push_back(std::string(old ? old : "") + "/" + (oldPsk ? oldPsk : "") + "->" + (nowCur ? nowCur : ""));
}
void delay(int) {}
void safeRestart() { calls.push_back("restart"); }
${pageLangStruct}
${helpers}
static uint8_t wifiLastReason = 0, wifiNormalReason = 0;
${whyNote}
${secBody}
void index() {
${indexBody}
}
void save() {
${saveBody}
}
static std::string page() { std::string s; for (auto &c : chunks) s += c; return s; }
static bool has(const std::string &s, const char *p) { return s.find(p) != std::string::npos; }
static void get() { chunks.clear(); heapChunks.clear(); calls.clear(); headers.clear(); status = 0; index(); }
int main() {
 for (uint8_t l = 0; l < 5; l++) {  // idioma da página: o do navegador (3 alemão e 4 russo usam inglês); o da tela volta ao fim
  uiLang = 0; browserLang = l; WiFi.state = WIFI_SCAN_RUNNING; WiFi.nets.clear(); get();
  std::string p = page();
  assert(uiLang == 0 && status == 200 && headers["Cache-Control"] == "no-store");
  assert(headers["X-Content-Type-Options"] == "nosniff" && headers["X-Frame-Options"] == "DENY" && headers["Referrer-Policy"] == "no-referrer");
  assert(calls.size() == 2 && calls[0] == "len" && calls[1] == "send:" && chunks.back().empty() && chunks[chunks.size() - 2].size() > 0 && has(p, "<form method=post action=/save>"));
  assert(has(p, l == 0 ? "Procurando redes" : l == 2 ? "Buscando redes" : "Looking for networks"));
  assert(has(p, "setTimeout") && !has(p, "type=radio") && has(p, "name=h") && has(p, "name=csrf") && has(p, "href=/scan"));
  WiFi.state = WIFI_SCAN_FAILED; get(); p = page();  // varredura que falhou, ou nenhuma rede: avisa e lembra os 2,4 GHz
  assert(has(p, "2,4 GHz") || has(p, "2.4 GHz")); assert(!has(p, "setTimeout") && !has(p, "type=radio") && has(p, "href=/scan"));
  assert(has(p, l == 0 ? "Atualizar lista" : l == 2 ? "Actualizar lista" : "Refresh list") && has(p, l == 0 ? "Senha" : l == 2 ? "Contrase&ntilde;a" : "Password"));
  WiFi.state = 0; get(); assert(has(page(), "2,4 GHz") || has(page(), "2.4 GHz"));
 }
 // motivo da última falha (diag.wfr) em palavras, nos três idiomas; sem motivo, nada
 for (uint8_t l = 0; l < 3; l++) {
  browserLang = l; WiFi.state = 0;
  wifiLastReason = 0; get(); assert(!has(page(), "(Wi-Fi "));
  wifiLastReason = 202; get(); std::string p = page(); assert(has(p, "(Wi-Fi 202)") && has(p, l == 0 ? "PMF obrigat" : l == 2 ? "PMF obligatorio" : "required PMF") && has(p, "<form method=post action=/save>"));
  wifiLastReason = 201; get(); p = page(); assert(has(p, "(Wi-Fi 201)") && has(p, l == 0 ? "n&atilde;o encontrou" : l == 2 ? "no encontr" : "could not find"));
  wifiLastReason = 203; get(); assert(has(page(), "(Wi-Fi 203)") && has(page(), l == 0 ? "recusou o rel" : l == 2 ? "rechaz" : "refused the clock"));
  wifiLastReason = 200; get(); assert(has(page(), "(Wi-Fi 200)"));
 }
 wifiNormalReason = 201; wifiLastReason = 202; WiFi.state = 0; browserLang = 0; get();
 { std::string q = page(); assert(has(q, "(Wi-Fi 202)") && has(q, "PMF obrigat") && !has(q, "11g")); }  // a frase segue a última tentativa (portal tenta de novo em segundo plano)
 wifiNormalReason = 0; wifiLastReason = 0;
 browserLang = 0;
 WiFi.state = 5; WiFi.nets = {{"casa", -70}, {"", -30}, {"bar<&\\"x\\">", -50}, {"casa", -60}, {"longe", -90}}; get();
 std::string p = page();
 assert(!has(p, "setTimeout") && has(p, "Escolha a sua rede") && !has(p, "datalist") && !has(p, "Nenhuma rede"));
 size_t a = p.find("value=\\"bar&lt;&amp;&quot;x&quot;&gt;\\"><span class=nm>bar&lt;&amp;&quot;x&quot;&gt;</span>"), b = p.find("value=\\"casa\\"><span class=nm>casa</span>"), c = p.find("value=\\"longe\\"><span class=nm>longe</span>");
 assert(a != std::string::npos && b != std::string::npos && c != std::string::npos && a < b && b < c);  // mais forte primeiro, sem escapar errado
 assert(has(p, "class=\\"sig s4\\"") && has(p, "class=\\"sig s1\\""));  // barras de sinal por RSSI (-50/-60 -> 4, -90 -> 1)
 assert(has(p, "type=button class=olho") && has(p, "id=wfpw") && has(p, "after(w)"));  // mostrar/ocultar senha e abrir senha embaixo da rede clicada
 assert(p.find("value=\\"casa\\"", b + 1) == std::string::npos && !has(p, "value=\\"\\""));  // sem repetida nem oculta
 assert(has(p, "<input type=radio name=s value=\\"casa\\">") && has(p, "name=s value"));
 WiFi.state = 40; WiFi.nets.clear(); for (int i = 0; i < 40; i++) WiFi.nets.push_back({"rede" + std::to_string(i), -30 - i}); get(); p = page();
 int radios = 0; for (size_t i = 0; (i = p.find("type=radio", i)) != std::string::npos; i++) radios++;
 assert(radios == 12 && has(p, "rede0\\"") && has(p, "rede11\\"") && !has(p, "rede12\\""));  // no máximo 12
 for (size_t i = 0; i + 1 < heapChunks.size(); i++) assert(heapChunks[i].size() < 1100);  // em partes na RAM (CSS sai da flash via sendContent_P)
 assert(chunks.size() > 3 && chunks.back().empty());
 // POST /save: o nome digitado vale mais que a rede marcada; sem nome não grava nem reinicia
 auto post = [](const char *h, const char *s, const char *pass) { calls.clear(); g_rem.clear(); args = {{"h", h}, {"s", s}, {"p", pass}}; save(); };
 g_oldSsid = "Antiga"; g_oldPsk = "pass1234"; g_savedMap.clear();
 post("Oculta", "Casa", "segredo12"); assert(status == 200);
 assert(calls.size() >= 6 && calls[1] == "ar1" && calls[2] == "p1" && calls[3] == "begin:Oculta/segredo12" && calls[4] == "p0" && calls[5] == "restart");  // política volta ao padrão antes de gravar, persistent volta a desligar
 assert(has(calls[0], ">Oculta</p>"));
 assert(g_rem.size() == 1 && g_rem[0] == "Antiga/pass1234->Oculta");
 post("<img&>", "", "x"); assert(status == 200 && has(calls[0], ">&lt;img&amp;&gt;</p>"));
 g_savedMap["Casa"] = "salva123";
 post("", "Casa", ""); assert(status == 200 && calls[3] == "begin:Casa/salva123" && calls[4] == "p0" && calls[5] == "restart");
 post("", "Aberta", ""); assert(status == 200 && calls[3] == "begin:Aberta/" && calls[4] == "p0" && calls[5] == "restart");
 post("", "", "x"); assert(status == 400 && calls.size() == 1 && has(calls[0], "send:") && !has(calls[0], "begin"));
 post("", std::string(33, 'a').c_str(), "x"); assert(status == 400 && calls.size() == 1);
 post(std::string(32, 'a').c_str(), "", "x"); assert(status == 200 && calls[3].rfind("begin:", 0) == 0);
 for (uint8_t l = 0; l < 5; l++) { browserLang = l; uiLang = 0; post("", "", ""); assert(uiLang == 0 && has(calls[0], l == 0 ? "Escolha uma rede" : l == 2 ? "Elige una red" : "Pick a network")); }
 puts("portal: lista visível, varredura assíncrona, escapes, idiomas, preservação da rede anterior e gravação ok");
}
`);
