// Servidor web: Wi-Fi, portal de configuração, proteções, envios e rotas /api.
#include "../wifi_fallback.h"
#include "../redes_salvas.h"
#include "../app.h"
#include <bearssl/bearssl_hash.h>
#include <lwip/tcp.h>  // tcp_abort (tcpTwPurge)
#include "../web.h"
#include "../fonts_portal.h"
#include "../appdata.h"
#include "../sessoes.h"

// respostas curtas repetidas nas rotas: um só corpo no binário em vez de três String temporárias em cada uso
static void sendOk() { server.send_P(200, PSTR("text/plain"), PSTR("ok")); }
static void sendCode(int code) { server.send_P(code, PSTR("text/plain"), PSTR("")); }

ESP8266WebServer server(80);

// Respostas JSON grandes usam HTTP em partes: o ESP8266 não precisa manter o documento inteiro em uma
// String contígua no heap. O pedaço vazio no fim fecha a resposta chunked (mesmo padrão de /api/storage).
void jsonBegin() {
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, PSTR("application/json"), "");
}

void jsonFlush(String &chunk) {
  if (!chunk.length()) return;
  server.sendContent(chunk);
  chunk = "";  // conserva a capacidade para o próximo pedaço, sem fragmentar o heap
  yield();
}

void jsonEnd(String &chunk) {
  jsonFlush(chunk);
  server.sendContent("");
}

static uint16_t wifiDowngrades = 0;  // rebaixamentos do Wi-Fi bloqueados desde que ligou (ver wifiGuardLoop)
// Diagnóstico da conexão (issue #250): motivo da última desconexão do SDK (WiFiDisconnectReason; 0 = nenhuma) e quantas
// houve desde que ligou (satura em 255). A saída da nossa própria desconexão (8, ASSOC_LEAVE) não conta.
static uint8_t wifiLastReason = 0, wifiDiscN = 0;
static uint8_t wifiNormalReason = 0;  // motivo com que o connectStored do boot desistiu (0 = conectou); as tentativas do portal mudam só o wifiLastReason
static uint32_t wifiScanAt = 0;  // varredura pedida pelo painel e ainda não servida (0 = nenhuma)

// Formulários HTML puros (configuração e recuperação) levam um código aleatório da sessão: outra página
// pode enviar o formulário, mas não consegue ler o código.
String formToken;

void newFormToken() {
  char token[33];
  snprintf_P(token, sizeof token, PSTR("%08x%08x%08x%08x"), ESP.random(), ESP.random(), ESP.random(), ESP.random());
  formToken = token;
}

String formTokenField() { return String(F("<input type=hidden name=csrf value=\"")) + formToken + "\">"; }

extern "C" char _heap_start[];  // fim do BSS (linker): daqui até o fim da DRAM (0x3FFFC000) é o heap

uint8_t diagWhere = 0;  // o que o laço está fazendo de demorado: 1 clima, 2 aviso (diag.stallAt); 0 = outro

static uint32_t diagStall = 0;  // maior intervalo entre dois laços desde que ligou (ms)

static uint8_t diagStallAt = 0;

// ---------- web ----------
void jsonEscapeAppend(String &o, const char *s, size_t len) {
  for (size_t i = 0; i < len; i++) {
    char c = s[i];
    if (c == '"' || c == '\\') o += '\\';
    if ((uint8_t)c >= 0x20) o += c;
  }
}

void jsonEscapeAppend(String &o, const char *s) {
  jsonEscapeAppend(o, s, strlen(s));
}

static bool safeText(const String &s) { return s.indexOf('"') < 0 && s.indexOf('\\') < 0; }

struct SessoesJson {
  String *json;
  bool primeira;
};

static void sessoesJsonLinha(const SessaoLinha *s, void *contexto) {
  SessoesJson &c = *(SessoesJson *)contexto;
  *c.json += c.primeira ? F("{\"name\":\"") : F(",{\"name\":\"");
  c.primeira = false;
  jsonEscapeAppend(*c.json, s->nome, s->nome_len);
  *c.json += F("\",\"work\":");
  *c.json += s->work;
  *c.json += F(",\"short\":");
  *c.json += s->short_break;
  *c.json += F(",\"long\":");
  *c.json += s->long_break;
  *c.json += F(",\"every\":");
  *c.json += s->every;
  *c.json += F(",\"cycles\":");
  *c.json += s->cycles;
  *c.json += '}';
}

// Devolve também o arquivo vazio como set:1. Só a ausência real vira set:0; uma falha de
// montagem/leitura nunca se disfarça de lista ainda não configurada.
static bool sendSessoes() {
  server.sendHeader("Cache-Control", F("no-store"));
  if (!fsOk) {
    server.send_P(500, PSTR("text/plain"), PSTR("memoria indisponivel"));
    return false;
  }
  if (!LittleFS.exists(F("/sessoes.txt"))) {
    server.send_P(200, PSTR("application/json"), PSTR("{\"set\":0,\"l\":[]}"));
    return true;
  }
  File f = LittleFS.open(F("/sessoes.txt"), "r");
  if (!f) {
    server.send_P(500, PSTR("text/plain"), PSTR("falha de leitura"));
    return false;
  }
  f.setTimeout(0);
  size_t esperado = f.size();
  if (esperado > SESSOES_TEXTO_MAX) {  // arquivo normal tem no máximo 1024: maior que isso está corrompido
    f.close();
    server.send_P(500, PSTR("text/plain"), PSTR("falha de leitura"));
    return false;
  }
  String texto;
  bool ok = texto.reserve(esperado + 1);
  char bloco[96];
  while (ok && texto.length() < esperado) {
    size_t falta = esperado - texto.length(), pedir = falta < sizeof bloco ? falta : sizeof bloco;
    size_t n = f.read((uint8_t *)bloco, pedir);
    if (!n) { ok = false; break; }
    texto.concat(bloco, n);
  }
  f.close();
  if (!ok || texto.length() != esperado) {
    server.send_P(500, PSTR("text/plain"), PSTR("falha de leitura"));
    return false;
  }
  String j;
  if (!j.reserve(160 + texto.length() * 2)) {
    server.send_P(500, PSTR("text/plain"), PSTR("memoria insuficiente"));
    return false;
  }
  j = F("{\"set\":1,\"l\":[");
  SessoesJson contexto = {&j, true};
  sessoesLer(texto.c_str(), texto.length(), sessoesJsonLinha, &contexto);
  j += F("]}");
  server.send(200, PSTR("application/json"), j);
  return true;
}

struct SessoesGrava {
  File *arquivo;
  bool ok;
  size_t bytes;  // o que foi pedido ao arquivo: o tamanho final tem de bater (flush/close do LittleFS não devolvem erro)
};

static void sessoesGravaLinha(const SessaoLinha *s, void *contexto) {
  SessoesGrava &c = *(SessoesGrava *)contexto;
  if (!c.ok) return;
  c.ok = c.arquivo->write((const uint8_t *)s->nome, s->nome_len) == s->nome_len;
  c.bytes += s->nome_len;
  char numeros[24];
  int n = snprintf_P(numeros, sizeof numeros, PSTR("\t%u\t%u\t%u\t%u\t%u\n"), s->work, s->short_break,
                     s->long_break, s->every, s->cycles);
  if (c.ok) c.ok = n > 0 && c.arquivo->write((const uint8_t *)numeros, n) == (size_t)n;
  if (c.ok) c.bytes += n;
}

// ---------- diagnóstico (painel: Ajustes -> Sistema) ----------
// Motivo do último reinício (e, se foi travamento, a causa e o endereço), sinal do Wi-Fi, menor memória livre
// desde que ligou e tempo ligado: se o relógio reiniciar sozinho, dá para ver o porquê em vez de adivinhar.
static uint32_t diagMinHeap = 0xFFFFFFFF, diagLastMs = 0;
static uint32_t diagMinBlk = 0xFFFFFFFF;  // ver diagBlkSample

static uint16_t diagWraps = 0;  // millis() volta a zero a cada ~49,7 dias

// Voltas do laço por segundo (diag.lps): só um número para o "Copiar diagnóstico", sem % nem gráfico. O loop() não tem
// ocioso, então isto mede o quanto ele desenha e atende, não "carga de CPU".
static uint32_t diagLoops = 0, diagLps = 0, diagLpsAt = 0;

// Conexões soltas da lista TIME_WAIT pelo tcpTwPurge() (diag.tw, desde que ligou) e a maior lista vista numa volta do
// laço (diag.twmax, satura em 255). O lwIP só corta quando a 7ª conexão entra (ver tcpTwPurge): twmax >= 7 quer dizer
// que o corte pode ter acontecido entre duas voltas do laço (o purge não o evita se o laço ficar preso).
static uint32_t diagTw = 0;
static uint8_t diagTwMax = 0;

void diagLoop() {
  uint32_t now = millis(), h = ESP.getFreeHeap();
  diagLoops++;
  bool sec = now - diagLpsAt >= 1000;
  if (sec) {
    diagLps = diagLoops * 1000UL / (now - diagLpsAt);
    diagLoops = 0;
    diagLpsAt = now;
  }
  if (now < diagLastMs) diagWraps++;
  else if (diagLastMs && now - diagLastMs > diagStall) {
    diagStall = now - diagLastMs;
    diagStallAt = diagWhere;
  }
  if (sec) crashUpTick((uint32_t)((((uint64_t)diagWraps << 32) | now) / 1000), diagMinHeap, diagMinBlk);  // depois da volta do millis(): mesmo relógio do diag.up
  diagWhere = 0;
  diagLastMs = now;
  if (h < diagMinHeap) diagMinHeap = h;
}

// Menor "maior bloco livre" visto desde que ligou. ESP.getHeapStats()/getMaxFreeBlockSize() percorrem o heap com as
// interrupções desligadas (atrapalham o Wi-Fi), então só rodam no /api/state (uma passada por pedido) e em amostras
// pontuais antes de gastar blocos grandes (foto, GIF, pacote, OTA). NUNCA no diagLoop nem a cada volta do laço.

void diagBlkSample() {
  uint32_t m = ESP.getMaxFreeBlockSize();
  if (m < diagMinBlk) diagMinBlk = m;
}

// Faltas de memória que viraram aviso na tela: foto, GIF (a faixa do uiOffscreen é contada no ui.cpp). Satura em 255.
static uint8_t diagNoMemN[2];

void diagNoMem(uint8_t what) {
  if (what < 2 && diagNoMemN[what] < 255) diagNoMemN[what]++;
}

// Uma única varredura do heap por pedido: alimenta heap, blk, frag e o minblk.
static void diagHeap(uint32_t &heapFree, uint32_t &blk, uint8_t &frag) {
  ESP.getHeapStats(&heapFree, &blk, &frag);
  if (blk < diagMinBlk) diagMinBlk = blk;
}

// RAM fixa (DATA + RODATA + BSS): constante do build, do início da DRAM (0x3FFE8000) até o início do heap. O painel
// calcula o resto da DRAM de 80 KB (81920 B): heap total = 81920 - ramfix. A pilha do laço fica fora (pilha do sistema).
static uint32_t ramFixed() { return (uint32_t)(uintptr_t)_heap_start - 0x3FFE8000u; }

// A geometria da flash não muda enquanto o relógio está ligado. Lê uma vez no setup, depois do LittleFS montar,
// para o /api/state apenas serializar os valores (sem consultar a flash a cada pedido).
static uint32_t diagSketchSize, diagFreeSketch, diagFlashSize;

static void diagFlashBoot() {
  diagSketchSize = ESP.getSketchSize();
  diagFreeSketch = ESP.getFreeSketchSpace();
  diagFlashSize = ESP.getFlashChipSize();
}

static uint8_t prevWifiCount();
static bool prevWifiKnows(const char *name);
static bool prevWifiGet(const char *name, char *pskOut, size_t cap);
static void wipeMem(void *p, size_t n);
static void diagJson(String &j, uint8_t frag) {
  const rst_info *r = ESP.getResetInfoPtr();
  char epc[12];
  snprintf(epc, sizeof epc, "%08x", r ? (unsigned)r->epc1 : 0u);
  j += F(",\"diag\":{\"rst\":");  // 0 ligado, 1 watchdog de hardware, 2 travamento, 3 watchdog, 4 reinício pedido, 6 botão/externo
  j += r ? (int)r->reason : -1;
  j += F(",\"exc\":");
  j += r ? (int)r->exccause : -1;
  j += F(",\"epc\":\"");
  j += epc;
  j += F("\",\"rssi\":");
  j += WiFi.isConnected() ? WiFi.RSSI() : 0;
  j += F(",\"minheap\":");
  j += diagMinHeap;
  j += F(",\"frag\":");
  j += frag;
  j += F(",\"up\":");
  j += (uint32_t)((((uint64_t)diagWraps << 32) | millis()) / 1000);
  j += F(",\"draw\":");  // ms do último desenho que trocou a tela inteira (0 = ainda nenhum)
  j += fullDrawMs;
  j += F(",\"stall\":");  // maior intervalo entre dois laços (ms) e onde foi: 1 clima, 2 aviso, 0 outro
  j += diagStall;
  j += F(",\"stallAt\":");
  j += diagStallAt;
#ifdef GIF_CRONO
  {
    extern uint32_t gifCronoN, gifCronoSum, gifCronoMax, gifCronoDelay, gifCronoGap;
    j += F(",\"gifus\":[");  // quadros, média e pior em microssegundos (só no build de medição)
    j += gifCronoN;
    j += ',';
    j += gifCronoN ? gifCronoSum / gifCronoN : 0;
    j += ',';
    j += gifCronoMax;
    j += ',';
    j += gifCronoN ? gifCronoDelay / gifCronoN : 0;  // atraso médio pedido pelo GIF (ms)
    j += ',';
    j += gifCronoN > 1 ? gifCronoGap / (gifCronoN - 1) : 0;  // intervalo médio real entre quadros (ms)
    j += ']';
  }
#endif
  j += F(",\"minblk\":");  // menor maior bloco livre desde que ligou (bytes)
  j += diagMinBlk;
  j += F(",\"stack\":");  // menor folga da pilha do laço desde que ligou (bytes)
  j += ESP.getFreeContStack();
  j += F(",\"ramfix\":");  // RAM fixa do build em bytes (o painel desenha a barra fixa / em uso / livre)
  j += ramFixed();
  j += F(",\"sk\":");  // programa, folga para OTA e flash real (medidos uma vez no boot)
  j += diagSketchSize;
  j += F(",\"fr\":");
  j += diagFreeSketch;
  j += F(",\"fl\":");
  j += diagFlashSize;
  j += F(",\"lps\":");  // voltas do laço por segundo (só no texto copiado do painel)
  j += diagLps;
  j += F(",\"phy\":");  // modo do rádio lido do SDK: 1 = 11b, 2 = 11g, 3 = 11n (só no texto copiado)
  j += (int)WiFi.getPhyMode();
  j += F(",\"wfr\":");  // motivo da última desconexão do Wi-Fi (código do SDK, 0 = nenhuma) e quantas houve (só no texto copiado)
  j += wifiLastReason;
  j += F(",\"wfn\":");
  j += wifiDiscN;
  j += F(",\"pw\":");  // quantas redes conhecidas há (0 a 3); só a contagem, nunca o nome nem a senha
  j += prevWifiCount();
  j += F(",\"wfr0\":");  // motivo com que a rede atual desistiu no boot (0 = conectou; com a anterior conectando, fica o da atual)
  j += wifiNormalReason;
  j += F(",\"pack\":");  // ms da última carga de pacote de mostrador (0 = nenhuma)
  j += packLoadMs;
  j += F(",\"tw\":");  // conexões soltas da lista TIME_WAIT desde que ligou (tcpTwPurge)
  j += diagTw;
  j += F(",\"twmax\":");  // maior lista TIME_WAIT vista numa volta do laço
  j += diagTwMax;
  j += F(",\"nomem\":{\"jpg\":");  // faltas de memória: foto, GIF e faixa de desenho recusada
  j += diagNoMemN[0];
  j += F(",\"gif\":");
  j += diagNoMemN[1];
  j += F(",\"strip\":");
  j += uiOffscreenFail;
  j += F("},\"boot\":{\"scr\":");  // ms desde que ligou até cada etapa do último início (0 = ainda não)
  j += bootScreenMs;
  j += F(",\"wifi\":");
  j += bootWifiMs;
  j += F(",\"wf\":");
  j += bootWifiPath;
  j += F(",\"time\":");
  j += bootTimeMs;
  j += F(",\"src\":");
  j += bootTimeSrc;
  j += F(",\"ntp\":");
  j += bootNtpMs;
  j += F("}}");
}

// "crash" só existe depois de uma queda: n = quantas, r = motivo (como diag.rst; 253 pilha estourada, 254 abort ou falta
// de memória), x/epc/va = causa e endereços (com r >= 253: chamador e tamanho da última alocação recusada).
// mh/mb: menor heap e menor bloco antes da queda, só no início logo depois dela (ficam na RTC, não na EEPROM).
static void crashJson(String &j) {
  if (!crashRec.magic) return;
  char b[144];
  int n = snprintf_P(b, sizeof b, PSTR(",\"crash\":{\"n\":%u,\"r\":%u,\"x\":%u,\"epc\":\"%08x\",\"va\":\"%08x\",\"up\":%u,\"ver\":\"%.7s\""),
                     crashRec.n, crashRec.reason, crashRec.exc, (unsigned)crashRec.epc, (unsigned)crashRec.vaddr,
                     (unsigned)crashRec.up, crashRec.ver);
  uint32_t mh = crashMins >> 16, mb = crashMins & 0xFFFF;
  if (crashMins && n > 0 && n < (int)sizeof b)
    snprintf_P(b + n, sizeof b - n, PSTR(",\"mh\":%u,\"mb\":%u"), (unsigned)(mh == 0xFFFF ? 0 : mh), (unsigned)(mb == 0xFFFF ? 0 : mb));
  j += b;
  j += '}';
}

