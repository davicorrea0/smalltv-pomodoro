// SmallTV Ultra (GeekMagic, ESP8266) - firmware alternativo
// Relógio (3 temas) + clima + álbum de fotos/GIFs + brilho noturno + Pomodoro
//
// Hardware (fonte: devices.esphome.io/devices/geekmagic-ultra):
//   Tela ST7789 240x240, SPI hardware CLK=GPIO14 MOSI=GPIO13, sem CS (SPI modo 3)
//   DC=GPIO0  RST=GPIO2  Backlight=GPIO5 (PWM invertido)
// Flash: layout 4M2M (programa até ~1 MB; LittleFS em 0x200000-0x3FA000). Até a 1.23 o layout era 4M3M, igual
// ao firmware original (LittleFS em 0x100000-0x3FA000, constantes do binário V9.0.50, offset 0x14d00), que
// deixava só ~1 MB para o programa e a cópia da atualização. EEPROM (0x3FB000), RF cal e dados do SDK ficam
// nos mesmos endereços nos dois layouts, então os ajustes sobrevivem; o LittleFS é que muda de lugar: no
// primeiro início em 4M2M ele é formatado (ver fsMount). A mesma fonte ainda compila em 4M3M (LAYOUT=4M3M
// em compilar.sh), para uma versão de transição que só leva o painel novo.


#include "app.h"
// Os módulos ficam em modulos/ (fora da raiz do sketch, o arduino-cli não os compila sozinhos) e entram aqui,
// numa só unidade de compilação: assim o compilador ainda junta as funções pequenas entre eles, e o binário fica
// do tamanho de quando tudo estava neste arquivo. Separados em 11 .cpp, o firmware crescia ~1,8 KB (inlining
// perdido, construtores globais e cópias dos templates do servidor web em cada arquivo). Cada módulo inclui app.h
// e usa dos outros só o que está declarado nele; o que é de um módulo só fica static (nomes repetidos não compilam).
#include "modulos/settings.cpp"
#include "modulos/clock_sync.cpp"
#include "modulos/backlight.cpp"
#include "modulos/pomodoro.cpp"
#include "modulos/net_services.cpp"
#include "modulos/weather.cpp"
#include "modulos/storage_stats.cpp"
#include "modulos/album.cpp"
#include "modulos/notify.cpp"
#include "modulos/ota_update.cpp"
#include "modulos/web_portal.cpp"

Adafruit_ST7789 tft(-1, PIN_DC, PIN_RST);

// Linhas de pixels para a tela. A Adafruit GFX 1.13 manda cada linha pelo SPI.writeBytes, que lê a
// memória de 4 em 4 bytes: com a linha num endereço que não é múltiplo de 4 (texto da fonte vetorial,
// recortes, faixas de largura ímpar) o ESP8266 dá exceção de alinhamento e reinicia (issue #4).
// Toda linha passa por aqui: desalinhada, vai por uma cópia alinhada.
// A cópia alinhada usa uiRowBuf(), o mesmo buffer do gifDraw e do Flip (nunca em uso ao mesmo tempo): quem já
// o entrega alinhado nem é copiado. Um buffer só em vez de três (RAM fixa).
void tftPixels(uint16_t *px, int n) {
  if (!((uintptr_t)px & 3)) {
    tft.writePixels(px, n);
    return;
  }
  while (n > 0) {
    int k = n < 240 ? n : 240;
    memmove(uiRowBuf(), px, k * 2);  // px pode estar dentro do próprio buffer (linha do Flip recortada)
    tft.writePixels(uiRowBuf(), k);
    px += k;
    n -= k;
  }
}

// drawRGBBitmap com o recorte da tela feito antes, para cada linha passar por tftPixels
void tftBitmap(int16_t x, int16_t y, uint16_t *px, int16_t w, int16_t h) {
  int x0 = max<int>(x, 0), y0 = max<int>(y, 0), x1 = min<int>(x + w, tft.width()), y1 = min<int>(y + h, tft.height());
  if (x1 <= x0 || y1 <= y0) return;
  tft.startWrite();
  tft.setAddrWindow(x0, y0, x1 - x0, y1 - y0);
  for (int r = y0; r < y1; r++) tftPixels(px + (r - y) * w + (x0 - x), x1 - x0);
  tft.endWrite();
}

