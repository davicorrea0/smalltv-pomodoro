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
#include "modulos/web_auth.cpp"
#include "modulos/web_uploads.cpp"
#include "modulos/wifi_manager.cpp"
#include "modulos/web_portal.cpp"

// Diagnóstico de fonte/cabo USB ruim: opt-in (-DSMALLTV_ADC_VCC) até confirmar na placa física
// que o pino ADC (TOUT) do SmallTV Ultra está flutuante.
#ifdef SMALLTV_ADC_VCC
ADC_MODE(ADC_VCC);
uint16_t bootVccMv = 0;
#endif

// ---------- energia dinâmica da CPU (80 <-> 160 MHz) ----------
// Sobrescreve o hook fraco do core 3.1.2 para que o loop não force 160 MHz em toda volta.
extern "C" void preloop_update_frequency() {}

static uint8_t curCpuMhz = 0;
static uint32_t cpuBoostUntil = 0;
static bool cpuBoostOn = false;

static void setCpuFreq(uint8_t mhz) {
  if (mhz == curCpuMhz) return;
  if (system_update_cpu_freq(mhz)) curCpuMhz = mhz;
}

void cpuBoost(uint32_t holdMs) {
  setCpuFreq(160);
  uint32_t until = millis() + holdMs;
  if (!cpuBoostOn || (int32_t)(until - cpuBoostUntil) > 0) cpuBoostUntil = until;
  cpuBoostOn = true;
}

// ---------- taxa de atualização adaptativa (FRCTRL2 0xC6) e anti-retenção ----------
static constexpr uint8_t FR_FAST = 0x09;  // ~75 Hz: GIF / Q565 anim / rolagem por hardware
static constexpr uint8_t FR_NORM = 0x0F;  // 60 Hz: boot, teste VCOM e cores
static constexpr uint8_t FR_CALM = 0x17;  // ~48 Hz: relógio estático / foto parada
static uint8_t curFr = FR_NORM;
static bool tftAsleep = false;
static uint32_t tftSleepAt = 0;
static uint32_t darkWashStart = 0, lastWashAt = 0, lastWashStep = 0;
static bool darkWashInv = false;
static uint8_t burnShift = 0;
static uint32_t burnShiftAt = 0;

static void setRefresh(uint8_t fr) {
  if (!tftReady || tftAsleep || fr == curFr) return;
  curFr = fr;
  tft.sendCommand(0xC6, &fr, 1);
}

static void tftScroll(int16_t rows, int16_t offset);

static void tftSetShift(uint8_t px) {
  if (px == burnShift) return;
  burnShift = px;
  if (!uiScrollActive()) tftScroll(px ? 320 : 0, px);
}

void tftWake() {
  if (darkWashStart) {
    darkWashStart = 0;
    darkWashInv = false;
    tft.invertDisplay(cfg.invert);
  }
  if (!tftAsleep || !tftReady) return;
  uint32_t el = millis() - tftSleepAt;
  if (el < 120) delay(120 - el);  // ST7789V: mínimo de 120 ms após SLPIN antes de SLPOUT
  tft.sendCommand(ST77XX_SLPOUT);
  delay(10);
  tft.sendCommand(ST77XX_DISPON);
  tftAsleep = false;
  tftSleepAt = millis();
  curFr = 0xFF;
  burnShift = 0;
  warmSent = -1;
  warmFlush();
  uiInvalidate();
  viewUntil = 0;
}

static void tftSleepSync() {
  if (!backlightOff()) {
    tftWake();
    return;
  }
  if (!tftReady || tftAsleep || vcomTestUntil || colorTestUntil) return;
  if (inAlbum) stopAlbum();
  uint32_t now = millis();
  // "Lavagem" silenciosa anti-retenção (1,6 s com backlight já apagado), no máx. 1x por hora.
  if (!darkWashStart && (!lastWashAt || (uint32_t)(now - lastWashAt) >= 3600000UL)) {
    tftSetShift(0);
    darkWashStart = now | 1;
    lastWashStep = now;
    darkWashInv = false;
  }
  if (darkWashStart) {
    if ((uint32_t)(now - darkWashStart) < 1600UL) {
      if ((uint32_t)(now - lastWashStep) >= 100UL) {
        lastWashStep = now;
        darkWashInv = !darkWashInv;
        tft.invertDisplay(darkWashInv);
      }
      return;
    }
    darkWashStart = 0;
    darkWashInv = false;
    tft.invertDisplay(cfg.invert);
    lastWashAt = now | 1;
  }
  if ((uint32_t)(now - tftSleepAt) < 120) return;  // mínimo entre SLPOUT e SLPIN
  tftSetShift(0);
  tft.sendCommand(ST77XX_DISPOFF);
  tft.sendCommand(ST77XX_SLPIN);
  tftAsleep = true;
  tftSleepAt = now;
}