static void fnvMix(uint32_t &h, const void *data, size_t len) {
  const uint8_t *p = static_cast<const uint8_t *>(data);
  while (len--) {
    h ^= *p++;
    h *= 16777619u;
  }
}

// Versão derivada dos ajustes que o painel recebe. Senhas não entram: da senha OTA só vale
// se existe uma, que é o que o JSON expõe como "lock"; a senha do ponto de acesso é pulada inteira.
static uint32_t cfgVersion() {
  uint32_t h = 2166136261u;
  const uint8_t *begin = reinterpret_cast<const uint8_t *>(&cfg);
  const uint8_t *ota = reinterpret_cast<const uint8_t *>(cfg.otaPass);
  const uint8_t *ap = reinterpret_cast<const uint8_t *>(cfg.apPass);
  const uint8_t *end = begin + sizeof cfg;
  fnvMix(h, begin, ota - begin);
  const uint8_t otaSet = cfg.otaPass[0] != 0;
  fnvMix(h, &otaSet, sizeof otaSet);
  fnvMix(h, ota + sizeof cfg.otaPass, ap - (ota + sizeof cfg.otaPass));
  fnvMix(h, ap + sizeof cfg.apPass, end - (ap + sizeof cfg.apPass));
  if (rotList.length()) fnvMix(h, rotList.c_str(), rotList.length());
  if (rotTimes.length()) fnvMix(h, rotTimes.c_str(), rotTimes.length());  // os tempos do rodízio (/rotime.txt) não estão na Settings
  fnvMix(h, &wifiDowngrades, sizeof wifiDowngrades);
  fnvMix(h, &timeGuard.undone, sizeof timeGuard.undone);
  fnvMix(h, &timeGuard.confirmed, sizeof timeGuard.confirmed);
  return h;
}

// Cache compartilhado de espaco livre: evita varrer o LittleFS (~100 ms) em cada pedido de /api/state ou capa ao vivo.
static FSInfo fsInfoCache = {};
static const FSInfo &fsInfoCached(bool forceLow = false) {
  if (fsOk && (!fsInfoAt || millis() - fsInfoAt > 60000 ||
               (forceLow && fsInfoCache.totalBytes - fsInfoCache.usedBytes < 81920))) {
    LittleFS.info(fsInfoCache);
    fsInfoAt = millis() | 1;
  }
  return fsInfoCache;
}

static void sendState() {
  if (!readOk()) return;
  const bool withCfg = server.method() != HTTP_GET || server.arg("cfg") != "0";
  struct tm t;
  String clock = localNow(t) ? hhmm(t) : "--:--";
  char color[8];
  snprintf_P(color, sizeof(color), PSTR("#%02x%02x%02x"), cfg.colR, cfg.colG, cfg.colB);
  const FSInfo &fi = fsInfoCached();
  String j;
  j.reserve(744);
  server.sendHeader("Cache-Control", F("no-store"));  // cidade, rede e ajustes: o navegador não guarda
  jsonBegin();
  j += F("{\"phase\":\"");
  j += PHASE_KEY[phase];
  j += F("\",\"running\":");
  j += running ? "true" : "false";
  j += F(",\"remaining\":");
  j += remainingMs;
  j += F(",\"total\":");
  j += totalMs;
  j += F(",\"cycle\":");
  j += cycleDone;
  j += F(",\"sess\":");
  j += sessionFoci;
  j += F(",\"sdone\":");
  j += sessionDone ? 1 : 0;
  j += F(",\"today\":");
  j += cfg.todayCount;
  j += F(",\"streak\":");
  j += statsStreak;
  j += F(",\"best\":");
  j += statsBest;
  j += F(",\"clock\":\"");
  j += clock;
  j += F("\",\"showing\":\"");
  jsonEscapeAppend(j, curFile.c_str());
  j += F("\",\"wx\":{\"ok\":");
  j += wx.ok ? 1 : 0;
  j += F(",\"fail\":");
  j += wxBack.fails;
  j += F(",\"err\":");  // motivo da última falha (o painel mostra junto do aviso e no diagnóstico)
  j += wx.err;
  j += F(",\"t\":");
  appendFixed(j, wx.t, 1);
  j += F(",\"min\":");
  appendFixed(j, wx.tmin, 1);
  j += F(",\"max\":");
  appendFixed(j, wx.tmax, 1);
  j += F(",\"h\":");
  j += wx.hum;
  j += F(",\"rin\":");  // minutos até a chuva (0 = não vai chover na próxima hora)
  j += wx.rainIn;
  j += F(",\"tzn\":\"");  // fuso da cidade (Open-Meteo), o deslocamento dele e o do relógio agora
  j += wx.tzName;
  j += F("\",\"off\":");
  j += wx.utcOff;
  j += F(",\"loff\":");
  j += localOffset();
  j += F(",\"rise\":");
  j += sunRise;
  j += F(",\"set\":");
  j += sunSet;
  j += F(",\"desc\":\"");
  j += weatherText(wx.code);
  j += F("\"},\"fs\":{\"ok\":");
  j += fsOk ? 1 : 0;
  j += F(",\"l2\":");  // 1 = layout 4M2M (o painel só oferece a migração a quem ainda está no 4M3M)
  j += fsLayout2() ? 1 : 0;
  j += F(",\"mig\":");  // 1 = a memória foi reorganizada e o backup ainda não foi restaurado
  j += fsMark.magic == FS_MAGIC && fsMark.pend ? 1 : 0;
  j += F(",\"used\":");
  j += (uint32_t)fi.usedBytes;
  j += F(",\"total\":");
  j += (uint32_t)fi.totalBytes;
  j += F("},\"cv\":");
  j += cfgVersion();
  jsonFlush(j);
  if (withCfg) {
    j = F(",\"cfg\":{\"work\":");
    j += cfg.work;
    j += F(",\"short\":");
    j += cfg.shortBreak;
    j += F(",\"long\":");
    j += cfg.longBreak;
    j += F(",\"every\":");
    j += cfg.longEvery;
    j += F(",\"cycles\":");
    j += cfg.cycles;
    j += F(",\"bri\":");
    j += cfg.brightness;
    j += F(",\"auto\":");
    j += cfg.autoStart;
    j += F(",\"h12\":");
    j += cfg.hour12;
    j += F(",\"tz\":\"");
    jsonEscapeAppend(j, cfg.tz);
    j += F("\",\"lock\":");
    j += cfg.otaPass[0] ? 1 : 0;
    j += F(",\"theme\":");
    j += cfg.theme;
    j += F(",\"mode\":");
    j += cfg.mode;
    j += F(",\"delay\":");
    j += cfg.albumDelay;
    j += F(",\"shuffle\":");
    j += cfg.albumShuffle ? 1 : 0;  // loadSettings e /api/settings só deixam 0 ou ALBUM_SHUFFLE_ON
    j += F(",\"color\":\"");
    j += color;
    j += F("\",\"non\":");
    j += cfg.nightOn;
    j += F(",\"nstart\":");
    j += cfg.nightStart;
    j += F(",\"nend\":");
    j += cfg.nightEnd;
    j += F(",\"nbri\":");
    j += cfg.nightBri;
    j += F(",\"won\":");
    j += cfg.weatherOn;
    j += F(",\"fahr\":");
    j += cfg.fahr;
    j += F(",\"rain\":");
    j += cfg.rainAlert;
    j += F(",\"beta\":");
    j += cfg.beta;
    j += F(",\"lat\":");
    appendFixed(j, cfg.lat, 4);
    j += F(",\"lon\":");
    appendFixed(j, cfg.lon, 4);
    j += F(",\"city\":\"");
    jsonEscapeAppend(j, cfg.city);
    j += F("\",\"bgr\":");
    j += cfg.bgr;
    j += F(",\"inv\":");
    j += cfg.invert;
    j += F(",\"flip\":");
    j += cfg.flip;
    j += F(",\"vcom\":");
    j += cfg.vcom;
    j += F(",\"wdown\":");  // rebaixamentos do Wi-Fi bloqueados desde que ligou
    j += wifiDowngrades;
    j += F(",\"tok\":");  // hora confirmada por uma segunda fonte (1) e saltos de hora desfeitos desde que ligou
    j += timeGuard.confirmed ? 1 : 0;
    j += F(",\"tund\":");
    j += timeGuard.undone;
    j += F(",\"pkg\":\"");
    j += cfg.theme == THEME_PACK ? cfg.facePkg : "";
    j += F("\",\"goal\":");
    j += cfg.dailyGoal;
    j += F(",\"act\":");
    j += cfg.activity;
    j += F(",\"lang\":");
    j += cfg.lang;
    if (langPackOn()) {  // pacote de idioma aberto: o painel compara o CRC com o do site e oferece atualizar
      char lp[40];
      snprintf_P(lp, sizeof lp, PSTR(",\"lp\":{\"c\":\"%s\",\"crc\":\"%08x\"}"), langPackCode(), (unsigned)langPackCrc());
      j += lp;
    }
    j += F(",\"nsun\":");
    j += cfg.nightSun;
    j += F(",\"warm\":");
    j += cfg.warm;
    j += F(",\"lcdg\":");
    j += cfg.lcdGreen;
    j += F(",\"animoff\":");
    j += cfg.animOff;
    j += F(",\"focushide\":");
    j += cfg.focusHide;
    j += F(",\"alexa\":");
    j += cfg.alexa;
    j += F(",\"rotmin\":");
    j += cfg.rotMin;
    j += F(",\"aclk\":");
    j += cfg.albumClock;
    j += F(",\"ainfo\":");
    j += cfg.albumInfo;
    j += F(",\"rot\":\"");
    jsonFlush(j);
    if (rotList.length()) {
      server.sendContent(rotList);
      yield();
    }
    j = F("\",\"rott\":\"");
    jsonFlush(j);
    if (rotTimes.length()) {
      server.sendContent(rotTimes);
      yield();
    }
    j = F("\"}");
  }
  j += F(",\"alexa\":{\"ago\":");  // segundos desde o último pedido de um Echo (-1 = nenhum)
  j += alexaSeen ? (long)((millis() - alexaSeen) / 1000) : -1L;
  j += F(",\"ip\":\"");
  j += alexaSeen ? alexaIp.toString() : String();
  j += F("\",\"last\":");
  j += alexaLast;
  j += F(",\"min\":");
  j += alexaMin;
  j += F("},\"pv\":");
  j += previewActive() ? (previewUntil - millis()) / 1000 + 1 : 0;
  j += F(",\"name\":\"");
  j += lanName[0] ? lanName : netName;
  uint32_t heapFree, blk;
  uint8_t frag;
  diagHeap(heapFree, blk, frag);
  j += F("\",\"heap\":");
  j += heapFree;
  j += F(",\"blk\":");
  j += blk;
  j += F(",\"pdraw\":");  // ms que a tela levou para desenhar o Pomodoro (0 = ainda não mediu)
  j += pomoDrawMs;
  j += F(",\"pseq\":");  // fase atual e a última que a tela já mostrou com os números (iguais = na tela)
  j += phaseSeq;
  j += F(",\"pshown\":");
  j += shownSeq;
  diagJson(j, frag);
  crashJson(j);
  j += F(",\"ver\":\"" FW_VERSION "\"}");
  jsonEnd(j);
}

// ---------- lista TIME_WAIT do lwIP (contorno do core 3.1.2) ----------
// O lwIP do core 3.1.2 limita a lista TIME_WAIT (time-wait.patch: TCP_TW_LIMIT(5) corta enquanto tamanho - 1 > 5, ou
// seja, quando a 7ª conexão entra) e pode abortar justamente a que o tcp_process() pôs ali e o tcp_input() usa: o mesmo
// tcp_pcb é liberado duas vezes e o heap se corrompe; a queda aparece depois, longe da causa
// (esp8266/Arduino#9327; corrigido só no master, PR #9333 de 03/11/2026, sem release). O gatilho é o nosso uso: o
// servidor fecha conexões keep-alive (2 s paradas, ou 30 ms se outro cliente espera) enquanto o navegador manda o
// próximo pedido nelas. Contorno de sempre (esp8266/Arduino#4213): esvaziar a lista a cada volta do laço, em todos os
// modos (portal e recuperação também), sem limiar, para ela nunca chegar ao limite. Abortar uma conexão em TIME_WAIT
// só a solta (não manda RST). Sem lwip/priv/tcp_priv.h: numa unidade de compilação só, as macros dele (tcp_ack...)
// vazariam para os módulos seguintes.
#ifndef ARDUINO_ESP8266_RELEASE_3_1_2
#error "core diferente do 3.1.2: revise o tcpTwPurge() (esp8266/Arduino#9327/#9333) e tire-o se o lwIP novo já corrige"
#endif
extern "C" {
extern struct tcp_pcb *tcp_tw_pcbs;  // lista TIME_WAIT do lwIP (declarada em lwip/priv/tcp_priv.h)
}

void tcpTwPurge() {
  uint8_t n = 0;
  while (tcp_tw_pcbs) {
    tcp_abort(tcp_tw_pcbs);  // tira da lista e libera
    if (n < 255) n++;
  }
  if (!n) return;
  diagTw += n;
  if (n > diagTwMax) diagTwMax = n;
}

// "-23.5478" -> -23.5478. Lê só o que o painel manda (latitude/longitude), sem a leitura de decimais da newlib.
static float parseDec(const String &s) {
  const char *p = s.c_str();
  bool neg = *p == '-';
  if (*p == '-' || *p == '+') p++;
  float v = 0, k = 1;
  for (; *p >= '0' && *p <= '9'; p++) v = v * 10 + (*p - '0');
  if (*p == '.')
    for (p++; *p >= '0' && *p <= '9'; p++) v += (*p - '0') * (k /= 10);
  return neg ? -v : v;
}

static uint8_t argRange(const char *name, uint8_t cur, int lo, int hi) {
  if (!server.hasArg(name) || server.arg(name).length() == 0) return cur;
  return constrain(server.arg(name).toInt(), lo, hi);
}

// Caminho de mídia válido: só dentro de /image ou /gif, sem "..".
static bool mediaPath(const String &p) {
  return (p.startsWith(F("/image/")) || p.startsWith("/gif/")) && p.indexOf("..") < 0;
}

// Arquivo de envio único (foto, pacote e painel) e SHA-256 único (firmware e painel, uploadSha em ota_update.cpp).
// Invariante: um envio por vez. O ESP8266WebServer lê o multipart inteiro dentro de um handleClient e cada handler
// reinicia o seu estado no UPLOAD_FILE_START. Se o servidor um dia virar assíncrono, isto precisa voltar a ser separado.
File uploadFile;

static String uploadPath, uploadError;

static UploadGate photoGate;

static void handleUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    if (uploadFile) uploadFile.close();
    photoGate.begin(false, 0);
    uploadError = "";
    uploadPath = "";
    if (!panelOk() || !uploadAuthed()) {
      uploadError = F("Proibido");
      server.client().stop();  // sem login: não lê o corpo recusado (com login, a mensagem de erro chega ao painel)
      return;
    }
    if (!fsOk) {
      uploadError = F("Sistema de arquivos indisponivel");
      return;
    }
    // nome seguro: letras, números, - _ . e no máximo 28 caracteres (limite do LittleFS é 31)
    String name;
    for (char c : up.filename)
      if (isalnum(c) || c == '-' || c == '_' || c == '.') name += c;
    while (name.indexOf("..") >= 0) name.replace("..", ".");  // mediaPath recusa "..": o arquivo não poderia ser apagado
    if (name.length() > 28) name = name.substring(name.length() - 28);
    if (!isJpg(name) && !isGif(name)) {
      uploadError = F("Use JPG ou GIF");
      return;
    }
    const String target = String(F("/image/")) + name;  // só vira uploadPath depois das recusas: abortar não pode apagar um arquivo que existia
    static_assert(ALBUM_MAX_UPLOAD == 100, "atualize tambem a mensagem de album cheio");
    if ((!albumListComplete || album.size() >= ALBUM_MAX_UPLOAD) && !LittleFS.exists(target)) {
      uploadError = tr("Album cheio (maximo 100 fotos e GIFs): apague alguns", "Album full (100 photos and GIFs at most): delete some", "Album lleno (maximo 100 fotos y GIF): borra algunos");
      return;
    }
    FSInfo fi;
    LittleFS.info(fi);
    if (fi.totalBytes - fi.usedBytes < 16384) {
      uploadError = F("Memoria cheia");
      return;
    }
    if (!LittleFS.exists("/image")) LittleFS.mkdir("/image");
    uploadPath = target;
    uploadFile = LittleFS.open(uploadPath, "w");
    if (!uploadFile) uploadError = F("Falha ao criar arquivo");
    else photoGate.begin(true, 3 * 1024 * 1024);
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!photoGate.active) return;
    if (!photoGate.take(up.currentSize)) uploadError = F("Arquivo grande demais");
    else if (uploadFile.write(up.buf, up.currentSize) != up.currentSize) uploadError = F("Memoria cheia");
    if (uploadError.length()) {
      photoGate.stop();
      uploadFile.close();
      LittleFS.remove(uploadPath);
    }
  } else if (up.status == UPLOAD_FILE_END || up.status == UPLOAD_FILE_ABORTED) {
    photoGate.stop();
    if (uploadFile) uploadFile.close();
    if (up.status == UPLOAD_FILE_ABORTED && uploadPath.length()) LittleFS.remove(uploadPath);
    if (up.status == UPLOAD_FILE_END && !uploadError.length() && isGif(uploadPath) && !validGif(uploadPath)) {
      LittleFS.remove(uploadPath);
      uploadError = tr("GIF fora do padrao", "Unsupported GIF", "GIF fuera de norma");
    } else if (up.status == UPLOAD_FILE_END && !uploadError.length() && isJpg(uploadPath)) {
      JpgResult r = validJpg(uploadPath);
      if (r == JPG_NOMEM) {  // falta de RAM não prova nada sobre o arquivo: a foto fica e o álbum a confere ao desenhar
        uploadError = tr("Foto salva, mas sem memoria para conferir agora", "Photo saved, but no memory to check it now", "Foto guardada, pero sin memoria para comprobarla ahora");
      } else if (r != JPG_OK) {
        LittleFS.remove(uploadPath);
        uploadError = tr("JPG fora do padrao", "Unsupported JPG", "JPG fuera de norma");
      }
    }
    rebuildAlbum();
  }
}