// Versão para pixels já em Big-Endian (ST7789 nativo): evita os dois swapBytes() da Adafruit_SPITFT em fotos/GIFs.
void tftPixelsBE(uint16_t *px, int n) {
  if (!((uintptr_t)px & 3)) {
    tft.writePixels(px, n, true, true);
    return;
  }
  while (n > 0) {
    int k = n < 240 ? n : 240;
    memmove(uiRowBuf(), px, k * 2);
    tft.writePixels(uiRowBuf(), k, true, true);
    px += k;
    n -= k;
  }
}

void tftBitmapBE(int16_t x, int16_t y, uint16_t *px, int16_t w, int16_t h) {
  int x0 = max<int>(x, 0), y0 = max<int>(y, 0), x1 = min<int>(x + w, tft.width()), y1 = min<int>(y + h, tft.height());
  if (x1 <= x0 || y1 <= y0) return;
  tft.startWrite();
  tft.setAddrWindow(x0, y0, x1 - x0, y1 - y0);
  for (int r = y0; r < y1; r++) tftPixelsBE(px + (r - y) * w + (x0 - x), x1 - x0);
  tft.endWrite();
}

// ---------- tela (desenho em ui.cpp) ----------
// Ajuste anti-fantasma: a tensão comum (VCOM) ideal muda de painel para painel. Fora do ponto, sobra
// corrente contínua no cristal líquido e uma imagem parada por horas fica marcada ("fantasma"). O painel
// mostra uma estampa que tremula quando o VCOM está errado; a pessoa ajusta até ela parar e salva.
void applyVcom(uint8_t v) { tft.sendCommand(0xBB, &v, 1); }

// Calibração analógica padrão ST7789V 240x240 IPS (gama + contraste de fotos/GIFs).
// A Adafruit_ST7789 não envia estes comandos, deixando os meios-tons lavados; VCOM (0xBB) segue em applyVcom().
static const uint8_t PANEL_GAMMA_INIT[] PROGMEM = {
  0xB2, 5, 0x0C, 0x0C, 0x00, 0x33, 0x33,                                                    // PORCTRL
  0xB7, 1, 0x35,                                                                            // GCTRL (VGH/VGL)
  0xC0, 1, 0x2C,                                                                            // LCMCTRL
  0xC2, 2, 0x01, 0xFF,                                                                      // VDVVRHEN (habilita VRHS/VDVSET)
  0xC3, 1, 0x12,                                                                            // VRHS (4,45 V: contraste)
  0xC4, 1, 0x20,                                                                            // VDVSET (0 V)
  0xC6, 1, 0x0F,                                                                            // FRCTRL2 (60 Hz)
  0xD0, 2, 0xA4, 0xA1,                                                                      // PWCTRL1
  0xE0, 14, 0xD0, 0x04, 0x0D, 0x11, 0x13, 0x2B, 0x3F, 0x54, 0x4C, 0x18, 0x0D, 0x0B, 0x1F, 0x23,  // PVGAMCTRL
  0xE1, 14, 0xD0, 0x04, 0x0C, 0x11, 0x13, 0x2C, 0x3F, 0x44, 0x51, 0x2F, 0x1F, 0x1F, 0x20, 0x23,  // NVGAMCTRL
  0
};

static void applyPanelGamma() {
  uint8_t buf[14];
  for (const uint8_t *p = PANEL_GAMMA_INIT;;) {
    uint8_t cmd = pgm_read_byte(p++);
    if (!cmd) break;
    uint8_t n = pgm_read_byte(p++);
    memcpy_P(buf, p, n);
    p += n;
    tft.sendCommand(cmd, buf, n);
  }
}

uint32_t vcomTestUntil = 0;  // teste na tela até este millis()

uint8_t vcomTest = UI_VCOM_DEFAULT;     // valor em teste (aplicado, ainda não salvo)

int8_t vcomDraw = 0;         // 2 = desenhar a estampa toda, 1 = só o valor