Adafruit_ST7789 tft(-1, PIN_DC, PIN_RST);

// FIFO assíncrona de 64 bytes (SPI1W0..15): empacota/faz swap dos próximos 32 pixels enquanto o hardware
// transmite os 64 bytes anteriores a 40 MHz (~12,8 us = ~2.048 ciclos de CPU a 160 MHz). Aceita px alinhado em 2 ou 4 B.
static void spiWritePixelsFast(const uint16_t *px, int n, bool swapLe) {
  if (n <= 0) return;
  uint32_t lastBits = 0;
  uint32_t blk[16];
  const uint32_t u1Mask = ~(((uint32_t)SPIMMOSI << SPILMOSI) | ((uint32_t)SPIMMISO << SPILMISO));
  while (n > 0) {
    int chunk = n > 32 ? 32 : n;
    int words = (chunk + 1) >> 1;
    if (!((uintptr_t)px & 3)) {
      const uint32_t *src = (const uint32_t *)px;
      int pairs = chunk >> 1;
      if (swapLe) {
        for (int i = 0; i < pairs; i++) {
          uint32_t v = src[i];
          blk[i] = ((v & 0x00FF00FFu) << 8) | ((v & 0xFF00FF00u) >> 8);
        }
      } else {
        for (int i = 0; i < pairs; i++) blk[i] = src[i];
      }
      if (chunk & 1) {
        uint16_t p0 = px[chunk - 1];
        if (swapLe) p0 = __builtin_bswap16(p0);
        blk[pairs] = p0;
      }
    } else {
      for (int i = 0; i < words; i++) {
        uint16_t p0 = px[i * 2];
        if (swapLe) p0 = __builtin_bswap16(p0);
        uint32_t w = p0;
        if (i * 2 + 1 < chunk) {
          uint16_t p1 = px[i * 2 + 1];
          if (swapLe) p1 = __builtin_bswap16(p1);
          w |= (uint32_t)p1 << 16;
        }
        blk[i] = w;
      }
    }
    uint32_t bits = (uint32_t)chunk * 16u;
    while (SPI1CMD & SPIBUSY) {}
    if (bits != lastBits) {
      SPI1U1 = (SPI1U1 & u1Mask) | (((bits - 1u) << SPILMOSI) | ((bits - 1u) << SPILMISO));
      lastBits = bits;
    }
    volatile uint32_t *fifo = &SPI1W0;
    for (int i = 0; i < words; i++) fifo[i] = blk[i];
    __sync_synchronize();
    SPI1CMD |= SPIBUSY;
    px += chunk;
    n -= chunk;
  }
  while (SPI1CMD & SPIBUSY) {}
}

void tftPixels(uint16_t *px, int n) { spiWritePixelsFast(px, n, true); }

// drawRGBBitmap com o recorte da tela feito antes, para cada linha passar por tftPixels
void tftBitmap(int16_t x, int16_t y, uint16_t *px, int16_t w, int16_t h) {
  int x0 = max<int>(x, 0), y0 = max<int>(y, 0), x1 = min<int>(x + w, tft.width()), y1 = min<int>(y + h, tft.height());
  if (x1 <= x0 || y1 <= y0) return;
  tft.startWrite();
  tft.setAddrWindow(x0, y0, x1 - x0, y1 - y0);
  for (int r = y0; r < y1; r++) spiWritePixelsFast(px + (r - y) * w + (x0 - x), x1 - x0, true);
  tft.endWrite();
}

// Versão para pixels já em Big-Endian (ST7789 nativo): evita os dois swapBytes() da Adafruit_SPITFT em fotos/GIFs.
void tftPixelsBE(uint16_t *px, int n) { spiWritePixelsFast(px, n, false); }

void tftBitmapBE(int16_t x, int16_t y, uint16_t *px, int16_t w, int16_t h) {
  int x0 = max<int>(x, 0), y0 = max<int>(y, 0), x1 = min<int>(x + w, tft.width()), y1 = min<int>(y + h, tft.height());
  if (x1 <= x0 || y1 <= y0) return;
  tft.startWrite();
  tft.setAddrWindow(x0, y0, x1 - x0, y1 - y0);
  for (int r = y0; r < y1; r++) spiWritePixelsFast(px + (r - y) * w + (x0 - x), x1 - x0, false);
  tft.endWrite();
}