static void sendFiles() {
  if (!readOk()) return;
  String j;
  j.reserve(704);
  jsonBegin();
  j = F("{\"files\":[");
  bool first = true;
  for (size_t i = 0; i < album.size(); i++) {
    const char *n = album[i];
    File f = LittleFS.open(n, "r");
    if (!first) j += ',';
    first = false;
    j += F("{\"n\":\"");
    jsonEscapeAppend(j, n);
    j += F("\",\"s\":");
    j += (uint32_t)(f ? f.size() : 0);
    j += '}';
    if (f) f.close();
    if (j.length() > 640) jsonFlush(j);
  }
  j += "]}";
  jsonEnd(j);
}

// ---------- proteção do painel ----------
// Qualquer site aberto no navegador pode mandar pedidos para o IP do relógio (CSRF: apagar o Wi-Fi,
// formatar, gravar um firmware) ou, apontando um nome próprio para esse IP, até ler as respostas (DNS
// rebinding). Por isso:
//  - toda ação exige o cabeçalho X-SmallTV, que só o painel manda: um site de fora não consegue (o
//    navegador pediria uma permissão CORS que o relógio nunca dá);
//  - o pedido precisa chegar pelo IP do relógio (cabeçalho Host só com números), não por um nome.
// Ficam de fora a API da Alexa (o Echo não manda o cabeçalho; só liga e desliga o Pomodoro), o portal de
// Wi-Fi e o modo de recuperação (exigem estar perto do relógio).
bool hostOk() {
  const String &h = server.hostHeader();
  // IPv4 de verdade (4 partes até 255, porta opcional) ou o nome exato deste relógio em .local
  return safeIpv4Host(h.c_str(), h.length()) || safeOwnHost(h.c_str(), h.length(), netName) ||
         (lanName[0] && safeOwnHost(h.c_str(), h.length(), lanName));
}

bool panelOk() { return hostOk() && server.header("X-SmallTV") == "1"; }

bool deny() {
  server.send_P(403, PSTR("text/plain"), PSTR("Proibido"));
  return false;
}

void secHeaders() {
  server.sendHeader(F("X-Content-Type-Options"), F("nosniff"));
  server.sendHeader(F("X-Frame-Options"), F("DENY"));
  server.sendHeader(F("Referrer-Policy"), F("no-referrer"));
}

// Senha do painel (a mesma do /update, usuário admin): com ela definida, todo o painel e a API pedem
// login HTTP (o navegador pergunta uma vez e lembra). Erros usam espera progressiva por IP sem bloquear
// o loop do relógio. A API da Alexa e o modo de recuperação não pedem senha.
// O login Basic é conferido aqui: o authenticate() do servidor traz junto o modo Digest e o MD5 (~2,5 KB).
// O cabeçalho "Basic <base64>" fica em cache estático (invalidado em /api/otapass) para não alocar 3 Strings por pedido.
static char authBasic[48];
static uint8_t authBasicLen = 0;

static void authBasicInvalidate() {
  authBasicLen = 0;
  memset(authBasic, 0, sizeof authBasic);
}

static bool passOk() {
  if (!cfg.otaPass[0]) return true;
  if (!authBasicLen) {
    String want = "Basic " + base64::encode(String("admin:") + cfg.otaPass, false);
    authBasicLen = (uint8_t)strlcpy(authBasic, want.c_str(), sizeof authBasic);
    if (authBasicLen >= sizeof authBasic) authBasicLen = sizeof authBasic - 1;
  }
  const String &h = server.header("Authorization");
  return constTimeEq(h.c_str(), h.length(), authBasic, authBasicLen);
}

void askLogin() {
  server.sendHeader(F("WWW-Authenticate"), F("Basic realm=\"SmallTV\""));
  sendCode(401);
}

static AuthThrottle authThrottle;
static AuthThrottle appsThrottle;  // A chave não pode zerar o contador da senha.

static uint32_t requestIp() {
  IPAddress ip = server.client().remoteIP();
  return ((uint32_t)ip[0] << 24) | ((uint32_t)ip[1] << 16) | ((uint32_t)ip[2] << 8) | ip[3];
}

static bool authBlocked(uint32_t ip, bool reply) {
  uint32_t wait = 0;
  if (!cfg.otaPass[0] || !authThrottle.blocked(ip, millis(), &wait)) return false;
  if (reply) {
    server.sendHeader("Retry-After", String((wait + 999) / 1000));
    server.send_P(429, PSTR("text/plain"), PSTR("Tente novamente em alguns segundos"));
  }
  return true;
}

static bool authCheck(bool reply) {
  uint32_t ip = requestIp();
  if (authBlocked(ip, reply)) return false;
  if (passOk()) { authThrottle.success(ip); return true; }
  if (server.hasHeader("Authorization")) authThrottle.fail(ip, millis());
  if (reply) askLogin();
  return false;
}

bool authed() { return authCheck(true); }

bool uploadAuthed() { return authCheck(false); }

bool guard() { return (panelOk() || deny()) && authed(); }   // ações (POST)

bool readOk() { return (hostOk() || deny()) && authed(); }   // leituras

// chave de escrita dos dados de fora (/apps.key, ver /api/apps/data); false, e out vazio, se não existe ou está estragada.
// Cache em RAM (invalidado em /api/appskey) para evitar abrir/ler o LittleFS em todo push do Home Assistant ou scripts.
static char appsKeyCache[33];
static int8_t appsKeyState = 0;  // 0 = não lida, -1 = ausente/inválida, 1 = válida

static void appsKeyInvalidate() {
  appsKeyState = 0;
  memset(appsKeyCache, 0, sizeof appsKeyCache);
}

static bool appsKeyLoad(char out[33]) {
  out[0] = 0;
  if (appsKeyState == 0) {
    File f = fsOk ? LittleFS.open(F("/apps.key"), "r") : File();
    if (!f) { appsKeyState = -1; return false; }
    size_t n = f.read((uint8_t *)appsKeyCache, 32);
    f.close();
    appsKeyCache[n] = 0;
    if (appsKeyOk(appsKeyCache, n)) appsKeyState = 1;
    else { memset(appsKeyCache, 0, sizeof appsKeyCache); appsKeyState = -1; return false; }
  }
  if (appsKeyState < 0) return false;
  memcpy(out, appsKeyCache, 33);
  return true;
}

// Autenticação comum às escritas de miniapps: a senha do painel nunca substitui a chave dedicada.
static bool appsWriteAuth() {
  if (!panelOk()) { deny(); return false; }
  uint32_t ip = requestIp(), wait = 0;
  if (appsThrottle.blocked(ip, millis(), &wait)) {
    server.sendHeader(F("Retry-After"), String((wait + 999) / 1000));
    server.send_P(429, PSTR("text/plain"), PSTR("Tente novamente em alguns segundos"));
    return false;
  }
  char key[33];
  if (!appsKeyLoad(key)) {
    server.send_P(403, PSTR("text/plain"), PSTR("desligado: crie a chave no painel"));
    return false;
  }
  const String &h = server.header(F("Authorization"));
  bool ok = appsBearerOk(h.c_str(), h.length(), key);
  memset(key, 0, sizeof key);
  if (!ok) {
    appsThrottle.fail(ip, millis());
    server.send_P(401, PSTR("text/plain"), PSTR("chave invalida"));
    return false;
  }
  appsThrottle.success(ip);
  return true;
}

static uint16_t appsUploadAuth() {
  if (!panelOk()) { deny(); return 403; }
  uint32_t ip = requestIp(), wait = 0;
  if (appsThrottle.blocked(ip, millis(), &wait)) return 429;
  char key[33];
  if (!appsKeyLoad(key)) return 403;
  const String &h = server.header(F("Authorization"));
  bool ok = appsBearerOk(h.c_str(), h.length(), key);
  memset(key, 0, sizeof key);
  if (!ok) {
    appsThrottle.fail(ip, millis());
    return 401;
  }
  appsThrottle.success(ip);
  return 0;
}

static UploadGate liveGate;
static String liveUploadErr;
static uint16_t liveUploadErrCode = 0;
static bool liveUploadSeen = false, liveUploadAuthed = false;

static void handleLiveImageUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    if (uploadFile) uploadFile.close();
    liveGate.begin(false, 0);
    liveUploadErr = "";
    liveUploadErrCode = 0;
    liveUploadSeen = true;
    liveUploadAuthed = false;
    uint16_t ac = appsUploadAuth();
    if (ac) {
      liveUploadErrCode = ac;
      liveUploadErr = ac == 429 ? F("Tente novamente em alguns segundos")
                    : ac == 403 ? F("desligado: crie a chave no painel")
                                : F("chave invalida");
      server.client().stop();
      return;
    }
    liveUploadAuthed = true;
    if (!fsOk) {
      liveUploadErrCode = 500;
      liveUploadErr = F("Sistema de arquivos indisponivel");
      return;
    }
    const FSInfo &fi = fsInfoCached(true);
    if (fi.totalBytes - fi.usedBytes < 16384) {
      liveUploadErrCode = 507;
      liveUploadErr = F("Memoria cheia");
      return;
    }
    uploadFile = LittleFS.open(F("/live.tmp"), "w");
    if (!uploadFile) {
      liveUploadErrCode = 500;
      liveUploadErr = F("Falha ao criar arquivo");
    } else {
      liveGate.begin(true, 65536);
    }
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!liveGate.active) return;
    if (!liveGate.take(up.currentSize)) {
      liveUploadErrCode = 413;
      liveUploadErr = F("Arquivo grande demais");
    } else if (uploadFile.write(up.buf, up.currentSize) != up.currentSize) {
      liveUploadErrCode = 507;
      liveUploadErr = F("Memoria cheia");
    }
    if (liveUploadErr.length()) {
      liveGate.stop();
      uploadFile.close();
      LittleFS.remove(F("/live.tmp"));
    }
  } else if (up.status == UPLOAD_FILE_END || up.status == UPLOAD_FILE_ABORTED) {
    bool ok = liveGate.active && up.status == UPLOAD_FILE_END && liveGate.bytes > 0;
    liveGate.stop();
    if (uploadFile) uploadFile.close();
    if (!ok) {
      LittleFS.remove(F("/live.tmp"));
      if (!liveUploadErr.length()) {
        liveUploadErrCode = 400;
        liveUploadErr = F("Envio incompleto");
      }
    }
  }
}

static uint32_t showFim;
static bool showVisto;

// ---------- painel na memória de arquivos ----------
// O painel (~19 KB comprimido) não ocupa a flash do programa: fica em /www/<hash>.gz, onde <hash> são os
// 24 primeiros hex do SHA-256 do arquivo, calculado aqui ao receber. O firmware só serve o arquivo com o
// PANEL_HASH desta versão (web.h); sem ele, manda o carregador, que baixa o painel do site (com SRI) e
// envia para /api/panel. Um arquivo qualquer enviado ali só ganha outro nome e nunca é servido; aceitar
// outros hashes deixa o painel instalar o da próxima versão antes de gravar o firmware novo.
static UploadGate panelGate;

static String panelResult;
static uint8_t panelErr;  // 1 = sem memória de arquivos, 2 = memória cheia / falha de escrita, 3 = envio inválido

static void handlePanelUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    if (uploadFile) uploadFile.close();
    panelGate.begin(false, 0);
    panelResult = "";
    panelErr = 0;
    if (!panelOk() || !uploadAuthed()) {
      server.client().stop();  // sem login: não lê o painel recusado
      return;
    }
    if (!fsOk) { panelErr = 1; return; }
    if (LittleFS.exists("/www")) {
      Dir dir = LittleFS.openDir("/www");
      std::vector<String> old;
      while (dir.next())
        if (!dir.fileName().equals(F(PANEL_HASH ".gz"))) old.push_back(dir.fileName());
      for (const String &n : old) LittleFS.remove("/www/" + n);
    } else LittleFS.mkdir("/www");
    uploadFile = LittleFS.open(F("/www/_novo"), "w");
    if (!uploadFile) { panelErr = 2; return; }
    br_sha256_init(&uploadSha);
    panelGate.begin(true, 65536);
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!panelGate.active) return;
    bool lim = !panelGate.take(up.currentSize);
    if (lim || uploadFile.write(up.buf, up.currentSize) != up.currentSize) {
      panelErr = lim ? 3 : 2;
      panelGate.stop();
      uploadFile.close();
      LittleFS.remove(F("/www/_novo"));
      return;
    }
    br_sha256_update(&uploadSha, up.buf, up.currentSize);
  } else if (up.status == UPLOAD_FILE_END || up.status == UPLOAD_FILE_ABORTED) {
    bool ok = panelGate.active && up.status == UPLOAD_FILE_END && panelGate.bytes > 18;
    panelGate.stop();
    if (uploadFile) uploadFile.close();
    if (!ok) {
      LittleFS.remove(F("/www/_novo"));
      if (!panelErr) panelErr = 3;
      return;
    }
    uint8_t d[32];
    br_sha256_out(&uploadSha, d);
    char hex[25];
    for (int i = 0; i < 12; i++) snprintf(hex + i * 2, 3, "%02x", d[i]);
    String name = String("/www/") + hex + ".gz";
    LittleFS.remove(name);
    if (!LittleFS.rename(F("/www/_novo"), name)) {
      LittleFS.remove(F("/www/_novo"));
      panelErr = 2;
      return;
    }
    // guarda só o desta versão e o recém-chegado (o da próxima, durante uma atualização)
    Dir dir = LittleFS.openDir("/www");
    std::vector<String> old;
    while (dir.next())
      if (dir.fileName() != String(hex) + ".gz" && !dir.fileName().equals(F(PANEL_HASH ".gz"))) old.push_back(dir.fileName());
    for (const String &n : old) LittleFS.remove("/www/" + n);
    panelResult = hex;
  }
}

// ---------- pacote de idioma da tela (/lang.pack) ----------
// O painel baixa o pacote do site (com SRI) e envia aqui. Só entra um arquivo LNG1 conferido por inteiro
// (lang_pack_core.h); ele chega em /lang.tmp e só então substitui o anterior. Até 16 KB.
static UploadGate langGate;
static uint8_t langErr;  // 1 = sem memória de arquivos, 2 = memória cheia / falha de escrita, 3 = pacote inválido
static bool langDone;

static void handleLangUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    if (uploadFile) uploadFile.close();
    langGate.begin(false, 0);
    langDone = false;
    langErr = 0;
    if (!panelOk() || !uploadAuthed()) {
      server.client().stop();  // sem login: não lê o pacote recusado
      return;
    }
    if (!fsOk || recoveryMode) { langErr = 1; return; }
    uploadFile = LittleFS.open(F("/lang.tmp"), "w");
    if (!uploadFile) { langErr = 2; return; }
    langGate.begin(true, LP_MAX);
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!langGate.active) return;
    bool lim = !langGate.take(up.currentSize);
    if (lim || uploadFile.write(up.buf, up.currentSize) != up.currentSize) {
      langErr = lim ? 3 : 2;
      langGate.stop();
      uploadFile.close();
      LittleFS.remove(F("/lang.tmp"));
    }
  } else if (up.status == UPLOAD_FILE_END || up.status == UPLOAD_FILE_ABORTED) {
    bool ok = langGate.active && up.status == UPLOAD_FILE_END;
    langGate.stop();
    if (uploadFile) uploadFile.close();
    if (!ok || !langPackCheckTmp()) {
      LittleFS.remove(F("/lang.tmp"));
      if (!langErr) langErr = 3;
      return;
    }
    langPackClose();
    LittleFS.remove(F("/lang.pack"));
    if (!LittleFS.rename(F("/lang.tmp"), F("/lang.pack"))) {
      LittleFS.remove(F("/lang.tmp"));
      langErr = 2;
      uiSetLang(cfg.lang);  // o anterior já saiu: inglês até um envio dar certo
      return;
    }
    fsInfoAt = 0;
    if (cfg.lang == LANG_PACK && langPackOpen()) uiSetLang(cfg.lang);
    else if (cfg.lang == LANG_PACK) uiSetLang(cfg.lang);
    langDone = true;
  }
}

// ETag = PANEL_HASH: o navegador revalida sempre (no-cache) e, com o painel desta versão em cache, recebe 304 sem
// corpo em vez dos ~30 KB. Depois de um OTA o hash é outro, então o If-None-Match antigo não bate e vem o painel
// novo. O 304 só sai depois do login (readOk) e só com /www/<hash>.gz presente: o carregador não leva ETag.
static void sendPanel() {
  if (!readOk()) return;  // com senha, o navegador pede o login já ao abrir o painel
  secHeaders();
  server.sendHeader("Cache-Control", "no-cache");  // depois de atualizar o firmware, o navegador busca o painel novo
  File f = fsOk ? LittleFS.open("/www/" PANEL_HASH ".gz", "r") : File();
  if (f) {
    server.sendHeader(F("ETag"), F("\"" PANEL_HASH "\""));
    // Comparar pelo tamanho também: o core 3.1.2 "limpa" o cabeçalho de um pedido para o outro com String::clear(),
    // que só zera o tamanho e deixa os bytes. Pelo c_str(), um pedido sem If-None-Match via o ETag do pedido anterior
    // e recebia 304 vazio (página em branco, até em aba anônima) até o relógio reiniciar.
    const String &inm = server.header(F("If-None-Match"));
    if (inm.length() == sizeof("\"" PANEL_HASH "\"") - 1 && !strcmp_P(inm.c_str(), PSTR("\"" PANEL_HASH "\""))) server.send(304);
    else server.streamFile(f, "text/html");  // .gz: o servidor manda "Content-Encoding: gzip"
    f.close();
    return;
  }
  server.sendHeader("Content-Encoding", "gzip");
  server.send_P(200, "text/html", (PGM_P)LOADER_HTML_GZ, sizeof(LOADER_HTML_GZ));
}

