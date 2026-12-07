// Wi-Fi: conexão pela rede salva, proteção contra rebaixamento e portal de configuração.
// Portal próprio no lugar do WiFiManager (~45 KB): o binário precisa caber ao lado do firmware atual.
#include "../app.h"

DNSServer dns;

bool portalMode = false;

// ---------- proteção contra rebaixamento do Wi-Fi (CVE-2020-12638) ----------
// Um beacon falso com o bit de privacidade desligado, junto com um aviso de troca de canal, faz o SDK
// do ESP8266 passar a conversar SEM criptografia com o ponto de acesso de quem está por perto. A
// Espressif não corrigiu isso no NONOS SDK do núcleo Arduino; o contorno conhecido é observar a troca
// do modo de autenticação e reconectar quando ele enfraquece. reconnect() mantém a rede salva
// (disconnect() apagaria a senha) e a nova conexão só aceita WPA ou melhor.
static WiFiEventHandler wifiAuthHandler;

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
}

// Conexão com canal e BSSID fixos (ver connectStored): se cair e não voltar logo (o roteador mudou de canal ou, numa
// rede mesh, o ponto de acesso é outro), volta à rede salva sem fixar nada.
static bool wifiPinned = false;

static uint32_t wifiLostAt = 0;

static void wifiUnpin() {
  String ssid = WiFi.SSID(), psk = WiFi.psk();
  WiFi.persistent(false);
  WiFi.begin(ssid.c_str(), psk.c_str());
  wifiPinned = false;
}

void wifiGuardLoop() {
  if (wifiPinned) {
    if (WiFi.status() == WL_CONNECTED) wifiLostAt = 0;
    else if (!wifiLostAt) wifiLostAt = millis() | 1;
    else if (millis() - wifiLostAt > 15000) wifiUnpin();
  }
  if (!wifiDowngrade) return;
  wifiDowngrade = false;
  wifiDowngrades++;
  WiFi.reconnect();
}