// Para buffers descartáveis (uiOffscreen): envia diretamente em BE pela FIFO sem swap de ida e volta.
void tftBitmapSwapOnce(int16_t x, int16_t y, uint16_t *px, int16_t w, int16_t h) {
  int x0 = max<int>(x, 0), y0 = max<int>(y, 0), x1 = min<int>(x + w, tft.width()), y1 = min<int>(y + h, tft.height());
  if (x1 <= x0 || y1 <= y0) return;
  tft.startWrite();
  tft.setAddrWindow(x0, y0, x1 - x0, y1 - y0);
  for (int r = y0; r < y1; r++) spiWritePixelsFast(px + (r - y) * w + (x0 - x), x1 - x0, true);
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
  curFr = FR_NORM;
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
  if (uiScrollActive()) {
    burnShift = 0;
    setRefresh(FR_FAST);
  }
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
  tftWake();
  uiScrollEnd();
  burnShift = 0;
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
  static bool daySynced = false;
  if (!daySynced) {
    daySynced = true;
    int16_t sc = statsCountForDay(t);
    if (sc >= 0) {
      cfg.todayCount = t.tm_yday == cfg.todayYday ? max<uint16_t>(cfg.todayCount, (uint16_t)sc) : (uint16_t)sc;
      cfg.todayYday = t.tm_yday;
      return;
    }
  }
  if (t.tm_yday == cfg.todayYday) return;
  // na primeira sincronização só registra o dia, sem zerar o que já foi feito
  if (cfg.todayYday >= 0) cfg.todayCount = 0;
  cfg.todayYday = t.tm_yday;
  if (!fsOk) saveSettings();  // com LittleFS, /stats.bin guarda o dia com wear-leveling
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
  s.wx = {wx.ok, wx.t, wx.tmin, wx.tmax, wx.hum, wx.code, wx.day, wx.version, wx.nd, {}, (uint8_t)(cfg.rainAlert ? wx.rainIn : 0), wxBack.fails >= 3, wx.press};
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
  s.celebrate = alertUntil != 0;  // fase acabou de terminar: animação de fim no Pomodoro
  return s;
}

// Tempo da última troca de tela inteira (o primeiro desenho depois de uiInvalidate ou de mudar de tela),
// para comparar 40 e 80 MHz no relógio de verdade; aparece em diag.draw.
uint16_t fullDrawMs = 0;

struct DrawProbe {
  uint32_t n0 = uiEnters, t0 = millis();
  DrawProbe() {
    if (uiNeedsFull()) cpuBoost(1500);
  }
  ~DrawProbe() {
    if (uiEnters != n0) {
      fullDrawMs = min<uint32_t>(millis() - t0, 65535);
      cpuBoost(1500);
    }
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

static void renderNotify() {
  uiRenderNotify(makeState(), notifyMessage());
}

static void renderAlert() {
  // pisca a tela alternando a inversão de cores
  bool flash = (millis() / 250) % 2 == 0;
  tft.invertDisplay(flash ? !cfg.invert : cfg.invert);
}

void message(const char *a, const char *b, const char *c, const char *d) { tftWake(); uiMessage(a, b, c, d); }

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
  char addr[24];
  snprintf_P(addr, sizeof addr, PSTR("%s.local"), lanName[0] ? lanName : netName);
  bootTitleTime = timeValid();
  message(bootTitleTime ? tr("Conectado", "Connected", "Conectado") : tr("Acertando a hora", "Setting the time", "Ajustando la hora"),
          addr, ipString());
}

void setup() {
  setCpuFreq(160);
#ifdef SMALLTV_ADC_VCC
  bootVccMv = ESP.getVcc();
#endif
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
  const rst_info *ri = ESP.getResetInfoPtr();
  bool cleanSoft = ri && ri->reason == REASON_SOFT_RESTART && !crashBoot && boots == 0;
  recoveryMode = !cleanSoft && (boots + 1 >= 3);
  if (!cleanSoft) setBootCount(recoveryMode ? 0 : boots + 1);  // reinício limpo por software poupa 2 apagamentos de 4 KB na EEPROM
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
  uiBlitSwap = tftBitmapSwapOnce;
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
  // pacote de idioma (idioma 6): só depois do fsMount, nunca na recuperação nem no início que veio de uma queda
  // (se o pacote derruba o relógio, o próximo início fica em inglês e o painel continua acessível)
  if (cfg.lang == LANG_PACK && fsOk && !crashBoot && langPackOpen()) uiSetLang(cfg.lang);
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
    webLoop();
    if (!otaHold()) setupQrScreen(true);
    return;
  }
  if (portalMode) {
    if (dns) dns->processNextRequest();
    webLoop();
    if (!otaHold()) setupQrScreen(false);
    portalRetryLoop();  // tenta a rede salva em segundo plano, só com o AP vazio (não reinicia mais a cada 5 min)
    return;
  }
  webLoop();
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
  if (cpuBoostOn && (int32_t)(now - cpuBoostUntil) >= 0) cpuBoostOn = false;
  // Alerta periférico via sigma-delta no backlight (0% CPU): fim de fase (1) ou pausado (2).
  uint8_t blMode = 0;
  if (!cfg.briAlertOff) {
    if (alertUntil && (int32_t)(now - alertUntil) < 0) blMode = 1;
    else if (phase != IDLE && !running && !tftAsleep && !screenDark()) blMode = 2;
  }
  briAlertTick(now, blMode);
  tftSleepSync();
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