// Endereço de cada aba do painel (/focus etc.): o painel é o mesmo do "/", e ele abre na aba do caminho. Mesmos nomes e
// mesma ordem do ABAS em web/index.html (sim/painel_etag_test.cjs confere). Fixos: favoritos e documentação dependem
// deles. Caminho exato, só minúsculas e sem barra no fim. Fica no onNotFound, e não em cinco server.on, porque cada
// server.on deixa um handler no heap para sempre.
static bool panelPath(const char *u) {
  static const char P[] PROGMEM = "/clock\0/focus\0/photos\0/settings\0/miniapps\0";
  for (const char *p = P; pgm_read_byte(p); p += strlen_P(p) + 1)
    if (!strcmp_P(u, p)) return true;
  return false;
}

// Endereço desconhecido no modo normal: aba do painel (GET), senão a Alexa (/api/<usuário>/lights...) ou 404.
static void webNotFound() {
  if (server.method() == HTTP_GET && panelPath(server.uri().c_str())) sendPanel();
  else alexaApi();
}

// Miniapp instalado com um firmware anterior: o <id>.txt tem só 3 linhas, sem os campos de fora. Acha os campos lendo
// o .json em pedaços de 64 B, sem carregar o pacote no motor (o que trocaria o mostrador ativo). Só lê: quem chama
// grava a 4ª linha depois de percorrer o diretório (facesFieldsSave), uma vez só por pacote.
static String facesFieldsScan(const String &id) {
  File j = LittleFS.open("/faces/" + id + ".json", "r");
  if (!j) return String();
  FieldScan sc;
  sc.begin();
  uint8_t b[64];
  for (int n; (n = j.read(b, sizeof b)) > 0;)
    for (int i = 0; i < n; i++) sc.feed((char)b[i]);
  j.close();
  return String(sc.out);
}

// grava a 4ª linha dos .txt antigos achados na listagem: "id\tcampos\n" por pacote. Mostrador comum também
// ganha a linha (vazia), e da próxima listagem em diante nada é lido nem gravado de novo.
static void facesFieldsSave(const String &pend) {
  for (int a = 0, e; (e = pend.indexOf('\n', a)) > a; a = e + 1) {
    int tab = pend.indexOf('\t', a);
    File t = LittleFS.open("/faces/" + pend.substring(a, tab) + ".txt", "a");
    if (!t) continue;
    t.print(pend.substring(tab + 1, e));
    t.print('\n');
    t.close();
  }
}