// Ordem de cor, inversão e rotação variam entre unidades do SmallTV: tudo configurável no painel.
// Rolagem vertical por hardware (VSCRDEF 0x33 / VSCSAD 0x37), usada por uiScroll* em ui.cpp.
// A RAM do ST7789 tem 320 linhas e o vidro 240 mostra as 240 primeiras que o painel LÊ (linha lida n
// mostra a linha de RAM n + VSCSAD). Onde ficam na RAM as linhas que a biblioteca escreve:
//   normal (setRotation(2), MADCTL sem MY): endereço de linha = y, y = 0..239 -> RAM 0..239; a margem
//     (80 linhas sem vidro) é o endereço 240..319.
//   girado (setRotation(0), MADCTL MX|MY): endereço = y + 80, e o MY espelha a RAM (RAM = 319 - endereço),
//     então y = 0..239 -> RAM 239..0 e a margem é o endereço 0..79 (RAM 319..240).
// O MY só espelha o acesso de escrita; o VSCSAD continua em linhas lidas. Por isso, para o conteúdo subir
// na vista da pessoa, o girado precisa de VSCSAD = rows - offset (uiScrollSad em ui.h). O chip rola a
// área toda de uma vez: aqui TFA = BFA = 0 e VSA = rows (as faixas fixas não cabem, ver ui.h).
// Em qualquer dos dois, y = 0..239 do desenho continua sendo o mesmo endereço durante a rolagem.
static int16_t scrollDef = 0;  // VSA enviado por último (0 = ainda não)

static void tftScroll(int16_t rows, int16_t offset) {
  int16_t r = rows ? rows : 320;
  if (r != scrollDef) {
    uint8_t d[6] = {0, 0, (uint8_t)(r >> 8), (uint8_t)r, (uint8_t)((320 - r) >> 8), (uint8_t)(320 - r)};
    tft.sendCommand(0x33, d, 6);
    scrollDef = r;
  }
  uint16_t sad = uiScrollSad(cfg.flip, r, offset);
  uint8_t a[2] = {(uint8_t)(sad >> 8), (uint8_t)sad};
  tft.sendCommand(0x37, a, 2);
}

// Deixa preta a margem da RAM (80 linhas além do vidro). Ela nunca é desenhada depois disto: só aparece
// durante uma rolagem, e o conteúdo antigo da RAM (lixo depois de ligar) apareceria no vão.
static void tftClearMargin() {
  uint16_t a0 = cfg.flip ? 0 : 240;  // endereços de linha da margem, sem o offset da biblioteca
  uint8_t ca[4] = {0, 0, 0, 239}, ra[4] = {(uint8_t)(a0 >> 8), (uint8_t)a0, (uint8_t)((a0 + 79) >> 8), (uint8_t)(a0 + 79)};
  tft.sendCommand(ST77XX_CASET, ca, 4);
  tft.sendCommand(ST77XX_RASET, ra, 4);
  tft.startWrite();
  tft.writeCommand(ST77XX_RAMWR);
  tft.writeColor(0, 240UL * 80);
  tft.endWrite();
}

void applyPanel() {
  uiScrollEnd();
  tft.setRotation(cfg.flip ? 0 : 2);  // Adafruit: 2 = sem espelhamento/offsets 0; 0 = 180° (offset 80 já tratado)
  uint8_t madctl = (cfg.flip ? (ST77XX_MADCTL_MX | ST77XX_MADCTL_MY) : 0) | (cfg.bgr ? 0x08 : 0);
  tft.sendCommand(ST77XX_MADCTL, &madctl, 1);
  tft.invertDisplay(cfg.invert);
  tft.fillScreen(0);
  tftClearMargin();
  tftReady = true;
  warmSent = -1;  // o gama digital vai de novo (briFade reenvia na hora; no boot, já com a tela iniciada)
  warmFlush();
  uiInvalidate();
}

static void checkDayRollover(const struct tm &t) {
  if (t.tm_yday == cfg.todayYday) return;
  // na primeira sincronização só registra o dia, sem zerar o que já foi feito
  if (cfg.todayYday >= 0) cfg.todayCount = 0;
  cfg.todayYday = t.tm_yday;
  saveSettings();
  statsRollover(t);
}

// Virada do dia e histórico pendente sem depender do mostrador: o renderClock só roda com o relógio na tela, então com o
// Pomodoro rodando, o álbum fixo (modo 1) ou o Pomodoro em pausa a virada não acontecia, o contador de hoje seguia
// somando de ontem e o foco que fechava depois da meia-noite era gravado com a contagem de ontem (e apagado depois).
// Chamado a cada 5 s no loop e antes de contar um foco (advance).
void dayRolloverTick() {
  struct tm t;
  if (!localNow(t) || !timeTrusted()) return;  // só com a hora confirmada
  checkDayRollover(t);
  statsFlush(t);
}

// "14:05" para o painel web
String hhmm(const struct tm &t) {
  int h = t.tm_hour;
  if (cfg.hour12) h = h % 12 == 0 ? 12 : h % 12;
  char buf[8];
  snprintf_P(buf, sizeof(buf), PSTR("%02d:%02d"), h, t.tm_min);
  return buf;
}

