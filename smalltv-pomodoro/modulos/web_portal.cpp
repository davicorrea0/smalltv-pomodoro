// Servidor web: diagnóstico, /api/state, painel e rotas /api (auth em web_auth.cpp, envios em web_uploads.cpp, Wi-Fi em wifi_manager.cpp).
#include "../app.h"
#include "../web.h"
#include "../appdata.h"
#include "../sessoes.h"

ESP8266WebServer server(80);

#ifdef ESP8266
// TCP_NODELAY + prazo curto de envio: roda dentro do handler, após o core ajustar HTTP_MAX_SEND_WAIT (5 s). O prazo é de
// cada objeto WiFiClient, não da conexão: tem que ser no do servidor (referência), que é quem escreve; numa cópia não vale.
// 2 s: cobre a maioria das retransmissões do TCP numa rede fraca.
#define WEB_SEND_MS 2000
#define WEB_PART 1000  // pedaço que cabe inteiro no buffer de envio do TCP
static_assert(TCP_SND_BUF >= WEB_PART + 12, "o pedaço não cabe no buffer do TCP: webSendPart cortaria tudo");
static void webFastClient() {
  WiFiClient &cli = server.client();
  cli.setNoDelay(true);
  cli.setTimeout(WEB_SEND_MS);
}

// Envia arquivo do LittleFS aos poucos: o handler manda só o cabeçalho e o laço principal empurra o corpo (webLoop), sem
// parar a tela. Antes uma foto de 185 KB prendia o relógio por ~2 s, e por mais de 8 s com o Wi-Fi perdendo pacotes.
// Um envio por vez: enquanto ele dura, nenhum outro pedido é atendido, então nada apaga nem troca o arquivo aberto.
// Quem chama NÃO fecha o File: as cópias dividem o mesmo arquivo, e quem fecha é o fim do envio.
static File sendFile;
static WiFiClient sendCli;
static size_t sendRem = 0;
static uint32_t sendAt = 0;  // último avanço

static void webSendEnd(bool cut) {
  if (cut) sendCli.abort();  // a resposta ficou menor que o Content-Length: o navegador precisa ver a falha
  sendCli = WiFiClient();
  sendFile.close();
  sendRem = 0;
}

static void webStreamFile(File &f, PGM_P ct, bool gzip = false) {
  if (gzip) server.sendHeader(F("Content-Encoding"), F("gzip"));
  server.setContentLength(f.size());
  server.send_P(200, ct, PSTR(""));
  if (server.method() == HTTP_HEAD || !f.size()) return;
  sendFile = f;
  sendCli = server.client();
  sendCli.setNoDelay(false);
  sendCli.setTimeout(1500);
  sendRem = f.size();
  sendAt = millis();
}

// Empurra o que couber no buffer do TCP por até 200 ms e devolve a vez para a tela. 5 s sem avanço: desiste.
static void webSendPump() {
  uint8_t buf[512];
  uint32_t t0 = millis();
  while (sendRem) {
    if (!sendCli.connected()) return webSendEnd(true);
    size_t want = sendRem < sizeof buf ? sendRem : sizeof buf, room = sendCli.availableForWrite();
    if (room) {  // qualquer espaço serve: só pacote cheio (536 B) sai sem esperar o ACK do anterior; em blocos fixos caía a 9 KB/s
      if (want > room) want = room;
      size_t n = sendFile.read(buf, want);
      if (n != want) return webSendEnd(true);
      if (n == sendRem) sendCli.setNoDelay(true);  // o último bloco sai já, sem esperar o ACK
      if (sendCli.write(buf, n) != n) return webSendEnd(true);
      sendRem -= n;
      sendAt = millis();
    } else if (millis() - sendAt > 5000) return webSendEnd(true);
    else delay(1);
    if (sendRem && millis() - t0 >= 200) return;
  }
  webSendEnd(false);
}

void webLoop() {
  if (sendRem) return webSendPump();
  uint32_t t0 = millis();
  server.handleClient();
  if (!diagWhere && millis() - t0 >= 500) diagWhere = 4;  // pedido demorado: chegando aos pedaços ou o próprio handler
}
#else
static void webStreamFile(File &f, const char *ct, bool = false) { server.streamFile(f, ct); }
void webLoop() { server.handleClient(); }
#endif