void setupWeb() {
  server.collectHeaders("X-SmallTV", "Content-Length", "Authorization", "Origin", "X-Firmware-Sig");
  // painel: o desta versão na memória de arquivos ou, sem ele, o carregador que o instala
  server.on("/", HTTP_GET, sendPanel);
  server.on(F("/api/panel"), HTTP_POST, [] {
    if (!guard()) return;
    if (panelResult.length()) server.send(200, "text/plain", panelResult.equals(F(PANEL_HASH)) ? "ok" : String(F("guardado ")) + panelResult);
    else if (panelErr == 1) server.send_P(500, PSTR("text/plain"), PSTR("Memoria indisponivel"));
    else if (panelErr == 2) server.send_P(507, PSTR("text/plain"), PSTR("Memoria cheia"));
    else server.send_P(400, PSTR("text/plain"), PSTR("Painel invalido"));
  }, handlePanelUpload);
  server.on(F("/api/lang"), HTTP_POST, [] {
    if (!guard()) return;
    if (langDone) server.send_P(200, PSTR("text/plain"), PSTR("ok"));
    else if (langErr == 1) server.send_P(500, PSTR("text/plain"), PSTR("Memoria indisponivel"));
    else if (langErr == 2) server.send_P(507, PSTR("text/plain"), PSTR("Memoria cheia"));
    else server.send_P(400, PSTR("text/plain"), PSTR("Pacote de idioma invalido"));
  }, handleLangUpload);
  server.on(F("/api/state"), HTTP_GET, sendState);
  server.on(F("/api/stats"), HTTP_GET, sendStats);
  server.on(F("/api/crash"), HTTP_POST, [] {  // "Limpar" do painel
    if (!guard()) return;
    crashRec.magic = 0;
    crashMins = 0;
    EEPROM.put(CRASH_OFF, crashRec);
    EEPROM.commit();
    sendOk();
  });
  // avisos de fim de fase: GET lê, POST (w, b) grava, POST test=w|b chama o endereço e devolve o código
  server.on(F("/api/hooks"), HTTP_GET, [] {
    if (!guard()) return;  // os links levam o código da conta do serviço
    server.sendHeader("Cache-Control", F("no-store"));
    String j;
    j.reserve((hookWork.length() + hookBreak.length()) * 2 + 20);
    j = F("{\"w\":\"");
    jsonEscapeAppend(j, hookWork.c_str());
    j += F("\",\"b\":\"");
    jsonEscapeAppend(j, hookBreak.c_str());
    j += F("\"}");
    server.send(200, PSTR("application/json"), j);
  });
  server.on(F("/api/hooks"), HTTP_POST, [] {
    if (!guard()) return;
    if (server.hasArg("test")) {
      diagWhere = 2;
      int code = hookFire(server.arg("test") == "b" ? hookBreak : hookWork);
      for (uint32_t t0 = millis(); code == HTTP_WAIT && millis() - t0 < DnsCache::WAIT + 500; delay(5))  // teste manual: espera o nome
        code = hookFire(server.arg("test") == "b" ? hookBreak : hookWork);
      server.send(200, "text/plain", String(code));
      return;
    }
    String work = hookClean(server.arg("w")), pause = hookClean(server.arg("b"));
    String rawWork = server.arg("w"), rawPause = server.arg("b");
    rawWork.trim(); rawPause.trim();
    if ((rawWork.length() && !work.length()) || (rawPause.length() && !pause.length())) {
      server.send_P(400, PSTR("text/plain"), PSTR("Use um endereco http:// valido (sem espacos ou controles)"));
      return;
    }
    hookWork = work;
    hookBreak = pause;
    File f = fsOk ? LittleFS.open("/hooks.txt", "w") : File();
    bool saved = f;  // close() zera o arquivo: o resultado precisa ser lido antes
    if (f) {
      f.print(hookWork + "\n" + hookBreak + "\n");
      f.close();
    }
    server.send_P(saved ? 200 : 500, PSTR("text/plain"), saved ? PSTR("ok") : PSTR("falhou"));
  });
  // Sessões criadas no painel: o arquivo é a fonte compartilhada por todos os navegadores.
  server.on(F("/api/sessoes"), HTTP_GET, [] {
    if (!readOk()) return;
    sendSessoes();
  });
  server.on(F("/api/sessoes"), HTTP_POST, [] {
    if (!guard()) return;
    if (!fsOk) {
      server.send_P(500, PSTR("text/plain"), PSTR("memoria indisponivel"));
      return;
    }
    if (!server.hasArg("t")) {
      server.send_P(400, PSTR("text/plain"), PSTR("lista ausente"));
      return;
    }
    const String &texto = server.arg("t");
    SessoesErro erro = sessoesValidar(texto.c_str(), texto.length());
    if (erro != SESSOES_OK) {
      server.send_P(400, PSTR("text/plain"), sessoesErroTexto(erro));
      return;
    }
    LittleFS.remove(F("/sessoes.tmp"));
    File f = LittleFS.open(F("/sessoes.tmp"), "w");
    SessoesGrava contexto = {&f, (bool)f, 0};
    if (contexto.ok) sessoesLer(texto.c_str(), texto.length(), sessoesGravaLinha, &contexto);
    if (f) {
      f.flush();
      f.close();
    }
    // flush e close não informam falha (flash cheia): só troca o arquivo bom se o tmp releu com o tamanho certo
    if (contexto.ok) {
      File v = LittleFS.open(F("/sessoes.tmp"), "r");
      contexto.ok = v && v.size() == contexto.bytes;
      if (v) v.close();
    }
    bool salva = contexto.ok && LittleFS.rename(F("/sessoes.tmp"), F("/sessoes.txt"));
    if (!salva) {
      LittleFS.remove(F("/sessoes.tmp"));
      server.send_P(500, PSTR("text/plain"), PSTR("nao foi possivel salvar"));
      return;
    }
    fsInfoAt = 0;
    sendSessoes();
  });
  server.on(F("/api/statsimport"), HTTP_POST, handleStatsImport);
  // lista dos mostradores para a galeria do painel (vem de faces_list.h)
  server.on(F("/api/faces"), HTTP_GET, [] {
    if (!readOk()) return;
    String j;
    j.reserve(704);
    jsonBegin();
    j = '[';
    for (uint8_t t = 0; t < THEME_COUNT; t++) {
      if (t) j += ',';
      j += F("{\"n\":\"");
      char nb[40], db[72];  // nome e descrição estão na flash
      strncpy_P(nb, uiFaceName(t), sizeof nb - 1), nb[sizeof nb - 1] = 0;
      strncpy_P(db, uiFaceDesc(t), sizeof db - 1), db[sizeof db - 1] = 0;
      jsonEscapeAppend(j, nb);
      j += F("\",\"d\":\"");
      jsonEscapeAppend(j, db);
      j += F("\"}");
      if (j.length() > 640) jsonFlush(j);
    }
    // pacotes instalados: nome/descrição/autor (e os campos de fora, na 4ª linha) vêm do <id>.txt gravado na instalação
    if (fsOk) {
      String pend;  // .txt antigos: a 4ª linha é gravada depois do laço, não durante a leitura do diretório
      Dir d = LittleFS.openDir("/faces");
      while (d.next()) {
        String fn = d.fileName();
        if (!fn.endsWith(".json") || fn.startsWith("_")) continue;
        String id = fn.substring(0, fn.length() - 5), name = id, desc, author, campos;
        File t = LittleFS.open("/faces/" + id + ".txt", "r");
        if (t) {
          t.setTimeout(0);  // em File o fim é definitivo: sem isso, linha sem '\n' no fim esperava 1 s do Stream
          name = t.readStringUntil('\n');
          desc = t.readStringUntil('\n');
          author = t.readStringUntil('\n');
          bool velho = !t.available();  // .txt de antes da 4ª linha (instalado com um firmware anterior)
          campos = velho ? String() : t.readStringUntil('\n');
          t.close();
          if (velho) {
            campos = facesFieldsScan(id);
            pend += id + '\t' + campos + '\n';
          }
        }
        j += F(",{\"n\":\"");
        jsonEscapeAppend(j, name.c_str());
        j += F("\",\"d\":\"");
        jsonEscapeAppend(j, desc.c_str());
        j += F("\",\"a\":\"");
        jsonEscapeAppend(j, author.c_str());
        j += F("\",\"pkg\":\"");
        j += id;
        for (char c : campos)  // só [a-z0-9_,]: qualquer outra coisa no arquivo e a lista não vale
          if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == ',')) { campos = ""; break; }
        if (campos.length()) {  // miniapp: os campos de fora que ele lê
          j += F("\",\"x\":\"");
          j += campos;
        }
        j += F("\"}");
        if (j.length() > 640) jsonFlush(j);
      }
      if (pend.length()) facesFieldsSave(pend);
    }
    j += "]";
    jsonEnd(j);
  });
  // prévia PNG de um mostrador para a galeria do painel. As dos embutidos ficam no site (geradas pelo
  // simulador, sem ocupar a flash do relógio); as dos pacotes instalados, no LittleFS.
  server.on("/face", HTTP_GET, [] {
    if (!readOk()) return;
    if (server.hasArg("pkg")) {  // prévia de pacote instalado (/faces/<id>.png, se veio junto)
      const String &id = server.arg("pkg");
      File f = fsOk && idOk(id) ? LittleFS.open("/faces/" + id + ".png", "r") : File();
      if (!f) {
        sendCode(404);
        return;
      }
      server.sendHeader("Cache-Control", F("max-age=300"));
      secHeaders();
      server.streamFile(f, F("image/png"));
      f.close();
      return;
    }
    int t = server.arg("t").toInt();
    if (t < 0 || t >= THEME_COUNT) {
      sendCode(404);
      return;
    }
    server.sendHeader("Location", String(F("https://davicorrea0.github.io/smalltv-pomodoro/img/faces/face-")) + t + ".png");
    sendCode(302);
  });
  // anti-fantasma: v=0..63 aplica e mostra a estampa (3 min); save=1 guarda; stop=1 volta ao salvo
  server.on(F("/api/vcom"), HTTP_POST, [] {
    if (!guard()) return;
    if (server.hasArg("v")) {
      int v = server.arg("v").toInt();
      vcomTest = v < 0 ? 0 : v > 0x3F ? 0x3F : v;
      applyVcom(vcomTest);
      if (!vcomTestUntil) vcomDraw = 2;
      else if (vcomDraw < 1) vcomDraw = 1;
      vcomTestUntil = millis() + 180000;
      if (!vcomTestUntil) vcomTestUntil = 1;
    }
    if (server.arg("save") == "1") {
      cfg.vcom = vcomTest;
      cfg.vcomChk = cfg.vcom ^ 0xDA;
      saveSettings();
    }
    if (server.arg("save") == "1" || server.arg("stop") == "1") vcomTestUntil = millis();  // o loop encerra
    server.send(200, PSTR("application/json"), String(F("{\"vcom\":")) + cfg.vcom + "}");
  });
  // cor quente à noite: v=0..100 mostra a aparência noturna por 15 s (sem salvar); v=0 ou stop=1 encerra
  server.on(F("/api/warm"), HTTP_POST, [] {
    if (!guard()) return;
    int v = server.arg("v").toInt();
    warmPreview = v < 0 ? 0 : v > 100 ? 100 : v;
    warmPreviewUntil = server.arg("stop") == "1" || !warmPreview ? 0 : (millis() + 15000) | 1;
    bool conj = warmPreviewUntil && server.arg("c") == "1";  // tabela conjugada, só para comparar na tela
    if (conj != warmConj) warmSent = -1;
    warmConj = conj;
    updateBrightness(true);
    server.send(200, PSTR("application/json"), String(F("{\"warm\":")) + cfg.warm + "}");
  });
  server.on(F("/api/cmd"), HTTP_POST, [] {
    if (!guard()) return;
    if (server.arg("c") == "preview") {
      int t = server.arg("t").toInt();
      bool ok = t >= 0 && t < THEME_COUNT;
      if (server.hasArg("pkg")) {  // prévia de pacote: libera álbum antes para caber no heap até a prévia acabar
        if (inAlbum) stopAlbum();
        ok = loadPack(server.arg("pkg"));
        t = THEME_PACK;
      }
      if (ok) {
        previewTheme = t;
        previewUntil = millis() + 15000;
        viewUntil = millis() + 15000;  // o álbum não interrompe a prévia
      }
    }
    command(server.arg("c"));
    sendState();
  });
  // Dados e troca temporária de tela vindos de fora (Home Assistant, scripts). Contrato: appdata.h e
  // docs/HOME-ASSISTANT.md. Só com a chave de escrita (/apps.key, criada no painel), nunca com a senha do painel.
  server.on(F("/api/apps/data"), HTTP_POST, [] {
    if (!appsWriteAuth()) return;
    const String &b = server.arg("plain");
    if (b.length() > APPDATA_BODY_MAX) { server.send_P(413, PSTR("text/plain"), PSTR("corpo grande demais")); return; }
    const char *err = appDataPut(b.c_str(), b.length(), millis());
    if (err) server.send_P(400, PSTR("text/plain"), err);
    else server.send_P(200, PSTR("application/json"), PSTR("{\"ok\":true}"));
  });
  // Mostra agora um pacote instalado usando a mesma prévia que o painel; não grava configuração nem acorda a tela.
  server.on(F("/api/apps/show"), HTTP_POST, [] {
    if (!appsWriteAuth()) return;
    const String &b = server.arg("plain");
    if (b.length() > APPSHOW_BODY_MAX) { server.send_P(413, PSTR("text/plain"), PSTR("corpo grande demais")); return; }
    char pkg[24];
    uint8_t secs;
    const char *err = appShowParse(b.c_str(), b.length(), pkg, sizeof pkg, &secs);
    if (err) { server.send_P(400, PSTR("text/plain"), err); return; }
    // tela livre (o show interrompe o álbum) e, em tempo decorrido sem sinal (a volta do millis() não pode deixar a recusa presa), fora dos 60 s depois do último show
    if (!telaLivre(true) || (showVisto && (uint32_t)(millis() - showFim) < 60000UL)) {
      server.send_P(409, PSTR("text/plain"), PSTR("ocupado"));
      return;
    }
    String path = String(F("/faces/")) + pkg + F(".json");
    if (!fsOk || !LittleFS.exists(path)) {
      server.send_P(404, PSTR("text/plain"), PSTR("pacote nao instalado"));
      return;
    }
    if (inAlbum) stopAlbum();  // o GIF em andamento segura ~24 KB: sem isso a carga falharia justo com o álbum tocando
    if (!loadPack(pkg)) {
      restoreActivePack();
      server.send_P(503, PSTR("text/plain"), PSTR("sem memoria"));
      return;
    }
    previewTheme = THEME_PACK;
    previewUntil = millis() + (uint32_t)secs * 1000UL;
    if (!previewUntil) previewUntil = 1;
    viewUntil = previewUntil;
    showFim = previewUntil;
    showVisto = true;
    alignas(4) char reply[24];
    snprintf_P(reply, sizeof reply, PSTR("{\"ok\":true,\"s\":%u}"), (unsigned)secs);
    server.send_P(200, PSTR("application/json"), reply, strlen(reply));
  });
  // Mensagem curta na tela, só na RAM e sem acordar o aparelho.
  server.on(F("/api/notify"), HTTP_POST, [] {
    if (!appsWriteAuth()) return;
    const String &b = server.arg("plain");
    if (b.length() > NOTIFY_BODY_MAX) { server.send_P(413, PSTR("text/plain"), PSTR("corpo grande demais")); return; }
    char text[49];
    uint8_t secs, pause;
    const char *err = notifyParse(b.c_str(), b.length(), text, sizeof text, &secs, &pause);
    if (err) { server.send_P(400, PSTR("text/plain"), err); return; }
    uint32_t now = millis();
    if (!telaLivre(true, pause != 0)) {
      server.send_P(409, PSTR("text/plain"), PSTR("ocupado"));
      return;
    }
    if (notifyRateLimited(now)) {
      server.sendHeader(F("Retry-After"), F("3"));
      server.send_P(429, PSTR("text/plain"), PSTR("devagar"));
      return;
    }
    if (inAlbum) stopAlbum();
    notifyStart(text, secs, pause != 0, now);  // substitui a anterior
    memset(text, 0, sizeof text);
    char reply[24];
    snprintf_P(reply, sizeof reply, PSTR("{\"ok\":true,\"s\":%u}"), (unsigned)secs);
    server.send_P(200, PSTR("application/json"), reply, strlen(reply));
  });
  server.on(F("/api/notify"), HTTP_DELETE, [] {
    if (!appsWriteAuth()) return;
    notifyClear();
    server.send_P(200, PSTR("application/json"), PSTR("{\"ok\":true}"));
  });
  // Foto ao vivo para camadas "$live" dos miniapps (ex.: capa do álbum no player): só com a chave de escrita.
  server.on(F("/api/apps/image"), HTTP_POST, [] {
    const bool seen = liveUploadSeen, authed = liveUploadAuthed;
    const uint16_t errCode = liveUploadErrCode;
    const String err = liveUploadErr;
    liveUploadSeen = liveUploadAuthed = false;
    liveUploadErrCode = 0;
    liveUploadErr = "";
    if (!seen) {
      if (!appsWriteAuth()) return;
      if (server.arg("clear") == "1") {
        liveImageClear();
        server.send_P(200, PSTR("application/json"), PSTR("{\"ok\":true,\"cleared\":true}"));
      } else {
        server.send_P(400, PSTR("text/plain"), PSTR("Envie um arquivo JPEG ou clear=1"));
      }
      return;
    }
    if (!authed) {
      if (!panelOk()) { deny(); return; }
      server.send(errCode ? errCode : 401, "text/plain", err);
      return;
    }
    if (err.length()) {
      LittleFS.remove(F("/live.tmp"));
      server.send(errCode ? errCode : 400, "text/plain", err);
      return;
    }
    JpgResult r = validJpg(F("/live.tmp"));
    if (r != JPG_OK) {
      LittleFS.remove(F("/live.tmp"));
      server.send_P(r == JPG_NOMEM ? 503 : 400, PSTR("text/plain"),
                    r == JPG_NOMEM ? PSTR("Sem memoria") : PSTR("JPG invalido"));
      return;
    }
    LittleFS.remove(F("/live.jpg"));
    if (!LittleFS.rename(F("/live.tmp"), F("/live.jpg"))) {
      LittleFS.remove(F("/live.tmp"));
      server.send_P(500, PSTR("text/plain"), PSTR("Falha ao salvar"));
      return;
    }
    liveImageSet();
    alignas(4) char reply[32];
    snprintf_P(reply, sizeof reply, PSTR("{\"ok\":true,\"ver\":%lu}"), (unsigned long)liveImageVersion());
    server.send_P(200, PSTR("application/json"), reply, strlen(reply));
  }, handleLiveImageUpload);
  // valores guardados agora (painel e depuração): {"on":1,"f":[["temp","22",840],...]}, o último número em segundos
  server.on(F("/api/apps/data"), HTTP_GET, [] {
    if (!readOk()) return;
    char key[33];
    String j = F("{\"on\":");
    j += appsKeyLoad(key) ? '1' : '0';
    memset(key, 0, sizeof key);
    j += F(",\"f\":[");
    const char *k, *v;
    uint32_t left, now = millis();
    for (int i = 0; appDataAt(i, now, &k, &v, &left); i++) {
      j += i ? F(",[\"") : F("[\"");
      j += k;
      j += F("\",\"");
      jsonEscapeAppend(j, v);
      j += F("\",");
      j += left;
      j += ']';
    }
    j += F("]}");
    server.send(200, F("application/json"), j);
  });
  // chave de escrita: c=show devolve a atual, c=new cria ou troca, c=off apaga (desliga a rota). Fica só em /apps.key,
  // fora da EEPROM e do backup do painel. POST com guard() também para mostrar: a chave não sai num GET.
  server.on(F("/api/appskey"), HTTP_POST, [] {
    if (!guard()) return;
    const String c = server.arg("c");
    bool ok = fsOk;
    if (ok && c == "new") {
      char k[33];
      snprintf_P(k, sizeof k, PSTR("%08x%08x%08x%08x"), ESP.random(), ESP.random(), ESP.random(), ESP.random());
      File f = LittleFS.open(F("/apps.key"), "w");
      ok = f && f.print(k) == 32;
      if (f) f.close();
      memset(k, 0, sizeof k);
      if (!ok) LittleFS.remove(F("/apps.key"));
      appsKeyInvalidate();
    } else if (ok && c == "off") {
      LittleFS.remove(F("/apps.key"));
      appsKeyInvalidate();
      appDataClear();
      liveImageClear();
    }
    char key[33];
    String j = F("{\"key\":\"");
    if (appsKeyLoad(key)) j += key;
    memset(key, 0, sizeof key);
    j += F("\"}");
    server.send(ok ? 200 : 500, F("application/json"), j);
  });
  server.on(F("/api/settings"), HTTP_POST, [] {
    if (!guard()) return;
    cfg.work = argRange("work", cfg.work, 1, 99);
    cfg.shortBreak = argRange("short", cfg.shortBreak, 1, 99);
    cfg.longBreak = argRange("long", cfg.longBreak, 1, 99);
    cfg.longEvery = argRange("every", cfg.longEvery, 1, 8);
    uint8_t cycles = argRange("cycles", cfg.cycles, 0, 99);
    if (cycles != cfg.cycles) sessionFoci = 0;
    cfg.cycles = cycles;
    cfg.brightness = argRange("bri", cfg.brightness, 5, 100);  // mínimo 5: com 0 a tela apagaria
    cfg.autoStart = argRange("auto", cfg.autoStart, 0, 1);
    cfg.hour12 = argRange("h12", cfg.hour12, 0, 1);
    if (server.hasArg("theme") && server.arg("theme").length()) {  // embutido: libera o motor de pacotes
      cfg.theme = argRange("theme", cfg.theme, 0, THEME_COUNT - 1);
      facePackUnload();
    }
    if (server.hasArg("pkg")) {
      if (inAlbum) stopAlbum();  // GIFs do álbum ocupam ~24 KB de heap: libera antes de carregar o pacote
      if (loadPack(server.arg("pkg"))) {
        cfg.theme = THEME_PACK;
        strlcpy(cfg.facePkg, server.arg("pkg").c_str(), sizeof cfg.facePkg);
      }
    }
    uint8_t goal = argRange("goal", cfg.dailyGoal, 1, 30);
    if (goal != cfg.dailyGoal) {  // a sequência é contada com a meta atual
      cfg.dailyGoal = goal;
      statsCompute();
    }
    cfg.activity = argRange("act", cfg.activity, 0, ACT_COUNT - 1);
    uint8_t lang = argRange("lang", cfg.lang, 0, LANG_PACK);
    if (lang != cfg.lang) {
      cfg.lang = lang;
      if (lang != LANG_PACK) langPackClose();  // o arquivo fica aberto só com o pacote em uso
      else if (fsOk && !recoveryMode && !langPackOn()) langPackOpen();
      uiSetLang(lang);
    }
    uint8_t bgr = argRange("bgr", cfg.bgr, 0, 1), inv = argRange("inv", cfg.invert, 0, 1),
            flip = argRange("flip", cfg.flip, 0, 1);
    bool panelChanged = bgr != cfg.bgr || inv != cfg.invert || flip != cfg.flip;
    cfg.bgr = bgr;
    cfg.invert = inv;
    cfg.flip = flip;
    cfg.mode = argRange("mode", cfg.mode, 0, 2);
    cfg.albumDelay = argRange("delay", cfg.albumDelay, 3, 255);
    uint8_t prevAclk = cfg.albumClock, prevAinfo = cfg.albumInfo;
    cfg.albumClock = argRange("aclk", cfg.albumClock, 0, 7);
    cfg.albumInfo = argRange("ainfo", cfg.albumInfo, 0, 1);
    cfg.albumShuffle = argRange("shuffle", cfg.albumShuffle == ALBUM_SHUFFLE_ON, 0, 1) ? ALBUM_SHUFFLE_ON : 0;
    cfg.nightOn = argRange("non", cfg.nightOn, 0, 1);
    cfg.nightStart = argRange("nstart", cfg.nightStart, 0, 23);
    cfg.nightEnd = argRange("nend", cfg.nightEnd, 0, 23);
    cfg.nightBri = argRange("nbri", cfg.nightBri, 0, 100);
    cfg.nightSun = argRange("nsun", cfg.nightSun, 0, 1);
    cfg.warm = argRange("warm", cfg.warm, 0, 100);
    cfg.lcdGreen = argRange("lcdg", cfg.lcdGreen, 0, 1);
    uint8_t animOff = argRange("animoff", cfg.animOff, 0, 1);
    if (animOff != cfg.animOff) uiInvalidate();  // o mostrador troca na hora entre animado e o quadro fixo
    cfg.animOff = animOff;
    uint8_t focusHide = argRange("focushide", cfg.focusHide, 0, 1);
    if (focusHide != cfg.focusHide) uiInvalidate();  // a contagem de focos e a umidade trocam na hora
    cfg.focusHide = focusHide;
    cfg.rotMin = argRange("rotmin", cfg.rotMin, 0, 240);
    cfg.alexa = argRange("alexa", cfg.alexa, 0, 1);
    alexaBegin();  // ligada agora: começa a responder à descoberta sem reiniciar
    if (server.hasArg("rot")) rotSet(server.arg("rot"));
    if (server.hasArg("rott")) rotTimesSet(server.arg("rott"));
    uint8_t won = argRange("won", cfg.weatherOn, 0, 1);
    uint8_t fahr = argRange("fahr", cfg.fahr, 0, 1), rain = argRange("rain", cfg.rainAlert, 0, 1);
    cfg.beta = argRange("beta", cfg.beta, 0, 1);
    if (fahr != cfg.fahr || rain != cfg.rainAlert) uiInvalidate();  // números e aviso mudam na tela
    cfg.fahr = fahr;
    cfg.rainAlert = rain;
    const String &color = server.arg("color");
    if (color.length() == 7 && color[0] == '#') {
      long v = strtol(color.c_str() + 1, nullptr, 16);
      cfg.colR = v >> 16;
      cfg.colG = v >> 8;
      cfg.colB = v;
    }
    // aspas ou barra quebrariam o JSON de /api/state e travariam o painel
    String tz = server.arg("tz");
    tz.trim();
    if (tz.length() > 0 && safeText(tz)) {
      strlcpy(cfg.tz, tz.c_str(), sizeof(cfg.tz));
      applyTimezone();
    }
    bool newPlace = false;
    // fora de ±90/±180 não é lugar; também impede estouro na conversão decimal do estado
    float lat = parseDec(server.arg("lat")), lon = parseDec(server.arg("lon"));
    if (server.hasArg("lat") && server.hasArg("lon") && safeText(server.arg("city")) && fabsf(lat) <= 90 && fabsf(lon) <= 180) {
      cfg.lat = lat;
      cfg.lon = lon;
      strlcpy(cfg.city, server.arg("city").c_str(), sizeof(cfg.city));
      newPlace = true;
    }
    if (newPlace || won != cfg.weatherOn) {
      cfg.weatherOn = won;
      wx.ok = false;
      wx.rainIn = 0;
      sunRise = sunSet = -1;
      wx.version++;
      wxBack.fails = 0;
      wxBack.now();  // busca o clima já
    }
    // Brilho, horário noturno e opções que não aparecem na tela: sem apagar e redesenhar tudo, que piscaria
    // a cada movimento do controle (junto com a rampa do brilho) e sem regravar a EEPROM a cada passo do slider.
    static const char Q0[] PROGMEM = "bri", Q1[] PROGMEM = "non", Q2[] PROGMEM = "nstart", Q3[] PROGMEM = "nend";
    static const char Q4[] PROGMEM = "nbri", Q5[] PROGMEM = "nsun", Q6[] PROGMEM = "warm", Q7[] PROGMEM = "lcdg";
    static const char Q8[] PROGMEM = "beta", Q9[] PROGMEM = "alexa", Q10[] PROGMEM = "rotmin", Q11[] PROGMEM = "cycles";
    static const char Q12[] PROGMEM = "aclk", Q13[] PROGMEM = "ainfo", Q14[] PROGMEM = "animoff", Q15[] PROGMEM = "focushide";
    static const char *const QUIET[] PROGMEM = {Q0, Q1, Q2, Q3, Q4, Q5, Q6, Q7, Q8, Q9, Q10, Q11, Q12, Q13, Q14, Q15};
    bool quiet = true;
    for (int i = 0; quiet && i < server.args(); i++) {
      bool q = false;
      for (size_t k = 0; k < sizeof QUIET / sizeof QUIET[0]; k++) q |= server.argName(i) == FPSTR(pgm_read_ptr(&QUIET[k]));
      quiet = q || server.argName(i) == "plain";
    }
    if (quiet && !panelChanged && !newPlace) saveSettingsDeferred();
    else saveSettings();
    updateBrightness(true);
    if (panelChanged) applyPanel();
    if ((cfg.albumClock != prevAclk || cfg.albumInfo != prevAinfo) && inAlbum) albumClockRefresh(true);
    if (!quiet) {
      uiInvalidate();  // redesenha com a cor/tema novos
      viewUntil = 0;   // reavalia relógio/álbum com o novo modo
    }
    sendState();
  });
  server.on(F("/api/files"), HTTP_GET, sendFiles);
  // instala um pacote de mostrador: valida no motor, usa o "id" do JSON como nome do arquivo
  server.on(F("/api/faceinstall"), HTTP_POST, [] {
    const bool ready = packFaceReady;
    packFaceReady = false;
    if (!guard()) return;
    String msg;
    bool ok = ready && !packUploadError.length() && loadPackFile("/faces/_novo.json", msg), renamed = false;
    String id = ok ? facePackId() : "", name = ok ? facePackName() : "";
    if (ok && id[0] == '_') {  // "_novo" e afins são os temporários do envio
      ok = false;
      msg = F("id invalido");
    }
    if (ok) {
      // sem remove antes: o rename do LittleFS (lfs_rename) troca o destino num commit só; apagar antes abria uma janela
      // em que a queda de energia deixava o mostrador sem nenhuma das duas versões
      renamed = LittleFS.rename("/faces/_novo.json", "/faces/" + id + ".json");
      if (renamed) {
        LittleFS.remove("/faces/" + id + ".png");
        if (LittleFS.exists("/faces/_novo.png")) LittleFS.rename("/faces/_novo.png", "/faces/" + id + ".png");
        File t = LittleFS.open("/faces/" + id + ".txt", "w");  // metadados para a lista do painel
        if (t) {
          char campos[100];  // 4ª linha: os campos de fora que ele lê (miniapp); firmware antigo lê só as 3 primeiras
          facePackFields(campos, sizeof campos);
          t.printf_P(PSTR("%s\n%s\n%s\n%s\n"), facePackName(), facePackDesc(), facePackAuthor(), campos);
          t.close();
        }
      }
    }
    if (!renamed) {
      LittleFS.remove("/faces/_novo.json");
      LittleFS.remove("/faces/_novo.png");
    }
    // o teste carregou o pacote novo no motor; volta ao que estava ativo. Se o novo É o ativo e já está no disco, ele
    // fica: recarregar o mesmo arquivo custava outra carga (~0,3 s) e, sem memória nesse instante, trocava o mostrador
    if (!(renamed && cfg.theme == THEME_PACK && id == cfg.facePkg)) restoreActivePack();
    if (!ok) {
      server.send(400, "text/plain", packUploadError.length() ? packUploadError : String(F("Pacote invalido: ")) + msg);
      return;
    }
    if (!renamed) {
      server.send_P(500, PSTR("text/plain"), PSTR("Falha ao salvar pacote"));
      return;
    }
    String reply;
    reply.reserve(id.length() + name.length() * 2 + 32);
    reply = F("{\"ok\":1,\"id\":\"");
    reply += id;
    reply += F("\",\"name\":\"");
    jsonEscapeAppend(reply, name.c_str());
    reply += F("\"}");
    server.send(200, PSTR("application/json"), reply);
  }, handlePackUpload);
  server.on(F("/api/facedelete"), HTTP_POST, [] {
    if (!guard()) return;
    const String &id = server.arg("pkg");
    if (!fsOk || !idOk(id) || !LittleFS.remove("/faces/" + id + ".json")) {
      server.send_P(400, PSTR("text/plain"), PSTR("Pacote nao encontrado"));
      return;
    }
    LittleFS.remove("/faces/" + id + ".png");
    LittleFS.remove("/faces/" + id + ".txt");
    if (cfg.theme == THEME_PACK && id == cfg.facePkg) {  // era o ativo: volta ao primeiro embutido
      cfg.theme = THEME_MATRIX;
      cfg.facePkg[0] = 0;
      saveSettings();
      facePackUnload();
      uiInvalidate();
    }
    sendOk();
  });
  server.on(F("/api/upload"), HTTP_POST, [] {
    if (!guard()) return;
    if (uploadError.length()) server.send(400, "text/plain", uploadError);
    else sendOk();
  }, handleUpload);
  server.on(F("/api/delete"), HTTP_POST, [] {
    if (!guard()) return;
    const String &f = server.arg("f");
    if (curFile == f) {
      stopAlbum();
      viewUntil = 0;
    }
    if (!fsOk || !mediaPath(f) || !LittleFS.remove(f)) {
      server.send_P(400, PSTR("text/plain"), PSTR("Nao foi possivel apagar"));
      return;
    }
    rebuildAlbum();
    sendOk();
  });
  server.on(F("/api/storage"), HTTP_GET, sendStorage);
  // apaga qualquer arquivo ou pasta da memória, menos o que o relógio precisa (fsKeep)
  server.on(F("/api/fsdelete"), HTTP_POST, [] {
    if (!guard()) return;
    String f = server.arg("f");
    if (!fsOk || !f.startsWith("/") || f.length() < 2 || f.length() > 96 || f.indexOf("..") >= 0 || f.indexOf("//") >= 0 ||
        f.indexOf("/.") >= 0 ||  // o littlefs ignora o componente ".": "/./stats.bin" é o stats.bin e passava pelo fsKeep
        f.endsWith("/") || fsKeep(f) || !LittleFS.exists(f)) {
      server.send_P(400, PSTR("text/plain"), PSTR("Nao foi possivel apagar"));
      return;
    }
    if (curFile == f || curFile.startsWith(f + "/")) {  // o arquivo na tela, ou a pasta dele
      stopAlbum();
      viewUntil = 0;
    }
    File h = LittleFS.open(f, "r");
    bool dir = h && h.isDirectory();
    if (h) h.close();
    bool ok = dir ? fsRemoveAll(f, 0) : LittleFS.remove(f);
    if (ok && f == "/live.jpg") liveImageClear();
    fsInfoAt = 0;  // o uso da memória mudou
    rebuildAlbum();
    server.send_P(ok ? 200 : 500, PSTR("text/plain"), ok ? PSTR("ok") : PSTR("Nao foi possivel apagar"));
  });
  server.on(F("/api/show"), HTTP_POST, [] {
    if (!guard()) return;
    const String &f = server.arg("f");
    if (phase != IDLE) {
      server.send_P(409, PSTR("text/plain"), PSTR("Pomodoro em andamento"));
      return;
    }
    if (!fsOk || !mediaPath(f) || !showAlbumItem(f)) {
      server.send_P(400, PSTR("text/plain"), PSTR("Arquivo invalido"));
      return;
    }
    viewUntil = millis() + cfg.albumDelay * 1000UL;
    sendOk();
  });
  server.on(F("/api/migdone"), HTTP_POST, [] {  // o painel restaurou (ou dispensou) o backup da migração
    if (!guard()) return;
    if (fsMark.magic == FS_MAGIC && fsMark.pend) {
      fsMark.pend = 0;
      EEPROM.put(FS_OFF, fsMark);
      EEPROM.commit();
    }
    sendOk();
  });
  server.on(F("/api/format"), HTTP_POST, [] {
    if (!guard()) return;
    stopAlbum();
    liveImageClear();
    langPackClose();
    uiSetLang(cfg.lang);  // sem o arquivo, a tela fica em inglês até o painel enviar o pacote de novo
    LittleFS.end();
    fsOk = LittleFS.format() && LittleFS.begin();
    if (fsOk) LittleFS.mkdir("/image");
    rebuildAlbum();
    server.send_P(fsOk ? 200 : 500, PSTR("text/plain"), fsOk ? PSTR("ok") : PSTR("falhou"));
    delay(300);
    safeRestart();  // limpa na RAM o que apontava para arquivos apagados (pacote, miniapps, rodízio, avisos)
  });
  // Arquivos de mídia para as miniaturas do painel
  server.on("/fs", HTTP_GET, [] {
    if (!readOk()) return;
    const String &f = server.arg("f");
    File file;
    if (fsOk && mediaPath(f)) file = LittleFS.open(f, "r");
    if (!file) {
      server.send_P(404, PSTR("text/plain"), PSTR("nao encontrado"));
      return;
    }
    server.sendHeader("Cache-Control", F("max-age=2592000"));  // 30 dias: o painel põe &v=<tamanho> na URL
    secHeaders();
    server.streamFile(file, isGif(f) ? F("image/gif") : F("image/jpeg"));
    file.close();
  });
  // Troca a senha do /update. Se já houver senha, exige a atual.
  server.on(F("/api/otapass"), HTTP_POST, [] {
    if (!guard()) return;
    const String &old = server.arg("old");
    if (cfg.otaPass[0] && !constTimeEq(old.c_str(), old.length(), cfg.otaPass, strlen(cfg.otaPass))) {
      authThrottle.fail(requestIp(), millis());
      server.send_P(403, PSTR("text/plain"), PSTR("Senha atual incorreta"));
      return;
    }
    const String &p = server.arg("new");
    if (p.length() >= sizeof(cfg.otaPass)) {
      server.send_P(400, PSTR("text/plain"), PSTR("Senha muito longa (max 23)"));
      return;
    }
    strlcpy(cfg.otaPass, p.c_str(), sizeof(cfg.otaPass));
    authBasicInvalidate();
    saveSettings();
    server.send_P(200, PSTR("text/plain"), p.length() ? PSTR("Senha definida (usuario: admin)") : PSTR("Senha removida"));
  });
  server.on(F("/api/wifiscan"), HTTP_GET, [] {  // lista de redes para o bloco Wi-Fi do painel (?go=1 começa a varredura)
    if (!readOk()) return;
    if (server.hasArg("go") && WiFi.scanComplete() != WIFI_SCAN_RUNNING) {
      WiFi.scanNetworks(true);
      wifiScanAt = millis() | 1;
    }
    int n = WiFi.scanComplete();
    String j = F("{\"cur\":\"");
    jsonEscapeAppend(j, WiFi.SSID().c_str());
    j += F("\",\"scanning\":");
    j += n == WIFI_SCAN_RUNNING ? F("true") : F("false");
    j += F(",\"saved\":");  // quantas redes conhecidas há (só a contagem)
    j += prevWifiCount();
    j += F(",\"nets\":[");
    if (n >= 0) {
      uint8_t pick[12];
      int k = scanPick(n, [](int i, char *d) { strlcpy(d, WiFi.SSID(i).c_str(), 33); },
                       [](int i) { return (int)WiFi.RSSI(i); }, pick, 12);
      for (int i = 0; i < k; i++) {
        j += i ? F(",[\"") : F("[\"");  // [nome, sinal em dBm]
        jsonEscapeAppend(j, WiFi.SSID(pick[i]).c_str());
        j += F("\",");
        j += WiFi.RSSI(pick[i]);
        if (prevWifiKnows(WiFi.SSID(pick[i]).c_str())) j += F(",1");  // [nome, dBm, 1]: já é uma rede conhecida
        j += ']';
      }
      WiFi.scanDelete();  // os resultados não ficam no heap
      wifiScanAt = 0;
    }
    j += F("]}");
    server.sendHeader(F("Cache-Control"), F("no-store"));
    server.send(200, "application/json", j);
  });
  server.on(F("/api/wificonnect"), HTTP_POST, [] {
    if (!guard()) return;
    String ssid = server.arg("s"), psk = server.arg("p");
    bool useSaved = server.arg("saved") == "1";
    if (!psk.length() && ssid.length()) {
      char savedPsk[65] = "";
      if (prevWifiGet(ssid.c_str(), savedPsk, sizeof savedPsk)) {
        psk = savedPsk;
        wipeMem(savedPsk, sizeof savedPsk);
      } else if (useSaved) {
        server.send_P(400, PSTR("text/plain"), PSTR("Rede salva nao encontrada"));
        return;
      }
    }
    if (!wifiCredOk(ssid.c_str(), ssid.length(), psk.c_str(), psk.length())) {
      server.send_P(400, PSTR("text/plain"), PSTR("Dados da rede invalidos"));
      return;
    }
    sendOk();
    delay(300);
    wifiTryNew(ssid, psk);
  });
  server.on(F("/api/wififorget"), HTTP_POST, [] {  // esquece só as redes conhecidas; a atual continua
    if (!guard()) return;
    prevWifiClear();
    sendOk();
  });
  server.on(F("/api/wifireset"), HTTP_POST, [] {
    if (!guard()) return;
    sendOk();
    delay(300);
    WiFi.persistent(true);
    WiFi.disconnect(true);  // com persistent, apaga a rede salva
    prevWifiClear();
    safeRestart();
  });
  setupUpdate();
  server.on(F("/description.xml"), HTTP_GET, sendHueDescription);  // Alexa (ponte Hue)
  server.onNotFound(webNotFound);                                // abas do painel (/focus...) e Alexa (/api/<usuário>/lights...)
  server.begin();
}

