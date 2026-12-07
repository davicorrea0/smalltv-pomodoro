// Proteção do painel (Host, X-SmallTV, login Basic, throttle por IP e chave de escrita dos miniapps).
#include "../app.h"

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