// Respostas JSON grandes usam HTTP em partes: o ESP8266 não precisa manter o documento inteiro em uma
// String contígua no heap. O pedaço vazio no fim fecha a resposta chunked (mesmo padrão de /api/storage).
void jsonBegin() {
#ifdef ESP8266
  webFastClient();
#endif
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, PSTR("application/json"), "");
}

// Um pedaço da resposta em partes; vazio = fim. Só escreve quando o pedaço inteiro cabe no buffer do TCP, então o envio do
// core não fica esperando no meio. Quem para de receber (aba suspensa, Wi-Fi ruim) perde a conexão depois de um prazo só e
// os próximos pedaços voltam na hora: antes cada um esperava de novo, com a tela parada (7,9 s medidos), e o JSON saía furado.
void webSendPart(const String &part) {
#ifdef ESP8266
  WiFiClient cli = server.client();
  const char *p = part.c_str();
  size_t n = part.length();
  do {
    size_t k = n < WEB_PART ? n : WEB_PART;
    uint32_t t0 = millis();
    while (cli.connected() && cli.availableForWrite() < (int)k + 12 && millis() - t0 < WEB_SEND_MS) delay(1);  // 12: tamanho e CRLFs
    if (millis() - t0 >= 500) diagWhere = 3;
    if (!cli.connected() || cli.availableForWrite() < (int)k + 12) {
      cli.abort();  // solta o PCB sem esperar timeout
      return;
    }
    server.sendContent_P(p, k);
    p += k;
    n -= k;
  } while (n);
#else
  server.sendContent(part);
#endif
}

void jsonFlush(String &chunk) {
  if (!chunk.length()) return;
  webSendPart(chunk);
  chunk = "";  // conserva a capacidade para o próximo pedaço, sem fragmentar o heap
  yield();
}

void jsonEnd(String &chunk) {
  jsonFlush(chunk);
  webSendPart("");
}


extern "C" char _heap_start[];  // fim do BSS (linker): daqui até o fim da DRAM (0x3FFFC000) é o heap

uint8_t diagWhere = 0;  // o que o laço está fazendo de demorado: 1 clima, 2 aviso, 3 navegador lento para receber, 4 pedido do painel (diag.stallAt); 0 = outro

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
#ifdef ESP8266
  webFastClient();
#endif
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
  {
    char db[192];
    snprintf_P(db, sizeof db,
               PSTR(",\"diag\":{\"rst\":%d,\"exc\":%d,\"epc\":\"%s\",\"rssi\":%d,\"minheap\":%u,\"frag\":%u,\"up\":%u,\"draw\":%u,\"stall\":%u,\"stallAt\":%u"),
               r ? (int)r->reason : -1, r ? (int)r->exccause : -1, epc,
               WiFi.isConnected() ? (int)WiFi.RSSI() : 0, (unsigned)diagMinHeap, (unsigned)frag,
               (unsigned)((((uint64_t)diagWraps << 32) | millis()) / 1000),
               (unsigned)fullDrawMs, (unsigned)diagStall, (unsigned)diagStallAt);
    j += db;
  }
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
  {
    char db[224];
    snprintf_P(db, sizeof db,
               PSTR(",\"minblk\":%u,\"stack\":%u,\"ramfix\":%u,\"sk\":%u,\"fr\":%u,\"fl\":%u,\"lps\":%u,\"phy\":%d,\"wfr\":%u,\"wfn\":%u"),
               (unsigned)diagMinBlk, (unsigned)ESP.getFreeContStack(), (unsigned)ramFixed(),
               (unsigned)diagSketchSize, (unsigned)diagFreeSketch, (unsigned)diagFlashSize,
               (unsigned)diagLps, (int)WiFi.getPhyMode(), (unsigned)wifiLastReason, (unsigned)wifiDiscN);
    j += db;
    j += F(",\"pw\":");  // quantas redes conhecidas há (0 a 3); só a contagem, nunca o nome nem a senha
    j += prevWifiCount();
    snprintf_P(db, sizeof db,
               PSTR(",\"wfr0\":%u,\"pack\":%u,\"tw\":%u,\"twmax\":%u,\"nomem\":{\"jpg\":%u,\"gif\":%u,\"strip\":%u},\"boot\":{\"scr\":%u,\"wifi\":%u,\"wf\":%u,\"time\":%u,\"src\":%u,\"ntp\":%u}}"),
               (unsigned)wifiNormalReason, (unsigned)packLoadMs, (unsigned)diagTw, (unsigned)diagTwMax,
               (unsigned)diagNoMemN[0], (unsigned)diagNoMemN[1], (unsigned)uiOffscreenFail,
               (unsigned)bootScreenMs, (unsigned)bootWifiMs, (unsigned)bootWifiPath,
               (unsigned)bootTimeMs, (unsigned)bootTimeSrc, (unsigned)bootNtpMs);
    j += db;
  }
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
  const uint32_t lpCrc = langPackCrc();  // trocar chinês por coreano, ou formatar, não muda a Settings
  fnvMix(h, &lpCrc, sizeof lpCrc);
  return h;
}

