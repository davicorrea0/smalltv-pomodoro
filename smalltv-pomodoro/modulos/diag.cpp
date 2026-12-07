// Estado do painel (/api/state), diagnósticos do sistema, sessões e contorno TIME_WAIT do lwIP.
#include "../app.h"
#include <lwip/tcp.h>  // tcp_abort (tcpTwPurge)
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
  if (sec) crashUpTick((uint32_t)((((uint64_t)diagWraps << 32) | now) / 1000));  // depois da volta do millis(): mesmo relógio do diag.up
  diagWhere = 0;
  diagLastMs = now;
  if (h < diagMinHeap) diagMinHeap = h;
}

// Menor "maior bloco livre" visto desde que ligou. ESP.getHeapStats()/getMaxFreeBlockSize() percorrem o heap com as
// interrupções desligadas (atrapalham o Wi-Fi), então só rodam no /api/state (uma passada por pedido) e em amostras
// pontuais antes de gastar blocos grandes (foto, GIF, pacote, OTA). NUNCA no diagLoop nem a cada volta do laço.
static uint32_t diagMinBlk = 0xFFFFFFFF;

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

// "crash" só existe depois de uma queda: n = quantas, r = motivo (como diag.rst), x/epc/va = causa e endereços
static void crashJson(String &j) {
  if (!crashRec.magic) return;
  char b[112];
  snprintf_P(b, sizeof b, PSTR(",\"crash\":{\"n\":%u,\"r\":%u,\"x\":%u,\"epc\":\"%08x\",\"va\":\"%08x\",\"up\":%u,\"ver\":\"%.7s\"}"),
           crashRec.n, crashRec.reason, crashRec.exc, (unsigned)crashRec.epc, (unsigned)crashRec.vaddr, (unsigned)crashRec.up, crashRec.ver);
  j += b;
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

static void sendState() {
  if (!readOk()) return;
  const bool withCfg = server.method() != HTTP_GET || server.arg("cfg") != "0";
  struct tm t;
  String clock = localNow(t) ? hhmm(t) : "--:--";
  char color[8];
  snprintf_P(color, sizeof(color), PSTR("#%02x%02x%02x"), cfg.colR, cfg.colG, cfg.colB);
  // LittleFS.info() percorre o sistema de arquivos inteiro (~100 ms com 1,5 MB de fotos) e o painel
  // pede o estado a cada segundo: isso travava os GIFs. Guarda o resultado; recalcula quando os
  // arquivos mudam (fsInfoAt = 0) ou depois de 1 minuto.
  static FSInfo fi = {};
  if (fsOk && (!fsInfoAt || millis() - fsInfoAt > 60000)) {
    LittleFS.info(fi);
    fsInfoAt = millis() | 1;
  }
  String j;
  j.reserve(736);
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
    j += F(",\"nsun\":");
    j += cfg.nightSun;
    j += F(",\"warm\":");
    j += cfg.warm;
    j += F(",\"lcdg\":");
    j += cfg.lcdGreen;
    j += F(",\"alexa\":");
    j += cfg.alexa;
    j += F(",\"rotmin\":");
    j += cfg.rotMin;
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
