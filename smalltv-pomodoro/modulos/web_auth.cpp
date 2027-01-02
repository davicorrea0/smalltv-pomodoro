// Autenticação do painel, chaves de miniapps, cabeçalhos de segurança e contorno TIME_WAIT do lwIP.
#include "../app.h"
#include <lwip/tcp.h>  // tcp_abort (tcpTwPurge)

// respostas curtas repetidas nas rotas: um só corpo no binário em vez de três String temporárias em cada uso
static void sendOk() { server.send_P(200, PSTR("text/plain"), PSTR("ok")); }
static void sendCode(int code) { server.send_P(code, PSTR("text/plain"), PSTR("")); }

static uint32_t diagTw = 0;
static uint8_t diagTwMax = 0;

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

// Formulários HTML puros (configuração e recuperação) levam um código aleatório da sessão: outra página
// pode enviar o formulário, mas não consegue ler o código.
String formToken;

void newFormToken() {
  char token[33];
  snprintf_P(token, sizeof token, PSTR("%08x%08x%08x%08x"), ESP.random(), ESP.random(), ESP.random(), ESP.random());
  formToken = token;
}

String formTokenField() { return String(F("<input type=hidden name=csrf value=\"")) + formToken + "\">"; }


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
  bool ok = safeIpv4Host(h.c_str(), h.length()) || safeOwnHost(h.c_str(), h.length(), netName) ||
            (lanName[0] && safeOwnHost(h.c_str(), h.length(), lanName));
  if (ok) noteLanActivity();
  return ok;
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
static PGM_P appsAuthErrMsg(uint16_t code) {
  return code == 429 ? PSTR("Tente novamente em alguns segundos")
       : code == 403 ? PSTR("desligado: crie a chave no painel")
                     : PSTR("chave invalida");
}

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
    server.send_P(403, PSTR("text/plain"), appsAuthErrMsg(403));
    return false;
  }
  const String &h = server.header(F("Authorization"));
  bool ok = appsBearerOk(h.c_str(), h.length(), key);
  memset(key, 0, sizeof key);
  if (!ok) {
    appsThrottle.fail(ip, millis());
    server.send_P(401, PSTR("text/plain"), appsAuthErrMsg(401));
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