static char ipText[16];
static uint32_t ipLast;
static bool ipHave;

// O texto do IP só é refeito quando o endereço muda: WiFi.localIP().toString() fazia um malloc/free a cada
// desenho (100 ms) só para repetir a mesma string.
static const char *ipString() {
  uint32_t ip = (uint32_t)WiFi.localIP();
  if (!ipHave || ip != ipLast) {
    ipHave = true;
    ipLast = ip;
    snprintf_P(ipText, sizeof ipText, PSTR("%u.%u.%u.%u"), (unsigned)(ip & 255), (unsigned)((ip >> 8) & 255), (unsigned)((ip >> 16) & 255), (unsigned)(ip >> 24));
  }
  return ipText;
}

static uint8_t parsePcState(const char *st) {
  if (!st || !*st) return PC_NONE;
  static const char KEYS[] PROGMEM = "OK\0FOCO\0DISTR\0AFK\0MUSICA\0CALL\0IA\0FESTA\0QUENTE\0PAUSA\0ALERTA\0CHUVA\0FRIO\0AMOR\0AGUA\0BUILD\0OCULOS\0SONO\0DUVIDA\0SURPRESA\0BUSCA\0ALONGA\0PRONTO_IA\0TROFEU\0PISCADA\0TRISTE";
  PGM_P p = KEYS;
  for (uint8_t i = PC_OK; i <= PC_TRISTE; i++, p += strlen_P(p) + 1)
    if (!strcmp_P(st, p)) return i;
  if (!strcmp_P(st, PSTR("VIVO"))) return PC_OK;
  if (!strcmp_P(st, PSTR("BRONCA"))) return PC_DISTR;
  if (!strcmp_P(st, PSTR("DORMINDO"))) return PC_AFK;
  if (!strcmp_P(st, PSTR("CAFE"))) return PC_PAUSA;
  if (!strcmp_P(st, PSTR("ERRO")) || !strcmp_P(st, PSTR("BUG"))) return PC_ALERTA;
  if (!strcmp_P(st, PSTR("CARINHO"))) return PC_AMOR;
  if (!strcmp_P(st, PSTR("WATER")) || !strcmp_P(st, PSTR("HIDRATAR"))) return PC_AGUA;
  if (!strcmp_P(st, PSTR("DEPLOY")) || !strcmp_P(st, PSTR("COMPILANDO"))) return PC_BUILD;
  if (!strcmp_P(st, PSTR("COOL")) || !strcmp_P(st, PSTR("SOL")) || !strcmp_P(st, PSTR("PRO"))) return PC_OCULOS;
  if (!strcmp_P(st, PSTR("CANSADO")) || !strcmp_P(st, PSTR("BOCEJO"))) return PC_SONO;
  if (!strcmp_P(st, PSTR("WTF")) || !strcmp_P(st, PSTR("CONFUSO"))) return PC_DUVIDA;
  if (!strcmp_P(st, PSTR("WOW")) || !strcmp_P(st, PSTR("UAU"))) return PC_SURPRESA;
  if (!strcmp_P(st, PSTR("LUPA")) || !strcmp_P(st, PSTR("SEARCH"))) return PC_BUSCA;
  if (!strcmp_P(st, PSTR("POSTURA")) || !strcmp_P(st, PSTR("STRETCH"))) return PC_ALONGA;
  if (!strcmp_P(st, PSTR("DING")) || !strcmp_P(st, PSTR("RESPOSTA")) || !strcmp_P(st, PSTR("IAPRONT"))) return PC_PRONTO_IA;
  if (!strcmp_P(st, PSTR("TROPHY")) || !strcmp_P(st, PSTR("CAMPEAO"))) return PC_TROFEU;
  if (!strcmp_P(st, PSTR("WINK")) || !strcmp_P(st, PSTR("BOA")) || !strcmp_P(st, PSTR("JOINHA"))) return PC_PISCADA;
  if (!strcmp_P(st, PSTR("POXA")) || !strcmp_P(st, PSTR("SAD"))) return PC_TRISTE;
  return PC_NONE;
}

static uint8_t parsePcPct(const char *v) {
  if (!v || !*v) return 0;  // 0 = ausente
  unsigned pct = 0;
  for (const char *p = v; *p; p++) {
    if (*p < '0' || *p > '9') return 0;
    pct = pct * 10u + (unsigned)(*p - '0');
    if (pct > 100u) return 0;
  }
  return (uint8_t)(pct + 1u);
}