static void sendState() {
  if (!readOk()) return;
#ifdef ESP8266
#endif
  const bool withCfg = server.method() != HTTP_GET || server.arg("cfg") != "0";
  struct tm t;
  String clock = localNow(t) ? hhmm(t) : "--:--";
  char color[8];
  snprintf_P(color, sizeof(color), PSTR("#%02x%02x%02x"), cfg.colR, cfg.colG, cfg.colB);
  const FSInfo &fi = fsInfoCached();
  String j;
  j.reserve(800);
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
    {
      char cb[128];
      snprintf_P(cb, sizeof cb,
                 PSTR(",\"cfg\":{\"work\":%u,\"short\":%u,\"long\":%u,\"every\":%u,\"cycles\":%u,\"bri\":%u,\"auto\":%u,\"h12\":%u,\"tz\":\""),
                 cfg.work, cfg.shortBreak, cfg.longBreak, cfg.longEvery, cfg.cycles, cfg.brightness, cfg.autoStart, cfg.hour12);
      j = cb;
    }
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
    {
      char cb[304];
      snprintf_P(cb, sizeof cb,
                 PSTR("\",\"bgr\":%u,\"inv\":%u,\"flip\":%u,\"vcom\":%u,\"wdown\":%u,\"tok\":%u,\"tund\":%u,\"pkg\":\"%s\",\"goal\":%u,\"act\":%u,\"lang\":%u,\"nsun\":%u,\"warm\":%u,\"lcdg\":%u,\"animoff\":%u,\"focushide\":%u,\"alexa\":%u,\"rotmin\":%u,\"aclk\":%u,\"ainfo\":%u,\"rk\":%u,\"noffon\":%u,\"noff\":%u"),
                 cfg.bgr, cfg.invert, cfg.flip, cfg.vcom, (unsigned)wifiDowngrades,
                 timeGuard.confirmed ? 1u : 0u, (unsigned)timeGuard.undone,
                 cfg.theme == THEME_PACK ? cfg.facePkg : "",
                 cfg.dailyGoal, cfg.activity, cfg.lang, cfg.nightSun, cfg.warm,
                 cfg.lcdGreen, cfg.animOff, cfg.focusHide, cfg.alexa, cfg.rotMin,
                 cfg.albumClock, cfg.albumInfo, cfg.rank == RANK_SIM ? 1u : cfg.rank == RANK_NAO ? 2u : 0u,
                 cfg.nightOffOn, cfg.nightOffStart);
      j += cb;
      if (langPackOn()) {  // pacote de idioma aberto: o painel compara o CRC com o do site e oferece atualizar
        char lp[40];
        snprintf_P(lp, sizeof lp, PSTR(",\"lp\":{\"c\":\"%s\",\"crc\":\"%08x\"}"), langPackCode(), (unsigned)langPackCrc());
        j += lp;
      } else if (fsOk) {  // guardado e fora de uso: o painel mostra o botão de apagar
        char lk[5];
        if (langPackStored(lk)) {
          j += F(",\"lpk\":\"");
          j += lk;
          j += '"';
        }
      }
    }
    j += F(",\"rot\":\"");
    jsonFlush(j);
    if (rotList.length()) {
      webSendPart(rotList);
      yield();
    }
    j = F("\",\"rott\":\"");
    jsonFlush(j);
    if (rotTimes.length()) {
      webSendPart(rotTimes);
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

static uint8_t argRange(const __FlashStringHelper *name, uint8_t cur, int lo, int hi) {
  if (!server.hasArg(name) || server.arg(name).length() == 0) return cur;
  return constrain(server.arg(name).toInt(), lo, hi);
}


static void sendFiles() {
  if (!readOk()) return;
#ifdef ESP8266
#endif
  String j;
  j.reserve(704);
  jsonBegin();
  j = F("{\"files\":[");
  if (fsOk) {
    static const char *const DIRS[] = {"/image", "/gif"};
    bool first = true;
    size_t count = 0;
    for (const char *dir : DIRS) {
      if (count >= 128) break;
      Dir d = LittleFS.openDir(dir);
      while (d.next() && count < 128) {
        if (d.isDirectory()) continue;
        String fn = d.fileName();
        if (!(isJpg(fn) || isGif(fn)) || fn == "boot.gif" || fn == "boot.jpg") continue;
        if (!first) j += ',';
        first = false;
        j += F("{\"n\":\"");
        jsonEscapeAppend(j, dir);
        j += '/';
        jsonEscapeAppend(j, fn.c_str());
        j += F("\",\"s\":");
        j += (uint32_t)d.fileSize();  // tamanho direto da entrada do diretório (zero File::open)
        j += '}';
        count++;
        if (j.length() > 640) jsonFlush(j);
      }
    }
  }
  j += "]}";
  jsonEnd(j);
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
#ifdef ESP8266
#endif
  secHeaders();
  server.sendHeader("Cache-Control", "no-cache");  // depois de atualizar o firmware, o navegador busca o painel novo
  File f = fsOk ? LittleFS.open("/www/" PANEL_HASH ".gz", "r") : File();
  if (f) {
    server.sendHeader(F("ETag"), F("\"" PANEL_HASH "\""));
    // Comparar pelo tamanho também: o core 3.1.2 "limpa" o cabeçalho de um pedido para o outro com String::clear(),
    // que só zera o tamanho e deixa os bytes. Pelo c_str(), um pedido sem If-None-Match via o ETag do pedido anterior
    // e recebia 304 vazio (página em branco, até em aba anônima) até o relógio reiniciar.
    const String &inm = server.header(F("If-None-Match"));
    if (inm.length() == sizeof("\"" PANEL_HASH "\"") - 1 && !strcmp_P(inm.c_str(), PSTR("\"" PANEL_HASH "\""))) { server.send(304); f.close(); }
    else webStreamFile(f, PSTR("text/html"), true);  // .gz: Content-Encoding: gzip em blocos de 512 B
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
  server.collectHeaders("X-SmallTV", "Content-Length", "Authorization", "Origin", "X-Firmware-Sig", "Sec-Fetch-Site");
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
#ifdef ESP8266
#endif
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
#ifdef ESP8266
#endif
    if (server.hasArg("pkg")) {  // prévia de pacote instalado (/faces/<id>.png, se veio junto)
      const String &id = server.arg("pkg");
      File f = fsOk && idOk(id) ? LittleFS.open("/faces/" + id + ".png", "r") : File();
      if (!f) {
        sendCode(404);
        return;
      }
      server.sendHeader("Cache-Control", F("max-age=300"));
      secHeaders();
      webStreamFile(f, PSTR("image/png"));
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
    char reply[24];
    snprintf_P(reply, sizeof reply, PSTR("{\"vcom\":%u}"), (unsigned)cfg.vcom);
    server.send(200, PSTR("application/json"), reply);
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
    char reply[24];
    snprintf_P(reply, sizeof reply, PSTR("{\"warm\":%u}"), (unsigned)cfg.warm);
    server.send(200, PSTR("application/json"), reply);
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
    if (!panelOk() || server.header(F("Authorization")).length() != 39) {
      LittleFS.remove(F("/live.tmp"));
      deny();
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
    static const char Q0[] PROGMEM = "bri", Q1[] PROGMEM = "non", Q2[] PROGMEM = "nstart", Q3[] PROGMEM = "nend";
    static const char Q4[] PROGMEM = "nbri", Q5[] PROGMEM = "nsun", Q6[] PROGMEM = "warm", Q7[] PROGMEM = "lcdg";
    static const char Q8[] PROGMEM = "beta", Q9[] PROGMEM = "alexa", Q10[] PROGMEM = "rotmin", Q11[] PROGMEM = "cycles";
    static const char Q12[] PROGMEM = "aclk", Q13[] PROGMEM = "ainfo", Q14[] PROGMEM = "animoff", Q15[] PROGMEM = "focushide";
    static const char Q16[] PROGMEM = "rk", Q17[] PROGMEM = "noffon", Q18[] PROGMEM = "noff";
    static const char *const QUIET[] PROGMEM = {Q0, Q1, Q2, Q3, Q4, Q5, Q6, Q7, Q8, Q9, Q10, Q11, Q12, Q13, Q14, Q15, Q16, Q17, Q18};
    cfg.work = argRange(F("work"), cfg.work, 1, 99);
    cfg.shortBreak = argRange(F("short"), cfg.shortBreak, 1, 99);
    cfg.longBreak = argRange(F("long"), cfg.longBreak, 1, 99);
    cfg.longEvery = argRange(F("every"), cfg.longEvery, 1, 8);
    uint8_t cycles = argRange("cycles", cfg.cycles, 0, 99);
    if (cycles != cfg.cycles) sessionFoci = 0;
    cfg.cycles = cycles;
    cfg.brightness = argRange(FPSTR(Q0), cfg.brightness, 5, 100);  // mínimo 5: com 0 a tela apagaria
    cfg.autoStart = argRange(F("auto"), cfg.autoStart, 0, 1);
    cfg.hour12 = argRange(F("h12"), cfg.hour12, 0, 1);
    if (server.hasArg(F("theme")) && server.arg(F("theme")).length()) {  // embutido: libera o motor de pacotes
      cfg.theme = argRange(F("theme"), cfg.theme, 0, THEME_COUNT - 1);
      facePackUnload();
    }
    if (server.hasArg(F("pkg"))) {
      if (inAlbum) stopAlbum();  // GIFs do álbum ocupam ~24 KB de heap: libera antes de carregar o pacote
      if (loadPack(server.arg(F("pkg")))) {
        cfg.theme = THEME_PACK;
        strlcpy(cfg.facePkg, server.arg(F("pkg")).c_str(), sizeof cfg.facePkg);
      }
    }
    uint8_t goal = argRange(F("goal"), cfg.dailyGoal, 1, 30);
    if (goal != cfg.dailyGoal) {  // a sequência é contada com a meta atual
      cfg.dailyGoal = goal;
      statsCompute();
    }
    cfg.activity = argRange(F("act"), cfg.activity, 0, ACT_COUNT - 1);
    uint8_t lang = argRange(F("lang"), cfg.lang, 0, LANG_PACK);
    if (lang != cfg.lang) {
      cfg.lang = lang;
      if (lang != LANG_PACK) langPackClose();  // o arquivo fica aberto só com o pacote em uso
      else if (fsOk && !recoveryMode && !langPackOn()) langPackOpen();
      uiSetLang(lang);
    }
    uint8_t bgr = argRange(F("bgr"), cfg.bgr, 0, 1), inv = argRange(F("inv"), cfg.invert, 0, 1),
            flip = argRange(F("flip"), cfg.flip, 0, 1);
    bool panelChanged = bgr != cfg.bgr || inv != cfg.invert || flip != cfg.flip;
    cfg.bgr = bgr;
    cfg.invert = inv;
    cfg.flip = flip;
    cfg.mode = argRange(F("mode"), cfg.mode, 0, 2);
    cfg.albumDelay = argRange(F("delay"), cfg.albumDelay, 3, 255);
    uint8_t prevAclk = cfg.albumClock, prevAinfo = cfg.albumInfo;
    cfg.albumClock = argRange(FPSTR(Q12), cfg.albumClock, 0, 7);
    cfg.albumInfo = argRange(FPSTR(Q13), cfg.albumInfo, 0, 1);
    cfg.albumShuffle = argRange(F("shuffle"), cfg.albumShuffle == ALBUM_SHUFFLE_ON, 0, 1) ? ALBUM_SHUFFLE_ON : 0;
    cfg.nightOn = argRange(FPSTR(Q1), cfg.nightOn, 0, 1);
    cfg.nightStart = argRange(FPSTR(Q2), cfg.nightStart, 0, 23);
    cfg.nightEnd = argRange(FPSTR(Q3), cfg.nightEnd, 0, 23);
    cfg.nightBri = argRange(FPSTR(Q4), cfg.nightBri, 0, 100);
    cfg.nightSun = argRange(FPSTR(Q5), cfg.nightSun, 0, 1);
    cfg.warm = argRange(FPSTR(Q6), cfg.warm, 0, 100);
    cfg.nightOffOn = argRange(FPSTR(Q17), cfg.nightOffOn, 0, 1);
    cfg.nightOffStart = argRange(FPSTR(Q18), cfg.nightOffStart, 0, 23);
    cfg.lcdGreen = argRange(FPSTR(Q7), cfg.lcdGreen, 0, 1);
    uint8_t animOff = argRange(FPSTR(Q14), cfg.animOff, 0, 1);
    if (animOff != cfg.animOff) uiInvalidate();  // o mostrador troca na hora entre animado e o quadro fixo
    cfg.animOff = animOff;
    uint8_t focusHide = argRange(FPSTR(Q15), cfg.focusHide, 0, 1);
    if (focusHide != cfg.focusHide) uiInvalidate();  // a contagem de focos e a umidade trocam na hora
    cfg.focusHide = focusHide;
    if (server.hasArg(FPSTR(Q16))) {
      uint8_t rk = argRange(FPSTR(Q16), 0, 0, 2);
      cfg.rank = rk == 1 ? RANK_SIM : rk == 2 ? RANK_NAO : 0;
    }
    cfg.rotMin = argRange(FPSTR(Q10), cfg.rotMin, 0, 240);
    cfg.alexa = argRange(FPSTR(Q9), cfg.alexa, 0, 1);
    alexaBegin();  // ligada agora: começa a responder à descoberta sem reiniciar
    if (server.hasArg(F("rot"))) rotSet(server.arg(F("rot")));
    if (server.hasArg(F("rott"))) rotTimesSet(server.arg(F("rott")));
    uint8_t won = argRange(F("won"), cfg.weatherOn, 0, 1);
    uint8_t fahr = argRange(F("fahr"), cfg.fahr, 0, 1), rain = argRange(F("rain"), cfg.rainAlert, 0, 1);
    cfg.beta = argRange(FPSTR(Q8), cfg.beta, 0, 1);
    if (fahr != cfg.fahr || rain != cfg.rainAlert) uiInvalidate();  // números e aviso mudam na tela
    cfg.fahr = fahr;
    cfg.rainAlert = rain;
    const String &color = server.arg(F("color"));
    if (color.length() == 7 && color[0] == '#') {
      long v = strtol(color.c_str() + 1, nullptr, 16);
      cfg.colR = v >> 16;
      cfg.colG = v >> 8;
      cfg.colB = v;
    }
    // aspas ou barra quebrariam o JSON de /api/state e travariam o painel
    String tz = server.arg(F("tz"));
    tz.trim();
    if (tz.length() > 0 && safeText(tz)) {
      strlcpy(cfg.tz, tz.c_str(), sizeof(cfg.tz));
      applyTimezone();
    }
    bool newPlace = false;
    // fora de ±90/±180 não é lugar; também impede estouro na conversão decimal do estado
    float lat = parseDec(server.arg(F("lat"))), lon = parseDec(server.arg(F("lon")));
    if (server.hasArg(F("lat")) && server.hasArg(F("lon")) && safeText(server.arg(F("city"))) && fabsf(lat) <= 90 && fabsf(lon) <= 180) {
      cfg.lat = lat;
      cfg.lon = lon;
      strlcpy(cfg.city, server.arg(F("city")).c_str(), sizeof(cfg.city));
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
    bool quiet = true;
    for (int i = 0; quiet && i < server.args(); i++) {
      bool q = false;
      for (size_t k = 0; k < sizeof QUIET / sizeof QUIET[0]; k++) q |= server.argName(i) == FPSTR(pgm_read_ptr(&QUIET[k]));
      quiet = q || server.argName(i) == "plain";
    }
    if (!panelChanged && !newPlace) saveSettingsDeferred();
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
    if (!fsOk && fsLayout2()) {  // não abriu ao ligar: o fsMount tenta de novo e só apaga se falhar outra vez
      if (fsMark.magic == FS_MAGIC) {  // sem FS2A a migração não terminou: o próximo início já refaz, lendo o FS antigo
        fsMark.magic = FS_PEDE;
        EEPROM.put(FS_OFF, fsMark);
        EEPROM.commit();
      }
      server.send_P(200, PSTR("text/plain"), PSTR("ok"));
      delay(300);
      safeRestart();
      return;
    }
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
#ifdef ESP8266
#endif
    const String &f = server.arg("f");
    File file;
    if (fsOk && mediaPath(f)) file = LittleFS.open(f, "r");
    if (!file) {
      server.send_P(404, PSTR("text/plain"), PSTR("nao encontrado"));
      return;
    }
    server.sendHeader("Cache-Control", F("max-age=2592000"));  // 30 dias: o painel põe &v=<tamanho> na URL
    secHeaders();
    webStreamFile(file, isGif(f) ? PSTR("image/gif") : PSTR("image/jpeg"));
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
    if (server.hasArg("go") && !panelOk()) { deny(); return; }  // varrer é uma ação: tira o rádio do canal, e outro site não pode pedir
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