// ---------- Wi-Fi: rede salva ou portal de configuração ----------
// Portal próprio no lugar do WiFiManager (~45 KB): o binário precisa caber ao lado do firmware atual.
DNSServer *dns = nullptr;

bool portalMode = false;

// ---------- proteção contra rebaixamento do Wi-Fi (CVE-2020-12638) ----------
// Um beacon falso com o bit de privacidade desligado, junto com um aviso de troca de canal, faz o SDK
// do ESP8266 passar a conversar SEM criptografia com o ponto de acesso de quem está por perto. A
// Espressif não corrigiu isso no NONOS SDK do núcleo Arduino; o contorno conhecido é observar a troca
// do modo de autenticação e reconectar quando ele enfraquece. reconnect() mantém a rede salva
// (disconnect() apagaria a senha) e a nova conexão só aceita WPA ou melhor.
static WiFiEventHandler wifiAuthHandler, wifiDiscHandler;


static volatile bool wifiDowngrade = false;

static int authRank(uint8_t m) { return m == AUTH_OPEN ? 0 : m == AUTH_WEP ? 1 : 2; }  // WPA, WPA2 e misto: 2

// Rede salva por outro firmware (o original) pode não exigir WPA: passa a exigir, como faz o begin() do núcleo
// devolve true se precisou mudar a rede salva
static bool wifiHarden() {
  struct station_config conf;
  if (!wifi_station_get_config_default(&conf) || !conf.password[0]) return false;  // rede aberta salva: nada a exigir
  bool ok = conf.threshold.authmode >= AUTH_WPA_PSK;  // NONOS 2.2: só se conecta a redes com este modo ou melhor
#if (NONOSDK >= (0x30000))
  ok = ok && conf.open_and_wep_mode_disable;
  conf.open_and_wep_mode_disable = 1;
#endif
  if (ok) return false;
  conf.threshold.authmode = AUTH_WPA_PSK;
  wifi_station_set_config(&conf);
  return true;
}

void wifiGuardBegin() {
  wifiAuthHandler = WiFi.onStationModeAuthModeChanged([](const WiFiEventStationModeAuthModeChanged &e) {
    if (authRank(e.newMode) < authRank(e.oldMode)) wifiDowngrade = true;  // trata no loop, fora do SDK
  });
  wifiDiscHandler = WiFi.onStationModeDisconnected([](const WiFiEventStationModeDisconnected &e) {
    if (e.reason == 8) return;
    wifiLastReason = (uint8_t)e.reason;
    if (wifiDiscN < 255) wifiDiscN++;
  });
}

void wifiGuardLoop() {
  if (wifiScanAt && millis() - wifiScanAt > 30000 && WiFi.scanComplete() != WIFI_SCAN_RUNNING) {  // ninguém buscou a lista
    WiFi.scanDelete();
    wifiScanAt = 0;
  }
  if (!wifiDowngrade) return;
  wifiDowngrade = false;
  wifiDowngrades++;
  WiFi.reconnect();
}

// Estação no ar (só para o waitWifi do boot): o estado do SDK diz "conectado" OU a estação já tem endereço IP (o DHCP terminou). O estado do SDK
// sozinho não basta: com dois WiFi.begin() seguidos (caminho 3 do connectStored) ele pode ficar fora de STATION_GOT_IP
// com a rede funcionando (issue #44: painel e NTP respondendo e diag.rssi = 0 o tempo todo).
// O guarda da rede fixada, o diag.rssi, o clima, o mDNS, o NTP e os avisos seguem no WiFi.status(): sem associação, um
// IP que ficou não deve segurar a rede fixada, e o rssi = 0 continua mostrando esse estado.
static bool wifiUp() { return WiFi.isConnected() || WiFi.localIP().isSet(); }

static bool bootWifiIpOnly = false;  // o waitWifi aceitou a estação pelo IP, com o SDK dizendo outra coisa

// Espera conectar animando a barra da tela de início (ver bootAnim). Vale também a estação com IP e o SDK dizendo outra
// coisa (ver wifiUp): antes, esse caso esperava os 20 s e abria o portal com a rede funcionando. Ele fica marcado no
// diagnóstico (boot.wf + 8) para o relato seguinte dizer se aconteceu.
static bool waitWifi(uint32_t ms) {
  uint32_t t0 = millis();
  while (!wifiUp() && millis() - t0 < ms) {
    bootAnim(0);
    delay(30);
  }
  if (WiFi.status() == WL_CONNECTED) return true;
  if (!WiFi.localIP().isSet()) return false;
  // o IP pode chegar um instante antes do estado GOT_IP: só marca depois de 1 s sem ele
  for (uint32_t t1 = millis(); WiFi.status() != WL_CONNECTED && millis() - t1 < 1000;) {
    bootAnim(0);
    delay(30);
  }
  if (WiFi.status() != WL_CONNECTED) bootWifiIpOnly = true;
  return true;
}

// 11n (o modo de fábrica do SDK) e 20,5 dBm, como o smalltv-mod antes de conectar. O SDK grava o modo do rádio na flash
// quando ele muda (wifi_set_phy_mode chama system_param_save_with_protect): de um boot para o outro nada é gravado, e o modo
// nunca alterna entre tentativas (o contorno em 11g da 1.26.6 a 1.26.9 gravava duas vezes a cada volta sem rede).
static void wifiRadioDefaults() {
  if (WiFi.getPhyMode() != WIFI_PHY_MODE_11N) WiFi.setPhyMode(WIFI_PHY_MODE_11N);
  WiFi.setOutputPower(20.5f);
}

// Limpa memória com senhas de forma que o compilador não possa eliminar antes de sair do escopo.
static void wipeMem(void *p, size_t n) {
  volatile uint8_t *b = (volatile uint8_t *)p;
  while (n--) *b++ = 0;
}

// Redes conhecidas (vagas PrevWifi na EEPROM, ver app.h). Uma vaga vale só com a marca e os dois textos terminados dentro do
// registro; vaga com lixo, ou com 0xFF, é vaga vazia.
static bool prevWifiLoad(int i, PrevWifi &p) {
  EEPROM.get(prevWifiOff(i), p);
  return p.magic == PREVW_MAGIC && p.ssid[0] && !p.ssid[sizeof p.ssid - 1] && !p.psk[sizeof p.psk - 1];
}

static uint8_t prevWifiCount() {
  PrevWifi p;
  uint8_t n = 0;
  for (int i = 0; i < PREVW_N; i++) n += prevWifiLoad(i, p);
  wipeMem(&p, sizeof p);
  return n;
}

static bool prevWifiKnows(const char *name) {
  PrevWifi p;
  bool sim = false;
  for (int i = 0; i < PREVW_N; i++)
    if (prevWifiLoad(i, p) && !strcmp(p.ssid, name)) sim = true;
  wipeMem(&p, sizeof p);
  return sim;
}

static bool prevWifiGet(const char *name, char *pskOut, size_t cap) {
  if (!name || !name[0] || !cap) return false;
  PrevWifi p;
  bool achou = false;
  for (int i = 0; i < PREVW_N; i++) {
    if (prevWifiLoad(i, p) && !strcmp(p.ssid, name)) {
      strlcpy(pskOut, p.psk, cap);
      achou = true;
      break;
    }
  }
  wipeMem(&p, sizeof p);
  return achou;
}

static void copySdkStr(char *dst, size_t cap, const uint8_t *src, size_t srcLen) {
  if (!cap) return;
  const void *z = memchr(src, 0, srcLen);
  size_t n = z ? (size_t)(static_cast<const uint8_t *>(z) - src) : srcLen;
  if (n >= cap) n = cap - 1;
  memcpy(dst, src, n);
  dst[n] = 0;
}

static void readDefaultWifi(char *ssidOut, size_t ssidCap, char *pskOut, size_t pskCap) {
  ssidOut[0] = 0;
  pskOut[0] = 0;
  struct station_config old;
  memset(&old, 0, sizeof old);
  if (wifi_station_get_config_default(&old)) {
    copySdkStr(ssidOut, ssidCap, old.ssid, sizeof old.ssid);
    copySdkStr(pskOut, pskCap, old.password, sizeof old.password);
  }
  wipeMem(&old, sizeof old);
}