static UiState makeState() {
  UiState s;
  memset(&s, 0, sizeof s);
  s.timeOk = localNow(s.now);
  s.hour12 = cfg.hour12;
  s.phase = phase;
  s.running = running;
  s.remainingMs = remainingMs;
  s.totalMs = totalMs;
  s.cycleDone = cycleDone;
  s.longEvery = cfg.longEvery;
  s.sessionFoci = sessionFoci;
  s.sessionCycles = cfg.cycles;
  s.today = cfg.todayCount;
  s.dailyGoal = cfg.dailyGoal;
  s.activity = cfg.activity;
  s.streak = statsStreak;
  s.best = statsBest;
  s.weatherOn = cfg.weatherOn && cfg.city[0];
  s.wx = {wx.ok, wx.t, wx.tmin, wx.tmax, wx.hum, wx.code, wx.day, wx.version, wx.nd, {}, (uint8_t)(cfg.rainAlert ? wx.rainIn : 0), wxBack.fails >= 3};
  memcpy(s.wx.d, wx.d, sizeof wx.d);
  s.fahr = cfg.fahr;
  if (s.fahr) {  // °F só na tela: o clima segue guardado em °C
    auto f = [](float c) { return c * 9 / 5 + 32; };
    s.wx.t = f(s.wx.t);
    s.wx.tmin = f(s.wx.tmin);
    s.wx.tmax = f(s.wx.tmax);
    for (UiDay &d : s.wx.d) {
      d.tmin = (int8_t)constrain(lroundf(f(d.tmin)), -99, 127);
      d.tmax = (int8_t)constrain(lroundf(f(d.tmax)), -99, 127);
    }
  }
  s.city = cfg.city;
  s.utcOff = localOffset();
  s.lat10 = (int16_t)lroundf(cfg.lat * 10);
  s.lon10 = (int16_t)lroundf(cfg.lon * 10);
  s.hasLoc = cfg.city[0];
  s.theme = previewActive() ? previewTheme : cfg.theme;
  s.accent = clockColor();
  s.ip = ipString();
  s.ms = millis();
  s.dark = screenDark();
  appDataExpire(s.ms);  // dados de fora: o campo vencido é descartado já, senão a aritmética com sinal o reviveria após 24,8 dias
  s.pcMood = parsePcState(appDataGet("pc_st", s.ms));
  s.pcHint = s.pcMood != PC_NONE ? appDataGet("pc_tit", s.ms) : nullptr;
  s.pcProg = s.pcMood != PC_NONE ? parsePcPct(appDataGet("pc_pct", s.ms)) : 0;
  s.nightMode = (cfg.nightOn && s.timeOk) ? (isNightTime(s.now) ? 2 : 1) : 0;
  s.celebrate = alertUntil != 0;  // fase acabou de terminar: animação de fim no Pomodoro
  return s;
}

// Tempo da última troca de tela inteira (o primeiro desenho depois de uiInvalidate ou de mudar de tela),
// para comparar 40 e 80 MHz no relógio de verdade; aparece em diag.draw.
uint16_t fullDrawMs = 0;

struct DrawProbe {
  uint32_t n0 = uiEnters, t0 = millis();
  ~DrawProbe() {
    if (uiEnters != n0) fullDrawMs = min<uint32_t>(millis() - t0, 65535);
  }
};

static void renderClock() {
  packEnsureLoaded();  // o álbum ou o OTA podem ter tirado o pacote da RAM (modulos/album.cpp)
  DrawProbe probe;
  UiState s = makeState();
  if (!s.timeOk) {  // sem hora ainda: nunca parece travado
    syncHintOn = true;
    uiRenderClock(s);
    uiSyncHint(s.ms);
    return;
  }
  if (syncHintOn) {  // a hora chegou: apaga o indicador redesenhando o mostrador
    syncHintOn = false;
    uiInvalidate();
  }
  if (s.timeOk && timeTrusted()) {  // virada do dia e histórico só com a hora confirmada
    checkDayRollover(s.now);
    statsFlush(s.now);
    s.today = cfg.todayCount;
  }
  // "não animar": tela apagada (brilho 0, ninguém vê) ou a chave Animação desligada no painel. Os ícones do clima
  // param de redesenhar e de pedir memória; num desenho completo saem no quadro fixo
  uiAnimPaused = screenDark() || cfg.animOff;
  uiFocusHide = cfg.focusHide;  // chave "Focos do dia nos mostradores" desligada: umidade no lugar dos focos
  uiRenderClock(s);
}