static uint32_t ssidHash(const String &s) {  // FNV-1a
  uint32_t h = 2166136261u;
  for (char c : s) h = (h ^ (uint8_t)c) * 16777619u;
  return h;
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

// Rede salva no SDK. Com o canal e o BSSID do último roteador (EEPROM, ver wifiHintSave) o SDK não varre os 13
// canais: conecta direto. Só na RAM (persistent desligado): o BSSID fixo não vai para a flash, que segue com a rede
// de sempre. Se não conectar em poucos segundos, volta à varredura completa.
// O persistent fica desligado (padrão do núcleo 3.1.2) desde o boot e só é ligado logo antes de uma gravação de
// propósito (/save, /api/wifireset, /rec/wifi, /rec/wipe). Ligado, WiFi.mode() e softAP() gravam o modo e o AP na flash
// do SDK: no ciclo "rede sumiu → portal → reinicia em 5 min" o modo padrão era regravado a cada volta (~288/dia).
bool connectStored(uint32_t timeoutMs) {
  uint32_t t0 = millis();
  WiFi.mode(WIFI_STA);
  WiFi.hostname(netName);
  bool hardened = wifiHarden();
  if (!hardened && WiFi.status() == WL_CONNECTED) {  // o SDK conectou sozinho enquanto a tela iniciava
    bootWifiPath = 2;
    return true;
  }
  WifiHint h;
  EEPROM.get(WIFIH_OFF, h);
  String ssid = WiFi.SSID(), psk = WiFi.psk();
  bool ok;
  if (!ssid.length() || h.magic != WIFI_MAGIC || h.ssid != ssidHash(ssid) || h.chan < 1 || h.chan > 13) {
    WiFi.begin();
    ok = waitWifi(timeoutMs);
  } else {
    WiFi.persistent(false);
    WiFi.begin(ssid.c_str(), psk.c_str(), h.chan, h.bssid);
    ok = waitWifi(min<uint32_t>(4000, timeoutMs));
    if (ok) {
      bootWifiPath = 1;
      wifiPinned = true;
    } else {
      bootWifiPath = 3;
      WiFi.begin(ssid.c_str(), psk.c_str());
      uint32_t used = millis() - t0;
      ok = waitWifi(used < timeoutMs ? timeoutMs - used : 0);
    }
  }
  if (bootWifiIpOnly) bootWifiPath |= 8;  // conectou pelo IP, com o SDK dizendo que não (ver waitWifi)
  return ok;
}

// Guarda canal e BSSID do roteador atual; só grava a flash se mudou (outra rede, outro canal, outro roteador)
void wifiHintSave() {
  String ssid = WiFi.SSID();
  int32_t ch = WiFi.channel();
  if (!ssid.length() || ch < 1 || ch > 13) return;
  WifiHint h = {WIFI_MAGIC, ssidHash(ssid), {}, (uint8_t)ch, 0}, old;
  memcpy(h.bssid, WiFi.BSSID(), 6);
  EEPROM.get(WIFIH_OFF, old);
  if (!memcmp(&old, &h, sizeof h)) return;
  EEPROM.put(WIFIH_OFF, h);
  EEPROM.commit();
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

static const char PORTAL_HEAD[] PROGMEM =
    "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
    "<title>SmallTV Wi-Fi</title><style>body{font:16px system-ui;background:#111;color:#eee;max-width:380px;margin:auto;padding:20px}"
    "input,button{width:100%;box-sizing:border-box;padding:12px;margin:6px 0 14px;border-radius:10px;border:1px solid #333;background:#1c1c1c;color:#eee;font:inherit}"
    "button{background:#ff5a47;border:0;font-weight:700}p{color:#aaa}a{color:#ff5a47}"
    ".n{display:flex;align-items:center;padding:10px 12px;margin:6px 0;border:1px solid #333;border-radius:10px;background:#1c1c1c;word-break:break-all}"
    ".n input{width:auto;margin:0 10px 0 0}</style><h2>SmallTV Wi-Fi</h2>";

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
  WiFi.scanNetworks(true);  // assíncrona: o servidor não espera os ~3 s da varredura; o GET / lê o resultado
  dns.start(53, "*", WiFi.softAPIP());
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
    c.reserve(800);
    c = FPSTR(PORTAL_HEAD);
    c += F("<p>");
    if (n == WIFI_SCAN_RUNNING) ADD_TR(c, "Procurando redes&hellip;", "Looking for networks&hellip;", "Buscando redes&hellip;");
    else if (k) ADD_TR(c, "Escolha a sua rede:", "Choose your network:", "Elige tu red:");
    else ADD_TR(c, "Nenhuma rede encontrada. O rel&oacute;gio s&oacute; enxerga redes de 2,4 GHz: aproxime-o do roteador e toque em Atualizar lista.",
                "No networks found. The clock only sees 2.4 GHz networks: move it closer to the router and tap Refresh list.",
                "No se encontr&oacute; ninguna red. El reloj solo ve redes de 2,4 GHz: ac&eacute;rcalo al router y toca Actualizar lista.");
    c += F("</p><form method=post action=/save>");
    for (int j = 0; j < k; j++) {
      String ssid = WiFi.SSID(pick[j]);
      c += F("<label class=n><input type=radio name=s value=\"");
      htmlEscapeAppend(c, ssid);
      c += F("\">");
      htmlEscapeAppend(c, ssid);
      c += F("</label>");
      if (c.length() > 480) {
        server.sendContent(c);
        c = "";
      }
    }
    ADD_TR(c, "Nome da rede (se n&atilde;o estiver na lista)", "Network name (if not listed)", "Nombre de la red (si no aparece)");
    c += F("<input name=h autocapitalize=none autocorrect=off spellcheck=false>");
    c += formTokenField();
    ADD_TR(c, "Senha", "Password", "Contrase&ntilde;a");
    c += F("<input name=p type=password><button>");
    ADD_TR(c, "Conectar", "Connect", "Conectar");
    c += F("</button></form><p><a href=/scan>");
    ADD_TR(c, "Atualizar lista", "Refresh list", "Actualizar lista");
    c += F("</a></p>");
    // varredura em andamento: tenta de novo em 3 s, sem apagar o que a pessoa já digitou
    if (n == WIFI_SCAN_RUNNING)
      c += F("<script>setTimeout(function(){var f=document.forms[0];if(!f.h.value&&!f.p.value)location.reload()},3000)</script>");
    server.sendContent(c);
    server.sendContent("");
  });
  server.on("/scan", HTTP_GET, [] {  // "Atualizar lista": recomeça a varredura (já em andamento: nada muda)
    WiFi.scanNetworks(true);
    server.sendHeader("Location", "/");
    sendCode(302);
  });
  server.on("/save", HTTP_POST, [] {
    if (!formOk()) { deny(); return; }
    PageLang lang;
    String ssid = server.arg("h");  // nome digitado (rede oculta ou fora da lista) vale mais que a rede marcada
    if (!ssid.length()) ssid = server.arg("s");
    String p = F("<meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
                 "<body style='font:16px system-ui;background:#111;color:#eee;padding:20px'>");
    if (!ssid.length() || ssid.length() > 32) {
      ADD_TR(p, "Escolha uma rede da lista ou digite o nome dela.", "Pick a network from the list or type its name.",
             "Elige una red de la lista o escribe su nombre.");
      p += F("<p><a href=/ style=color:#ff5a47>");
      ADD_TR(p, "Voltar", "Back", "Volver");
      p += F("</a>");
      server.send(400, "text/html", p);
      return;
    }
    ADD_TR(p, "Conectando... O rel&oacute;gio vai reiniciar e mostrar o endere&ccedil;o do painel na tela.",
           "Connecting... The clock will restart and show the panel address on screen.",
           "Conectando... El reloj se reiniciar&aacute; y mostrar&aacute; la direcci&oacute;n del panel en la pantalla.");
    server.send(200, "text/html", p);
    delay(500);
    WiFi.setAutoReconnect(true);  // desfaz a parada do startPortal antes de gravar a rede (se o SDK guardar a política junto, guarda a ligada)
    WiFi.persistent(true);
    WiFi.begin(ssid.c_str(), server.arg("p").c_str());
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