// A rede que deixou de ser a atual entra na frente da lista; a que passou a ser a atual (nowCur) sai dela, nome repetido
// também, e a mais antiga cai se a lista estiver cheia. Uma gravação só, e nenhuma se a lista não mudou.
static void prevWifiRemember(const char *old, const char *oldPsk, const char *nowCur) {
  PrevWifi cur[PREVW_N], nova[PREVW_N];
  bool v[PREVW_N];
  memset(nova, 0, sizeof nova);
  int k = 0;
  if (old[0] && strcmp(old, nowCur)) {
    nova[k].magic = PREVW_MAGIC;
    strlcpy(nova[k].ssid, old, sizeof nova[k].ssid);
    strlcpy(nova[k].psk, oldPsk, sizeof nova[k].psk);
    k++;
  }
  for (int i = 0; i < PREVW_N; i++) {
    v[i] = prevWifiLoad(i, cur[i]);
    if (!v[i] || k >= PREVW_N || !strcmp(cur[i].ssid, nowCur)) continue;
    bool repetida = false;
    for (int j = 0; j < k; j++)
      if (!strcmp(nova[j].ssid, cur[i].ssid)) repetida = true;
    if (!repetida) nova[k++] = cur[i];
  }
  bool igual = true;
  for (int i = 0; i < PREVW_N; i++) {
    PrevWifi g;
    EEPROM.get(prevWifiOff(i), g);
    if (memcmp(&g, &nova[i], sizeof g)) igual = false;
    wipeMem(&g, sizeof g);
  }
  if (!igual) {
    for (int i = 0; i < PREVW_N; i++) EEPROM.put(prevWifiOff(i), nova[i]);
    EEPROM.commit();
  }
  wipeMem(cur, sizeof cur);
  wipeMem(nova, sizeof nova);
}

// "Esquecer a rede" esquece também as conhecidas: nenhuma senha fica na EEPROM. Sem vaga com a marca não grava a flash.
void prevWifiClear() {
  PrevWifi p;
  bool algum = false;
  for (int i = 0; i < PREVW_N; i++) {
    EEPROM.get(prevWifiOff(i), p);
    if (p.magic == PREVW_MAGIC) algum = true;
  }
  wipeMem(&p, sizeof p);
  if (!algum) return;
  for (int i = 0; i < PREVW_N; i++) EEPROM.put(prevWifiOff(i), p);
  EEPROM.commit();
}

// Boot, depois de a rede atual não conectar no prazo: uma varredura (repetida uma vez se vier sem rede nenhuma, o rádio pode
// estar instável) e, das redes conhecidas, só as que apareceram, da de sinal mais forte para a mais fraca, até PREVW_N (3), 20 s
// cada e só na RAM. Rede oculta nunca aparece na varredura e por isso não é tentada. Conectando, a que funcionou é gravada no
// SDK sem reassociar (como no wifiTryNew) e só então a atual entra na lista (faltando energia entre as duas gravações, a rede
// que funcionou fica no SDK). Sem rede conhecida, ou só com o nome da atual, não varre nem faz nada. Falhando, a atual volta
// para a RAM sem conectar (o portalRetryLoop tenta o WiFi.SSID(), que é a da RAM) e o motivo volta a ser o dela (a frase do
// portal e o wfr falam da rede salva).
static bool connectSaved(const String &cur, const String &curPsk) {
  PrevWifi s[PREVW_N];
  char nomes[PREVW_N][33];
  int tem = 0;
  for (int i = 0; i < PREVW_N; i++) {
    nomes[i][0] = 0;
    if (prevWifiLoad(i, s[i]) && cur != s[i].ssid) {
      strlcpy(nomes[i], s[i].ssid, sizeof nomes[i]);
      tem++;
    }
  }
  bool ok = false;
  if (tem) {
    WiFi.disconnect(false, false);
    int n = WiFi.scanNetworks();
    if (n <= 0) n = WiFi.scanNetworks();
    uint8_t pick[PREVW_N];
    int k = salvasPick(nomes, PREVW_N, n > 0 ? n : 0, [](int i, char *d) { strlcpy(d, WiFi.SSID(i).c_str(), 33); },
                       [](int i) { return (int)WiFi.RSSI(i); }, pick, PREVW_N);
    WiFi.scanDelete();
    for (int t = 0; t < k && !ok; t++) {
      const PrevWifi &c = s[pick[t]];
      WiFi.disconnect(false, false);
      WiFi.begin(c.ssid, c.psk);
      if (!waitWifi(20000)) continue;
      WiFi.persistent(true);
      WiFi.begin(c.ssid, c.psk, 0, nullptr, false);  // grava sem reassociar
      WiFi.persistent(false);
      prevWifiRemember(cur.c_str(), curPsk.c_str(), c.ssid);
      ok = true;
    }
    if (!ok) {
      if (cur.length()) WiFi.begin(cur.c_str(), curPsk.c_str(), 0, nullptr, false);  // só a RAM: o persistent está desligado
      wifiLastReason = wifiNormalReason;
    }
  }
  wipeMem(s, sizeof s);
  return ok;
}

// Rede salva no SDK, do jeito do smalltv-mod (giovi321/smalltv-mod, src/Net.cpp), que conecta no UniFi U7 da issue #250
// em que o caminho antigo (canal e BSSID guardados na EEPROM, depois o contorno em 11g) não conectava:
//  1. rádio em estado conhecido (wifiRadioDefaults) antes de qualquer begin(), para uma gravação do modo na flash nunca
//     levar junto a configuração de uma tentativa que era só da RAM;
//  2. varredura com o resultado descartado (~2 s), que no smalltv-mod fez parte do conserto de uma recusa 203;
//  3. begin(ssid, senha) do zero, só na RAM, sem os outros campos que o firmware anterior gravou na flash do SDK;
//  4. um prazo só (main: 30 s), com ou sem a rede na varredura: rede oculta nunca aparece nela;
//  5. sem conectar, as redes conhecidas (connectSaved) que a varredura achar, da de sinal mais forte, 20 s cada, no máximo
//     duas; só depois o portal.
// A exigência de WPA (wifiHarden) continua valendo antes de tudo.
// O persistent fica desligado (padrão do núcleo 3.1.2) desde o boot e só é ligado logo antes de uma gravação de
// propósito (/save, a troca pelo painel, a volta para a rede anterior, /api/wifireset, /rec/wifi, /rec/wipe). Ligado,
// WiFi.mode() e softAP() gravam o modo e o AP na flash do SDK.
bool connectStored(uint32_t timeoutMs) {
  WiFi.mode(WIFI_STA);
  WiFi.hostname(netName);
  wifiRadioDefaults();
  bool hardened = wifiHarden();
  if (!hardened && WiFi.status() == WL_CONNECTED) {  // o SDK conectou sozinho enquanto a tela iniciava
    bootWifiPath = 2;
    return true;
  }
  String ssid = WiFi.SSID(), psk = WiFi.psk();
  if (ssid.length()) {
    WiFi.scanNetworks();
    WiFi.scanDelete();
    WiFi.persistent(false);
    WiFi.begin(ssid.c_str(), psk.c_str());
    bootWifiPath = 1;
  } else {
    WiFi.begin();
  }
  bool ok = waitWifi(timeoutMs);
  if (!ok) {
    wifiNormalReason = wifiLastReason;  // o motivo é o da rede atual, mesmo que a anterior conecte
    if (connectSaved(ssid, psk)) {
      ok = true;
      bootWifiPath |= 32;  // conectou por uma rede conhecida (e ela virou a atual)
    }
  }
  if (bootWifiIpOnly) bootWifiPath |= 8;  // conectou pelo IP, com o SDK dizendo que não (ver waitWifi)
  return ok;
}

// Troca de rede pedida pelo painel. A rede nova é testada só na RAM (persistent desligado): a flash continua com a atual.
// Só depois de conectar é que ela é gravada; falhando, o reinício volta à rede antiga. Nunca usar disconnect(true) aqui.
// A rede que estava gravada entra na lista de conhecidas (PrevWifi) quando a nova conecta e tem outro nome: é lida da configuração
// gravada do SDK (a da flash, que o boot usa), com recuo para a RAM se estiver vazia.
void wifiTryNew(const String &ssid, const String &psk) {
  message("Wi-Fi", tr("Testando rede", "Testing network", "Probando red"), ssid.c_str());
  char oldSsid[33] = "", oldPsk[65] = "";
  readDefaultWifi(oldSsid, sizeof oldSsid, oldPsk, sizeof oldPsk);
  if (!oldSsid[0]) {
    strlcpy(oldSsid, WiFi.SSID().c_str(), sizeof oldSsid);
    strlcpy(oldPsk, WiFi.psk().c_str(), sizeof oldPsk);
  }
  WiFi.persistent(false);
  WiFi.disconnect(false, false);
  for (uint32_t td = millis(); wifiUp() && millis() - td < 1000; delay(20));
  WiFi.begin(ssid.c_str(), psk.c_str());
  bool ok = false;
  for (uint32_t t0 = millis(); !ok && millis() - t0 < 30000; delay(30)) ok = wifiUp() && WiFi.SSID() == ssid;
  if (ok) {
    WiFi.persistent(true);
    WiFi.begin(ssid.c_str(), psk.c_str(), 0, nullptr, false);  // grava sem reassociar
    WiFi.persistent(false);
    prevWifiRemember(oldSsid, oldPsk, ssid.c_str());  // a antiga entra na lista, a nova sai dela se estava lá
    delay(500);
  }
  wipeMem(oldPsk, sizeof oldPsk);
  safeRestart();
}

static void htmlEscapeAppend(String &o, const String &s) {
  for (char c : s) {
    if (c == '<') o += "&lt;";
    else if (c == '>') o += "&gt;";
    else if (c == '&') o += "&amp;";
    else if (c == '"') o += "&quot;";
    else o += c;
  }
}

// Idioma das páginas do portal e da recuperação: com o idioma dos ajustes em inglês (o padrão de fábrica) vale o do
// navegador (Accept-Language), que serve a quem acabou de instalar e nunca escolheu; português e espanhol nos ajustes são
// respeitados, e alemão/russo usam inglês enquanto o portal não tem esses textos. Não há como saber se o inglês foi escolhido
// ou é o padrão (um campo novo na EEPROM não vale para duas
// páginas): quem escolheu inglês com o navegador em outra língua vê a página na língua do navegador. A tela do relógio
// não muda.
uint8_t pageLang() {
  if (cfg.lang >= 3) return 1;
  if (cfg.lang != 1) return cfg.lang;
  const String &al = server.header("Accept-Language");  // tamanho zero = sem o cabeçalho (os bytes podem ser do pedido anterior)
  uint8_t l = langFromAccept(al.length() ? al.c_str() : "");
  return l == 255 ? cfg.lang : l;
}

// Texto longo no idioma da página (o tr() corta em 47 bytes)
static void addTr(String &o, PGM_P pt, PGM_P en, PGM_P es) { o += FPSTR(uiLang == 1 || uiLang >= 3 ? en : uiLang == 2 ? es : pt); }

#define ADD_TR(o, pt, en, es) addTr(o, PSTR(pt), PSTR(en), PSTR(es))

static uint8_t portalSigLevel(int rssi) { return rssi >= -60 ? 4 : rssi >= -70 ? 3 : rssi >= -80 ? 2 : 1; }

static const char PORTAL_CSS1[] PROGMEM =
    "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
    "<meta name=theme-color content=#0e0e10><title>SmallTV</title><style>"
    "@font-face{font-family:Silk;font-weight:400;font-display:swap;src:url(/f.woff2)format('woff2')}"
    "*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}:root{color-scheme:dark}"
    "body{margin:0;font:15px/1.45 system-ui,-apple-system,'Segoe UI',Roboto,sans-serif;background:#0e0e10;color:#f4f4f5}"
    "header{display:flex;justify-content:space-between;align-items:center;max-width:480px;margin:auto;padding:14px 16px}"
    "header b,h2{font-family:Silk,system-ui,sans-serif;font-weight:400;font-size:16px}"
    "header b{display:inline-flex;align-items:center;gap:9px;letter-spacing:1px}header span{color:#8b8b93;font-variant-numeric:tabular-nums}"
    ".net{display:inline-block;width:8px;height:8px;border-radius:50%;background:#ff5a47;margin-right:8px;vertical-align:middle}.net.on{background:#3ecf7a}";

static const char PORTAL_CSS2[] PROGMEM =
    "main{max-width:480px;margin:auto;padding:4px 16px 32px}"
    "h2{color:#8b8b93;text-transform:uppercase;margin:22px 4px 10px}main>h2:first-child{margin-top:8px}"
    ".card{background:#18181b;border:1px solid #2a2a2f;border-radius:20px;padding:18px;margin-bottom:12px}"
    "label small{color:#8b8b93}.alx,.err{padding:11px 12px;border-radius:10px;background:#0e0e10;font-size:14px;margin-bottom:10px}"
    ".alx{display:flex;align-items:center;gap:8px}.alx i{width:8px;height:8px;border-radius:50%;background:#e0a030;flex:none;animation:p 1.2s infinite}"
    "@keyframes p{50%{opacity:.3}}.err{background:#261414;border:1px solid #5a2824;color:#ff8b82}.err small{display:block;margin-top:4px;color:#d69e7a}";

static const char PORTAL_CSS3[] PROGMEM =
    ".nets{display:flex;flex-direction:column;gap:8px}.n{display:flex;align-items:center;gap:10px;padding:12px 13px;border:1px solid #2a2a2f;border-radius:12px;background:#0e0e10;cursor:pointer}"
    ".n:has(:checked){border-color:#ff5a47;background:#202024}.n input{width:18px;height:18px;margin:0;accent-color:#ff5a47;flex:none}.nm{flex:1;min-width:0;overflow-wrap:anywhere;font-weight:500}"
    ".sig{display:inline-flex;align-items:flex-end;gap:2px;height:12px;flex:none}.sig i{width:3px;border-radius:1px;background:rgba(244,244,245,.22)}"
    ".sig i:nth-child(1){height:3px}.sig i:nth-child(2){height:6px}.sig i:nth-child(3){height:9px}.sig i:nth-child(4){height:12px}"
    ".s1 i:nth-child(1),.s2 i:nth-child(-n+2),.s3 i:nth-child(-n+3),.s4 i{background:#f4f4f5}";

static const char PORTAL_CSS4[] PROGMEM =
    ".fld{display:flex;flex-direction:column;gap:6px;padding:11px 0}.nets+.fld{margin-top:12px;padding-top:14px;border-top:1px solid #2a2a2f}"
    "input.in{width:100%;background:#0e0e10;color:#f4f4f5;border:1px solid #2a2a2f;border-radius:10px;padding:10px 12px;font:inherit;font-size:16px;outline:none}input.in:focus{border-color:#ff5a47}"
    ".pwf{position:relative;display:flex}.pwf input{padding-right:40px}"
    ".olho{position:absolute;right:2px;top:0;bottom:0;width:36px;padding:0;background:none;border:0;color:#8b8b93;cursor:pointer;display:flex;align-items:center;justify-content:center}";

static const char PORTAL_CSS5[] PROGMEM =
    ".olho.on{color:#f4f4f5}.olho .risco{display:none}.olho.on .risco{display:inline}"
    ".pwbox{background:#121215;border:1px solid #2a2a2f;border-radius:12px;padding:12px;margin:2px 0 4px}.nets .pwbox{margin:-2px 0 4px;border-color:#ff5a4766}"
    ".btn{width:100%;padding:13px;border-radius:12px;background:#202024;border:1px solid #2a2a2f;color:#f4f4f5;font:inherit;cursor:pointer;text-align:center;text-decoration:none;display:block;margin-top:12px}"
    ".btn.p{background:#ff5a47;border-color:transparent;color:#fff;font-weight:600}.sub{margin:0;color:#8b8b93;font-size:14px}";

static const char PORTAL_JS[] PROGMEM =
    "<script>(function(){var f=document.forms[0],w=document.getElementById('wfpw'),h=f.h,p=f.p,r=f.querySelectorAll('input[name=s]');"
    "function sh(a,c){a.after(w);w.hidden=0;if(c)p.focus()}"
    "r.forEach(function(x){x.onchange=function(){h.value='';sh(x.parentNode,1)}});"
    "h.oninput=function(){if(!h.value)return;r.forEach(function(x){x.checked=0});sh(h.parentNode,0)};"
    "var c=f.querySelector('input[name=s]:checked');if(r.length&&!h.value){if(c)sh(c.parentNode,0);else w.hidden=1}})();</script>";

static const char PORTAL_HDR[] PROGMEM =
    "</style></head><body><header><b>"
    "<svg viewBox='0 0 16 16' width=24 height=24 shape-rendering=crispEdges>"
    "<path fill=#a8261e d='M3 2h10v1H3zM2 3h12v1H2zM1 4h14v2H1zM0 6h16v5H0zM1 11h14v2H1zM2 13h12v1H2zM4 14h8v1H4z'/>"
    "<path fill=#e8402f d='M4 2h8v1H4zM3 3h10v1H3zM2 4h12v2H2zM1 6h14v5H1zM2 11h12v2H2zM4 13h8v1H4z'/>"
    "<path fill=#ff9178 d='M3 4h2v1H3zM3 5h1v1H3z'/><path fill=#ffa0a0 d='M3 10h1v1H3zM12 10h1v1H12z'/>"
    "<path fill=#280e0c d='M5 8h1v2H5zM10 8h1v2H10zM6 11h1v1H6zM9 11h1v1H9zM7 12h2v1H7z'/>"
    "<path fill=#2e8034 d='M6 0h4v1H6zM4 1h8v1H4zM6 2h4v1H6zM7 3h2v1H7z'/>"
    "<path fill=#60c454 d='M7 0h2v1H7zM5 1h6v1H5zM7 2h2v1H7z'/></svg>"
    "SMALLTV</b><span><i class=\"net ";

static const char PORTAL_HDR2[] PROGMEM = "\"></i>192.168.4.1</span></header><main>";