// Quanto a tela leva para desenhar o Pomodoro inteiro ao entrar (anel e números): o painel segura o tempo
// inicial por esse tanto, para os números dos dois começarem a descer juntos (ver "pdraw" em /api/state).
static bool pomoShown = false;

uint16_t pomoDrawMs = 0;

static void renderPomodoro() {
  DrawProbe probe;
  uint32_t t0 = millis();
  uint16_t seq = phaseSeq;  // a fase que este desenho mostra (o comando pode chegar durante o desenho)
  uiRenderPomodoro(makeState());
  shownSeq = seq;
  if (!pomoShown) {
    pomoShown = true;
    pomoDrawMs = millis() - t0;
  }
}

static void renderNotify() { uiRenderNotify(makeState(), notifyMessage()); }

static void renderAlert() {
  // pisca a tela alternando a inversão de cores
  bool flash = (millis() / 250) % 2 == 0;
  tft.invertDisplay(flash ? !cfg.invert : cfg.invert);
}

void message(const char *a, const char *b, const char *c, const char *d) { uiMessage(a, b, c, d); }

// Barra da tela de início: done = etapas concluídas (0 Wi-Fi, 1 hora, 2 pronto); anima a cada ~60 ms
void bootAnim(uint8_t done) {
  static uint32_t last = 0;
  uint32_t now = millis();
  if (now - last < 60) return;
  last = now;
  uiBootProgress(now, done);
}

uint32_t colorTestUntil = 0;

// ---------- setup / loop ----------
// Depois de conectar, a tela de início fica uns segundos com o endereço do painel; o loop segue normal (painel,
// SNTP, clima) em vez de travar num delay. Ela sai antes se alguém usar o relógio.
uint32_t bootHoldUntil = 0;

static bool bootTitleTime = false;  // o título já diz "Conectado" (a hora chegou)

static void bootConnectedScreen() {
  String addr = String(lanName[0] ? lanName : netName) + ".local";
  bootTitleTime = timeValid();
  message(bootTitleTime ? tr("Conectado", "Connected", "Conectado") : tr("Acertando a hora", "Setting the time", "Ajustando la hora"),
          addr.c_str(), WiFi.localIP().toString().c_str());
}

void setup() {
  snprintf(netName, sizeof netName, HOSTNAME "-%04x", (unsigned)(ESP.getChipId() & 0xFFFF));
  pinMode(PIN_BL, OUTPUT);
  sigmaDeltaEnable();  // backlight: sigma-delta em hardware (modulos/backlight.cpp), pronto antes do updateBrightness
  sigmaDeltaSetPrescaler(BL_SD_PRESCALER);
  loadSettings();
  BootCount bc;
  EEPROM.get(BOOT_OFF, bc);
  uint8_t boots = bc.magic == BOOT_MAGIC ? bc.n : 0;
  crashLoad();
  rtcTimeRestore();  // reinício por software: a hora de antes já vale (sem confirmar) enquanto o Wi-Fi conecta
  sessionRtcLoad();  // e a sessão do Pomodoro que estava em andamento (não depois da tomada)
  recoveryMode = boots + 1 >= 3;
  setBootCount(recoveryMode ? 0 : boots + 1);  // a recuperação vale uma vez; o próximo reinício é normal
  wakeUntil = (millis() + 30000) | 1;  // boot (inclusive depois de OTA) aparece mesmo com o brilho noturno em 0
  updateBrightness(true);

  tft.init(240, 240, SPI_MODE3);
  tft.setSPISpeed(40000000);  // 80 MHz passa do limite do ST7789: a imagem vira lixo
  applyPanelGamma();
  applyVcom(cfg.vcom);
  uiBegin(&tft);
  uiSetLang(cfg.lang);
  // entre os quadros de animação (virada do Flip): cede tempo ao Wi-Fi e dá ritmo à virada
  uiFrameHook = [] { yield(); };  // a animação é guiada pelo relógio: só cede tempo ao Wi-Fi
  uiLcdViewHook = setLcdView;
  uiMillis = [] { return (uint32_t)millis(); };
  // linhas de pixels pelo caminho rápido do ST7789 (drawRGBBitmap não é virtual no Adafruit_GFX)
  uiBlit = tftBitmap;
  uiScrollHw = tftScroll;
  applyPanel();
  // A tela de início aparece já: montar a memória de arquivos, o histórico, o mostrador e a lista de fotos leva
  // alguns segundos, e com a tela preta parecia travado.
  message("SmallTV Pomodoro", tr("Iniciando", "Starting", "Iniciando"), "v" FW_VERSION);
  bootScreenMs = millis() | 1;
  uiBootProgress(millis(), 0);

  fsMount();
  statsLoad();
  if (fsOk) {
    File rf = LittleFS.open("/rotation.txt", "r");
    if (rf) {
      rf.setTimeout(0);  // readString termina no EOF do File sem acrescentar 1 s ao boot
      rotList = rf.readString();
      rf.close();
    }
    rotTimesLoad();
  }
  hooksLoad();
  if (recoveryMode) {  // sem pacotes, álbum nem clima: só o necessário para consertar
    phase = IDLE;  // e sem a sessão restaurada: se as quedas vinham dela, o laço acaba aqui
    running = false;
    sessionRtcClear();
    startRecovery();
    return;
  }
  diagFlashBoot();  // boot normal: uma leitura só, fora da recuperação, do loop e do caminho de atualização
  uiDrawImage = drawJpgAt;
  uiLiveImageVer = liveImageVersion;
  if (cfg.theme == THEME_PACK) restoreActivePack();  // pacote ausente/inválido: volta ao Matriz
  rebuildAlbum();

  uiMessageLine(tr("Conectando Wi-Fi", "Connecting Wi-Fi", "Conectando Wi-Fi"));

  // Usa a rede salva no ESP8266 (inclusive a que o firmware original já tinha configurado).
  wifiGuardBegin();
  timeGuardBegin();
  if (!connectStored(30000)) {
    startPortal();
    return;
  }
  bootWifiMs = millis() | 1;
  applyTimezone();  // o SNTP já pergunta a hora enquanto o resto sobe
  ntpAskAt = millis();
  setupWeb();
  alexaBegin();
  mdnsStart();
  bootConnectedScreen();
  bootHoldUntil = (millis() + 3000) | 1;  // o endereço fica na tela por 3 s, mas o resto já roda (ver loop)
}