  if (tftAsleep) { setCpuFreq(cpuBoostOn ? 160 : 80); return; }  // display dormindo (SLPIN): zero tráfego SPI e 80 MHz

  // Anti-retenção ativa (pixel-shift 0 <-> 1 px via VSCSAD a cada 10 min em mostrador parado).
  bool shiftOk = telaLivre() && !lcdViewActive && !inAlbum && !uiScrollActive() && !notifyActive(now);
  if (!shiftOk) {
    tftSetShift(0);
    burnShiftAt = now;
  } else if (!burnShiftAt) {
    burnShiftAt = now | 1;
  } else if ((uint32_t)(now - burnShiftAt) >= 600000UL) {
    burnShiftAt = now | 1;
    tftSetShift(burnShift ? 0 : 1);
  }

  // Frequência dinâmica da CPU e refresh adaptativo do ST7789V.
  bool needFast = cpuBoostOn || recoveryMode || portalMode || bootHoldUntil || vcomTestUntil || colorTestUntil ||
                  previewActive() || alertUntil || (inAlbum && (gif != nullptr || qoiAnim)) || (phase != IDLE && running) ||
                  uiScrollActive() || uiNeedsFull() || (!inAlbum && phase == IDLE && cfg.theme == THEME_PACK);
  setCpuFreq(needFast ? 160 : 80);
  uint8_t wantFr = (vcomTestUntil || colorTestUntil || bootHoldUntil) ? FR_NORM
                   : ((inAlbum && (gif || qoiAnim)) || uiScrollActive()) ? FR_FAST : FR_CALM;
  setRefresh(wantFr);

  if (now - lastRender < 100) return;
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

// Mesmo com -DNO_GLOBAL_TWOWIRE, a Adafruit BusIO inclui <Wire.h> e o arduino-cli passa Wire.cpp.o no link; antes do
// --gc-sections, as referências de TwoWire puxavam core_esp8266_si2c.cpp.o do core.a, cujo construtor global prendia
// static Twi twi (172 B de .bss + 112 B de flash). Estes stubs evitam puxar o si2c; o --gc-sections descarta Wire.cpp.o
// e os próprios stubs. Se algum dia o I2C for usado, tire -DNO_GLOBAL_TWOWIRE do compilar.sh.
#ifdef NO_GLOBAL_TWOWIRE
extern "C" {
void twi_init(unsigned char, unsigned char) {}
void twi_setAddress(uint8_t) {}
void twi_setClock(unsigned int) {}
void twi_setClockStretchLimit(uint32_t) {}
uint8_t twi_writeTo(unsigned char, unsigned char *, unsigned int, unsigned char) { return 4; }
uint8_t twi_readFrom(unsigned char, unsigned char *, unsigned int, unsigned char) { return 0; }
uint8_t twi_status() { return 0; }
uint8_t twi_transmit(const uint8_t *, uint8_t) { return 4; }
void twi_attachSlaveRxEvent(void (*)(uint8_t *, size_t)) {}
void twi_attachSlaveTxEvent(void (*)(void)) {}
void twi_enableSlaveMode(void) {}
}
#endif