static const char PORTAL_EYE[] PROGMEM =
    "<button type=button class=olho aria-label=Pass onclick=\"var i=this.previousSibling,v=i.type=='password';i.type=v?'text':'password';this.classList.toggle('on',v)\">"
    "<svg viewBox='0 0 24 24' width=18 height=18 fill=none stroke=currentColor stroke-width=2 stroke-linecap=round>"
    "<path d='M2 12s3.6-7 10-7 10 7 10 7-3.6 7-10 7S2 12 2 12z'/><circle cx=12 cy=12 r=3/><path class=risco d='M4 4l16 16'/></svg></button>";

// Modo configuração como no smalltv-mod (issue #250). Antes o portal reiniciava aos 5 min de ligado, mesmo com o celular
// conectado e a pessoa digitando, e o boot seguinte deixava o AP fora do ar enquanto tentava a rede salva. Agora o AP fica
// no ar e, a cada 90 s, só com o AP vazio, a rede salva é tentada em segundo plano: o begin() não espera, e o laço segue
// atendendo DNS e páginas. Um celular que entra cancela a tentativa (conectar leva o rádio para o canal do roteador e
// derrubaria quem está no AP). Conectou: reinicia, e o boot normal sobe tudo em modo estação. O prazo é o mesmo do boot
// (30 s): mais longo, conectaria aqui, reiniciaria e falharia de novo no boot, para sempre. Não mexe no modo nem na
// potência do rádio (o connectStored já os pôs no lugar; trocar o modo grava a flash do SDK) e não liga o persistent.
static uint32_t portalRetryAt = 0, portalTryAt = 0;  // fim da última tentativa / começo da atual (0 = nenhuma)
static uint32_t portalIdleAt = 0;  // desde quando o AP está vazio (começo do portal ou saída do último celular)
static int8_t portalTrySlot = -1, portalNextSlot = -1;  // -1 = rede do SDK, 0..PREVW_N-1 = vaga PrevWifi em teste / próxima
// Saída de emergência: 60 min seguidos com o AP vazio e sem tentativa em andamento reiniciam o relógio, e o boot tenta a
// rede salva pelo caminho completo (com varredura, em modo estação), caso o begin() dentro do portal (AP_STA) não sirva para
// algum roteador. Não menos que 60 min: cada boot grava o contador de inícios na EEPROM duas vezes (48 por dia assim).
static const uint32_t PORTAL_RETRY_MS = 90000, PORTAL_TRY_MS = 30000, PORTAL_RESTART_MS = 3600000;  // portalRetryLoop, logo depois do startPortal


// Redes da lista: sem repetidas, as mais fortes primeiro
static const int PORTAL_LIST_MAX = 12;

void startPortal() {
  newFormToken();
  portalMode = true;
  updateBrightness(true);  // o portal precisa aparecer mesmo com o brilho noturno em 0
  // A estação para de procurar a rede salva (pode ser a do firmware original, ou lixo): enquanto procura em outros
  // canais, o ponto de acesso muda de canal junto (o celular cai) e a varredura falha. A rede continua gravada
  // (disconnect com eraseCredentials = false; o disconnect(false) do núcleo apagaria). Os dois ajustes ficam só na
  // RAM do SDK: o /save os refaz antes de gravar a rede nova.
  WiFi.setAutoReconnect(false);
  WiFi.mode(WIFI_AP_STA);
  WiFi.disconnect(false, false);
  WiFi.softAP(AP_NAME, cfg.apPass);
  portalTrySlot = portalNextSlot = -1;
  portalRetryAt = portalIdleAt = millis() | 1;  // primeira nova tentativa da rede salva daqui a 90 s (portalRetryLoop)
  WiFi.scanNetworks(true);  // assíncrona: o servidor não espera os ~3 s da varredura; o GET / lê o resultado
  if (!dns) dns = new (std::nothrow) DNSServer();
  if (dns) dns->start(53, "*", WiFi.softAPIP());
  setupQrShown = -1;
  setupQrScreen(false);
  server.collectHeaders("Accept-Language");
  server.on("/", HTTP_GET, [] {
    PageLang lang;
    int n = WiFi.scanComplete();  // WIFI_SCAN_RUNNING (-1), WIFI_SCAN_FAILED (-2) ou o número de redes
    uint8_t pick[PORTAL_LIST_MAX];
    int k = n > 0 ? scanPick(n, [](int i, char *d) { strlcpy(d, WiFi.SSID(i).c_str(), 33); },
                             [](int i) { return (int)WiFi.RSSI(i); }, pick, PORTAL_LIST_MAX)
                  : 0;
    server.sendHeader(F("Cache-Control"), F("no-store"));
    secHeaders();
    server.setContentLength(CONTENT_LENGTH_UNKNOWN);  // HTTP em partes: a página não é montada inteira no heap
    server.send(200, "text/html", "");
    String c;
    c.reserve(1050);
    c = FPSTR(PORTAL_CSS1);
    server.sendContent(c);
    c = FPSTR(PORTAL_CSS2);
    server.sendContent(c);
    c = FPSTR(PORTAL_CSS3);
    server.sendContent(c);
    c = FPSTR(PORTAL_CSS4);
    server.sendContent(c);
    c = FPSTR(PORTAL_CSS5);
    server.sendContent(c);
    c = FPSTR(PORTAL_HDR);
    c += F("off");
    c += FPSTR(PORTAL_HDR2);
    server.sendContent(c);
    c = F("<h2>");
    if (k) ADD_TR(c, "Escolha a sua rede", "Choose your network", "Elige tu red");
    else ADD_TR(c, "Redes Wi-Fi", "Wi-Fi networks", "Redes Wi-Fi");
    c += F("</h2><div class=card>");
    if (n == WIFI_SCAN_RUNNING) {
      c += F("<div class=alx><i></i><span>");
      ADD_TR(c, "Procurando redes&hellip;", "Looking for networks&hellip;", "Buscando redes&hellip;");
      c += F("</span></div>");
    } else if (!k) {
      c += F("<div class=alx><span>");
      ADD_TR(c, "Nenhuma rede encontrada. O rel&oacute;gio s&oacute; enxerga redes de 2,4 GHz: aproxime-o do roteador e toque em Atualizar lista.",
             "No networks found. The clock only sees 2.4 GHz networks: move it closer to the router and tap Refresh list.",
             "No se encontr&oacute; ninguna red. El reloj solo ve redes de 2,4 GHz: ac&eacute;rcalo al router y toca Actualizar lista.");
      c += F("</span></div>");
    }
    if (c.length() > 480) {
      server.sendContent(c);
      c = "";
    }
    portalWhyNote(c);
    c += F("<form method=post action=/save>");
    if (k) {
      c += F("<div class=nets>");
      for (int j = 0; j < k; j++) {
        String ssid = WiFi.SSID(pick[j]);
        c += F("<label class=n><input type=radio name=s value=\"");
        htmlEscapeAppend(c, ssid);
        c += F("\"><span class=nm>");
        htmlEscapeAppend(c, ssid);
        c += F("</span><span class=\"sig s");
        c += (int)portalSigLevel(WiFi.RSSI(pick[j]));
        c += F("\" aria-hidden=true><i></i><i></i><i></i><i></i></span></label>");
        if (c.length() > 480) {
          server.sendContent(c);
          c = "";
        }
      }
      c += F("</div>");
    }
    c += F("<label class=fld for=h><span>");
    ADD_TR(c, "Nome da rede (se n&atilde;o estiver na lista)", "Network name (if not listed)", "Nombre de la red (si no aparece)");
    c += F("</span><input class=in id=h name=h autocapitalize=none autocorrect=off spellcheck=false></label>");
    c += formTokenField();
    if (c.length() > 480) {
      server.sendContent(c);
      c = "";
    }
    c += F("<div id=wfpw class=pwbox><label class=fld for=p style=padding-top:0><span>");
    ADD_TR(c, "Senha", "Password", "Contrase&ntilde;a");
    c += F("</span><div class=pwf><input class=in id=p name=p type=password autocomplete=current-password>");
    if (c.length() > 480) {
      server.sendContent(c);
      c = "";
    }
    c += FPSTR(PORTAL_EYE);
    c += F("</div></label><button class=\"btn p\" style=margin-top:6px>");
    ADD_TR(c, "Conectar", "Connect", "Conectar");
    c += F("</button></div><a class=btn href=/scan>");
    ADD_TR(c, "Atualizar lista", "Refresh list", "Actualizar lista");
    c += F("</a></form></div></main>");
    if (c.length() > 480) {
      server.sendContent(c);
      c = "";
    }
    c += FPSTR(PORTAL_JS);
    // varredura em andamento: tenta de novo em 3 s, sem apagar o que a pessoa já digitou
    if (n == WIFI_SCAN_RUNNING) {
      if (c.length() > 480) {
        server.sendContent(c);
        c = "";
      }
      c += F("<script>setTimeout(function(){var f=document.forms[0];if(!f.h.value&&!f.p.value)location.reload()},3000)</script>");
    }
    if (c.length()) server.sendContent(c);
    server.sendContent("");
  });
  server.on("/scan", HTTP_GET, [] {  // "Atualizar lista": recomeça a varredura (já em andamento: nada muda)
    WiFi.scanNetworks(true);
    server.sendHeader("Location", "/");
    sendCode(302);
  });
  server.on("/f.woff2", HTTP_GET, [] {
    server.sendHeader(F("Cache-Control"), F("public, max-age=86400"));
    secHeaders();
    server.send_P(200, PSTR("font/woff2"), (PGM_P)PORTAL_SILK, sizeof(PORTAL_SILK));
  });
  server.on("/save", HTTP_POST, [] {
    if (!formOk()) { deny(); return; }
    PageLang lang;
    String ssid = server.arg("h");  // nome digitado (rede oculta ou fora da lista) vale mais que a rede marcada
    if (!ssid.length()) ssid = server.arg("s");
    String p;
    p.reserve(4600);
    p = FPSTR(PORTAL_CSS1);
    p += FPSTR(PORTAL_CSS2);
    p += FPSTR(PORTAL_CSS3);
    p += FPSTR(PORTAL_CSS4);
    p += FPSTR(PORTAL_CSS5);
    p += FPSTR(PORTAL_HDR);
    bool bad = !ssid.length() || ssid.length() > 32;
    p += bad ? F("off") : F("on");
    p += FPSTR(PORTAL_HDR2);
    p += F("<h2>Wi-Fi</h2><div class=card>");
    if (bad) {
      p += F("<div class=err>");
      ADD_TR(p, "Escolha uma rede da lista ou digite o nome dela.", "Pick a network from the list or type its name.",
             "Elige una red de la lista o escribe su nombre.");
      p += F("</div><a class=btn href=/>");
      ADD_TR(p, "Voltar", "Back", "Volver");
      p += F("</a></div></main>");
      server.send(400, "text/html", p);
      return;
    }
    String psk = server.arg("p");
    if (!psk.length()) {
      char savedPsk[65] = "";
      if (prevWifiGet(ssid.c_str(), savedPsk, sizeof savedPsk)) {
        psk = savedPsk;
        wipeMem(savedPsk, sizeof savedPsk);
      }
    }
    char oldSsid[33] = "", oldPsk[65] = "";
    readDefaultWifi(oldSsid, sizeof oldSsid, oldPsk, sizeof oldPsk);
    p += F("<p style=\"margin:0 0 8px;font-weight:600\">");
    htmlEscapeAppend(p, ssid);
    p += F("</p><p class=sub>");
    ADD_TR(p, "Conectando... O rel&oacute;gio vai reiniciar e mostrar o endere&ccedil;o do painel na tela.",
           "Connecting... The clock will restart and show the panel address on screen.",
           "Conectando... El reloj se reiniciar&aacute; y mostrar&aacute; la direcci&oacute;n del panel en la pantalla.");
    p += F("</p></div></main>");
    server.send(200, "text/html", p);
    delay(500);
    WiFi.setAutoReconnect(true);  // desfaz a parada do startPortal antes de gravar a rede (se o SDK guardar a política junto, guarda a ligada)
    WiFi.persistent(true);
    WiFi.begin(ssid.c_str(), psk.c_str());
    WiFi.persistent(false);
    prevWifiRemember(oldSsid, oldPsk, ssid.c_str());
    wipeMem(oldPsk, sizeof oldPsk);
    delay(1000);
    safeRestart();
  });
  // qualquer outro endereço cai no formulário (portal cativo do celular)
  server.onNotFound([] {
    server.sendHeader("Location", F("http://192.168.4.1/"));
    sendCode(302);
  });
  server.begin();
}

// Ver o comentário do portalRetryAt (antes do startPortal)
void portalRetryLoop() {
  bool busy = WiFi.softAPgetStationNum() > 0;
  if (busy) portalIdleAt = millis() | 1;
  if (portalTryAt) {
    if (wifiUp()) {
      if (portalTrySlot >= 0) {
        PrevWifi c;
        if (prevWifiLoad(portalTrySlot, c)) {
          char oldSsid[33] = "", oldPsk[65] = "";
          readDefaultWifi(oldSsid, sizeof oldSsid, oldPsk, sizeof oldPsk);
          WiFi.persistent(true);
          WiFi.begin(c.ssid, c.psk, 0, nullptr, false);
          WiFi.persistent(false);
          prevWifiRemember(oldSsid, oldPsk, c.ssid);
          wipeMem(oldPsk, sizeof oldPsk);
        }
        wipeMem(&c, sizeof c);
      }
      safeRestart();
    }
    if (busy || millis() - portalTryAt > PORTAL_TRY_MS) {
      WiFi.disconnect(false, false);  // false, false: a rede continua gravada
      if (portalTrySlot >= 0) {
        char oldSsid[33] = "", oldPsk[65] = "";
        readDefaultWifi(oldSsid, sizeof oldSsid, oldPsk, sizeof oldPsk);
        if (oldSsid[0]) {
          WiFi.persistent(false);
          WiFi.begin(oldSsid, oldPsk, 0, nullptr, false);
        }
        wipeMem(oldPsk, sizeof oldPsk);
      }
      portalTryAt = 0;
      portalTrySlot = -1;
      portalRetryAt = millis() | 1;
    }
    return;
  }
  if (busy) return;
  if (millis() - portalIdleAt > PORTAL_RESTART_MS) {
    if (WiFi.SSID().length() || prevWifiCount()) safeRestart();  // sem nenhuma rede salva, reiniciar não adianta
    portalIdleAt = millis() | 1;
  }
  if (millis() - portalRetryAt < PORTAL_RETRY_MS || WiFi.scanComplete() == WIFI_SCAN_RUNNING) return;
  portalRetryAt = millis() | 1;
  char flashSsid[33] = "", flashPsk[65] = "";
  readDefaultWifi(flashSsid, sizeof flashSsid, flashPsk, sizeof flashPsk);
  char candSsid[33] = "", candPsk[65] = "";
  int8_t chosen = -1;
  bool found = false;
  int8_t slot = portalNextSlot;
  for (int step = 0; step <= PREVW_N; step++) {
    if (slot < 0) {
      if (flashSsid[0]) {
        strlcpy(candSsid, flashSsid, sizeof candSsid);
        strlcpy(candPsk, flashPsk, sizeof candPsk);
        chosen = -1;
        found = true;
      }
    } else {
      PrevWifi p;
      if (prevWifiLoad(slot, p) && (!flashSsid[0] || strcmp(p.ssid, flashSsid))) {
        strlcpy(candSsid, p.ssid, sizeof candSsid);
        strlcpy(candPsk, p.psk, sizeof candPsk);
        chosen = slot;
        found = true;
      }
      wipeMem(&p, sizeof p);
    }
    slot = (slot >= PREVW_N - 1) ? -1 : (int8_t)(slot + 1);
    if (found) break;
  }
  portalNextSlot = slot;
  wipeMem(flashPsk, sizeof flashPsk);
  if (!found) {
    wipeMem(candPsk, sizeof candPsk);
    return;
  }
  portalTrySlot = chosen;
  WiFi.persistent(false);
  WiFi.begin(candSsid, candPsk);
  wipeMem(candPsk, sizeof candPsk);
  portalTryAt = millis() | 1;
}

// Frase do portal sobre por que a última tentativa falhou (só com motivo guardado), nos três idiomas
void portalWhyNote(String &c) {
  uint8_t k = wifiReasonClass(wifiLastReason);
  if (!k) return;
  c += F("<div class=err>");
  if (k == 1) ADD_TR(c, "O rel&oacute;gio n&atilde;o encontrou a rede salva (s&oacute; 2,4 GHz; aproxime-o do roteador).",
                     "The clock could not find the saved network (2.4 GHz only; move it closer to the router).",
                     "El reloj no encontr&oacute; la red guardada (solo 2,4 GHz; ac&eacute;rcalo al router).");
  else if (k == 2) ADD_TR(c, "A rede salva recusou a conex&atilde;o: senha errada ou seguran&ccedil;a que o rel&oacute;gio n&atilde;o aceita (WPA3 ou PMF obrigat&oacute;rio).",
                          "The saved network refused the connection: wrong password, or security the clock does not support (WPA3 or required PMF).",
                          "La red guardada rechaz&oacute; la conexi&oacute;n: contrase&ntilde;a incorrecta o seguridad que el reloj no admite (WPA3 o PMF obligatorio).");
  else if (k == 3) ADD_TR(c, "O roteador recusou o rel&oacute;gio ao se associar (limite de aparelhos, filtro de MAC ou modo do Wi-Fi).",
                          "The router refused the clock when it tried to join (device limit, MAC filter or Wi-Fi mode).",
                          "El router rechaz&oacute; al reloj al asociarse (l&iacute;mite de dispositivos, filtro MAC o modo del Wi-Fi).");
  else ADD_TR(c, "A conex&atilde;o com a rede salva caiu ou n&atilde;o completou.", "The connection to the saved network dropped or did not complete.",
              "La conexi&oacute;n con la red guardada se cay&oacute; o no se complet&oacute;.");
  c += F(" <small>(Wi-Fi ");
  c += wifiLastReason;
  c += F(")</small></div>");
}