static uint32_t lastRender = 0, lastBriCheck = 0;

void loop() {
  tcpTwPurge();  // antes de tudo e em todos os modos: ver modulos/web_portal.cpp
  diagLoop();
  if (bootCount && millis() > 30000) setBootCount(0);  // ficou ligado: não foi uma inicialização curta
  if (recoveryMode) {
    server.handleClient();
    if (!otaHold()) setupQrScreen(true);
    return;
  }
  if (portalMode) {
    if (dns) dns->processNextRequest();
    server.handleClient();
    if (!otaHold()) setupQrScreen(false);
    portalRetryLoop();  // tenta a rede salva em segundo plano, só com o AP vazio (não reinicia mais a cada 5 min)
    return;
  }
  server.handleClient();
  mdnsLoop();
  statsFlush();
  settingsFlush(false);
  wifiGuardLoop();
  alexaLoop();
  tickPomodoro();
  sessionRtcSave(false);
  weatherLoop();
  rotLoop();
  hookLoop();
  notifyTick(millis());  // vence ou sai se outra tela tomou o lugar

  uint32_t now = millis();
  if (warmPreviewUntil && (int32_t)(now - warmPreviewUntil) >= 0) {  // fim da prévia: volta ao que vale agora
    warmPreviewUntil = 0;
    if (warmConj) warmSent = -1;
    warmConj = false;
    updateBrightness();
  }
  if (wakeUntil && !wakeAtivo(wakeUntil, now)) {  // acabou o tempo da tela acesa à força: volta a apagar (se for o caso)
    wakeUntil = 0;
    updateBrightness();
  }
  if (now - lastBriCheck > 5000) {
    lastBriCheck = now;
    updateBrightness();
    timeGuard.tick(time(nullptr), now);
    dayRolloverTick();
    rtcTimeSave();
  }
  briFade();
  // O SNTP não respondeu: pergunta de novo (com outro servidor na frente) em vez de esperar o lwIP, que leva ~15 s
  if (ntpAskAt && !bootNtpMs && ntpTries < 4 && now - ntpAskAt > 6000 && WiFi.status() == WL_CONNECTED) {
    ntpAskAt = now;
    applyTimezone(++ntpTries);
  }

  if (bootHoldUntil) {
    if ((int32_t)(now - bootHoldUntil) < 0 && phase == IDLE && !previewActive() && !vcomTestUntil && !colorTestRequested) {
      if (timeValid() && !bootTitleTime) bootConnectedScreen();
      bootAnim(timeValid() ? 2 : 1);
      return;
    }
    bootHoldUntil = 0;
    uiInvalidate();
    viewUntil = 0;
  }

  if (vcomTestUntil) {
    if ((int32_t)(now - vcomTestUntil) < 0) {
      if (vcomDraw) {
        if (inAlbum) stopAlbum();
        uiVcomTest(vcomTest, vcomDraw == 2);
        vcomDraw = 0;
      }
      return;
    }
    vcomTestUntil = 0;  // fim do teste: volta ao valor salvo e ao mostrador
    applyVcom(cfg.vcom);
    uiInvalidate();
    viewUntil = 0;
  }

  if (colorTestRequested) {
    colorTestRequested = false;
    if (inAlbum) stopAlbum();
    uiColorTest();
    colorTestUntil = now + 10000;
  }
  if (otaHold()) return;  // "Não atualizou" fica 10 s na tela antes do mostrador voltar
  if (colorTestUntil) {
    if ((int32_t)(now - colorTestUntil) < 0) return;
    colorTestUntil = 0;
    uiInvalidate();
    viewUntil = 0;
  }

  if (previewUntil && !previewActive()) {  // fim da prévia: volta ao mostrador salvo
    previewUntil = 0;
    viewUntil = 0;
    if (previewTheme == THEME_PACK) restoreActivePack();
  }
  if (previewActive()) {
    if (inAlbum) stopAlbum();
  } else if (notifyActive(now)) {
    if (inAlbum) stopAlbum();
  } else if (phase == IDLE) {
    scheduleView();
    albumLoop();  // quadros de GIF precisam rodar fora do limite de 100 ms
  } else if (inAlbum) {
    stopAlbum();
    viewUntil = 0;
  }

  uint8_t activeTheme = previewActive() ? previewTheme : cfg.theme;
  uint32_t renderMs = (!inAlbum && activeTheme == THEME_TOMATINHO) ? 50 : 100;
  if (now - lastRender < renderMs) return;
  lastRender = now;

  if (alertUntil) {
    if ((int32_t)(now - alertUntil) < 0) renderAlert();
    else { alertUntil = 0; tft.invertDisplay(cfg.invert); }  // volta ao ajuste do painel
  }
  if (notifyActive(now)) {
    pomoShown = false;
    renderNotify();
  } else if (phase != IDLE) renderPomodoro();
  else {
    pomoShown = false;  // na próxima entrada a tela do Pomodoro é desenhada inteira de novo
    if (!inAlbum) renderClock();
    else albumClockTick();
  }
}

