// Wi-Fi: guarda de autenticação, potência TX adaptativa, redes salvas e portal cativo de configuração.
#include "../app.h"
#include "../wifi_fallback.h"
#include "../redes_salvas.h"
#include "../fonts_portal.h"
#ifdef ESP8266
extern "C" {
#include <user_interface.h>
}
#endif

static uint16_t wifiDowngrades = 0;  // rebaixamentos do Wi-Fi bloqueados desde que ligou (ver wifiGuardLoop)
// Diagnóstico da conexão (issue #250): motivo da última desconexão do SDK (WiFiDisconnectReason; 0 = nenhuma) e quantas
// houve desde que ligou (satura em 255). A saída da nossa própria desconexão (8, ASSOC_LEAVE) não conta.
static uint8_t wifiLastReason = 0, wifiDiscN = 0;
static uint8_t wifiNormalReason = 0;  // motivo com que o connectStored do boot desistiu (0 = conectou); as tentativas do portal mudam só o wifiLastReason
static uint32_t wifiScanAt = 0;  // varredura pedida pelo painel e ainda não servida (0 = nenhuma)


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
static uint32_t lastLanRxMs = 0, lastZombieRetryMs = 0;

void noteLanActivity() {
  lastLanRxMs = millis() | 1;
  cpuBoost(1500);
}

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
  uint32_t now = millis();
  if (wifiScanAt && now - wifiScanAt > 30000 && WiFi.scanComplete() != WIFI_SCAN_RUNNING) {  // ninguém buscou a lista
    WiFi.scanDelete();
    wifiScanAt = 0;
  }
  if (wifiDowngrade) {
    wifiDowngrade = false;
    wifiDowngrades++;
    WiFi.reconnect();
    return;
  }
  // Recuperação de "Wi-Fi zumbi": associado (WL_CONNECTED), mas clima falhando >= 3× e sem tráfego SNTP/LAN há 20 min.
  const uint32_t ZOMBIE_MS = 1200000UL;
  if (WiFi.status() == WL_CONNECTED && wxBack.fails >= 3 && now > ZOMBIE_MS &&
      (!lastSntpRxMs || (uint32_t)(now - lastSntpRxMs) >= ZOMBIE_MS) &&
      (!lastLanRxMs || (uint32_t)(now - lastLanRxMs) >= ZOMBIE_MS) &&
      (!lastZombieRetryMs || (uint32_t)(now - lastZombieRetryMs) >= ZOMBIE_MS)) {
    lastZombieRetryMs = now | 1;
    WiFi.reconnect();
  }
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

static const char PORTAL_CSS[] PROGMEM =
    "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
    "<meta name=theme-color content=#0e0e10><title>SmallTV</title><style>"
    "@font-face{font-family:Silk;font-weight:400;font-display:swap;src:url(/f.woff2)format('woff2')}"
    "*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}:root{color-scheme:dark}"
    "body{margin:0;font:15px/1.45 system-ui,-apple-system,'Segoe UI',Roboto,sans-serif;background:#0e0e10;color:#f4f4f5}"
    "header{display:flex;justify-content:space-between;align-items:center;max-width:480px;margin:auto;padding:14px 16px}"
    "header b,h2{font-family:Silk,system-ui,sans-serif;font-weight:400;font-size:16px}"
    "header b{display:inline-flex;align-items:center;gap:9px;letter-spacing:1px}header span{color:#8b8b93;font-variant-numeric:tabular-nums}"
    ".net{display:inline-block;width:8px;height:8px;border-radius:50%;background:#ff5a47;margin-right:8px;vertical-align:middle}.net.on{background:#3ecf7a}"
    "main{max-width:480px;margin:auto;padding:4px 16px 32px}"
    "h2{color:#8b8b93;text-transform:uppercase;margin:22px 4px 10px}main>h2:first-child{margin-top:8px}"
    ".card{background:#18181b;border:1px solid #2a2a2f;border-radius:20px;padding:18px;margin-bottom:12px}"
    "label small{color:#8b8b93}.alx,.err{padding:11px 12px;border-radius:10px;background:#0e0e10;font-size:14px;margin-bottom:10px}"
    ".alx{display:flex;align-items:center;gap:8px}.alx i{width:8px;height:8px;border-radius:50%;background:#e0a030;flex:none;animation:p 1.2s infinite}"
    "@keyframes p{50%{opacity:.3}}.err{background:#261414;border:1px solid #5a2824;color:#ff8b82}.err small{display:block;margin-top:4px;color:#d69e7a}"
    ".nets{display:flex;flex-direction:column;gap:8px}.n{display:flex;align-items:center;gap:10px;padding:12px 13px;border:1px solid #2a2a2f;border-radius:12px;background:#0e0e10;cursor:pointer}"
    ".n:has(:checked){border-color:#ff5a47;background:#202024}.n input{width:18px;height:18px;margin:0;accent-color:#ff5a47;flex:none}.nm{flex:1;min-width:0;overflow-wrap:anywhere;font-weight:500}"
    ".sig{display:inline-flex;align-items:flex-end;gap:2px;height:12px;flex:none}.sig i{width:3px;border-radius:1px;background:rgba(244,244,245,.22)}"
    ".sig i:nth-child(1){height:3px}.sig i:nth-child(2){height:6px}.sig i:nth-child(3){height:9px}.sig i:nth-child(4){height:12px}"
    ".s1 i:nth-child(1),.s2 i:nth-child(-n+2),.s3 i:nth-child(-n+3),.s4 i{background:#f4f4f5}"
    ".fld{display:flex;flex-direction:column;gap:6px;padding:11px 0}.nets+.fld{margin-top:12px;padding-top:14px;border-top:1px solid #2a2a2f}"
    "input.in{width:100%;background:#0e0e10;color:#f4f4f5;border:1px solid #2a2a2f;border-radius:10px;padding:10px 12px;font:inherit;font-size:16px;outline:none}input.in:focus{border-color:#ff5a47}"
    ".pwf{position:relative;display:flex}.pwf input{padding-right:40px}"
    ".olho{position:absolute;right:2px;top:0;bottom:0;width:36px;padding:0;background:none;border:0;color:#8b8b93;cursor:pointer;display:flex;align-items:center;justify-content:center}"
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
    server.sendContent_P(PORTAL_CSS);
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
    p = FPSTR(PORTAL_CSS);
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