// Sem as tabelas de unwind: o core chama __register_frame_info no início (core_esp8266_main.cpp), o que liga o
// unwind-dw2-fde da libgcc (−4.288 B de .bin). O firmware compila sem exceções C++ (padrão do core), então nada
// desenrola a pilha e o registro não serve para nada. Se algum dia as exceções forem ligadas (-fexceptions), este stub
// tem de sair, e o #error abaixo avisa. Fica só aqui, nunca num arquivo que o sim/build.sh compile: no PC tomaria o
// lugar do registro da libgcc.
#ifdef __EXCEPTIONS
#error "exceções ligadas: tire o stub de __register_frame_info deste arquivo"
#endif
extern "C" void __register_frame_info(const void *, void *) {}

// Sem o PWM/waveform do core: o backlight é sigma-delta em hardware (app.h) e nada chama analogWrite, tone nem
// startWaveform. Só o digitalWrite do core ainda chama stopWaveform e _stopPWM, o que ligaria o
// core_esp8266_waveform_pwm (−480 B de .bin, −588 B de RAM fixa). Sem PWM nem tom ligados, os dois não têm o que
// parar. Se algo passar a chamar analogWrite/tone/startWaveform, o link falha por símbolo duplicado (nunca em
// silêncio): aí estes dois stubs saem. Troca de core: os dois substituem internos do 3.1.2, então o #error abaixo pede
// para rever os stubs (nomes e assinaturas) antes de subir a versão do core.
#ifndef ARDUINO_ESP8266_RELEASE_3_1_2
#error "core diferente do 3.1.2: revise os stubs de stopWaveform e _stopPWM (core_esp8266_waveform_pwm.cpp) e tire-os se o core novo já não os chama"
#endif
extern "C" IRAM_ATTR int stopWaveform(uint8_t) { return 0; }
extern "C" IRAM_ATTR bool _stopPWM(uint8_t) { return false; }
