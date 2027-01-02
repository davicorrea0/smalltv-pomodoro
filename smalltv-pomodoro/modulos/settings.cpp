// Ajustes na EEPROM, registro da última queda, contador de inicializações e reinício seguro.
#include "../app.h"

Settings cfg;

void defaultSettings() {
  static const Settings DEFAULT_CFG PROGMEM = {
      SETTINGS_MAGIC, 25, 5, 15, 4, 80, 0, 0, "<-03>3", "", 0, -1,
      THEME_MATRIX, 0, 10, 0, 22, 7, 15, 1, 242, 242, 242, 0, 0, "", 0, 1, 0, 8, ACT_READ, "", /*lang*/ 1, 0, 0, 1, "", UI_VCOM_DEFAULT, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, /*albumShuffle*/ 0, /*animOff*/ 0, /*focusHide*/ 0, /*nightOffOn*/ 0, /*nightOffStart*/ 23};
  uint8_t *d = (uint8_t *)&cfg;
  for (size_t i = 0; i < sizeof cfg; i++) d[i] = pgm_read_byte((const uint8_t *)&DEFAULT_CFG + i);
}

uint8_t bootCount = 0;

bool recoveryMode = false;

FsMark fsMark;

CrashRec crashRec;  // magic != CRASH_MAGIC: nenhuma queda guardada

uint32_t crashMins;
bool crashBoot = false;

extern "C" {
extern void *umm_last_fail_alloc_addr;  // core 3.1.2 (heap.cpp): chamador e tamanho da última alocação recusada
extern int umm_last_fail_alloc_size;
}

// Roda no travamento (o core chama antes de reiniciar), com o sistema quebrado: só variáveis globais e escrita na RTC,
// nada de String, malloc ou printf. Guarda há quanto tempo estava ligado e, no bloco CRSX, o motivo que o core passou
// (2 exceção, 3 watchdog, 253 pilha estourada, 254 abort/panic/new sem memória) e a última alocação recusada.
extern "C" void custom_crash_callback(struct rst_info *ri, uint32_t, uint32_t) {
  uint32_t v[2] = {CRASH_RTC_TAG, millis() / 1000};
  ESP.rtcUserMemoryWrite(RTC_CRASH_BLOCK, v, sizeof v);
  CrashRtcX x = {CRASHX_RTC_TAG, ri ? ri->reason : 0, (uint32_t)(uintptr_t)umm_last_fail_alloc_addr,
                 (uint32_t)umm_last_fail_alloc_size};
  ESP.rtcUserMemoryWrite(RTC_CRASHX_BLOCK, (uint32_t *)&x, sizeof x);
}

void crashLoad() {
  EEPROM.get(CRASH_OFF, crashRec);
  if (crashRec.magic != CRASH_MAGIC) crashRec.magic = 0;
  const rst_info *r = ESP.getResetInfoPtr();
  uint32_t v[3] = {0, 0, 0};  // marca, segundos ligado, mínimos
  CrashRtcX x = {};
  ESP.rtcUserMemoryRead(RTC_CRASHX_BLOCK, (uint32_t *)&x, sizeof x);
  uint8_t why = r ? crashReason(r->reason, x) : 0;
  if (why) {
    crashBoot = true;
    ESP.rtcUserMemoryRead(RTC_CRASH_BLOCK, v, sizeof v);
    bool tagged = v[0] == CRASH_RTC_TAG;
    crashMins = tagged ? v[2] : 0;
    uint8_t n = crashRec.magic ? crashRec.n : 0;
    // abort/pilha (motivo >= 253): o epc e o va do rst_info são de um reinício por software e não dizem nada;
    // no lugar vão o chamador e o tamanho da última alocação recusada (0 = nenhuma desde que ligou)
    bool ab = why >= CRASH_STACK_SMASH;
    crashRec = {CRASH_MAGIC, (uint8_t)(n < 255 ? n + 1 : n), why, ab ? (uint8_t)0 : (uint8_t)r->exccause, 0,
                ab ? x.failAddr : r->epc1, ab ? x.failSize : r->excvaddr, tagged ? v[1] : 0, {}};
    strlcpy(crashRec.ver, FW_VERSION, sizeof crashRec.ver);
    EEPROM.put(CRASH_OFF, crashRec);
    EEPROM.commit();
  }
  // todo início começa do zero: o que estiver ali é do início anterior (ou lixo, depois da tomada)
  if (ebootPending()) return;
  v[0] = CRASH_RTC_TAG;
  v[1] = 0;
  v[2] = crashMinsPack(0xFFFF, 0xFFFF);
  ESP.rtcUserMemoryWrite(RTC_CRASH_BLOCK, v, sizeof v);
  x = {};  // sem a marca CRSX, o próximo reinício por software é só um reinício
  ESP.rtcUserMemoryWrite(RTC_CRASHX_BLOCK, (uint32_t *)&x, sizeof x);
}

// Segundos ligado na memória RTC (diagLoop, 1x/s): o crash.up do watchdog de hardware, que não chama o callback.
void crashUpTick(uint32_t sec, uint32_t minHeap, uint32_t minBlk) {
  if (ebootPending()) return;
  uint32_t v[3] = {CRASH_RTC_TAG, sec, crashMinsPack(minHeap, minBlk)};
  ESP.rtcUserMemoryWrite(RTC_CRASH_BLOCK, v, sizeof v);
}

void setBootCount(uint8_t n) {
  BootCount b = {BOOT_MAGIC, n};
  EEPROM.put(BOOT_OFF, b);
  EEPROM.commit();
  bootCount = n;
}

void safeRestart() {
  settingsFlush(true);
  if (bootCount) setBootCount(0);
  rtcTimeSave();  // a hora atravessa o reinício (memória RTC): o mostrador já volta com ela
  sessionRtcSave(true);  // e a sessão do Pomodoro, com o tempo que falta deste instante
  ESP.restart();
}

void loadSettings() {
  EEPROM.begin(EE_SIZE);
  EEPROM.get(0, cfg);
  if (cfg.magic == SETTINGS_MAGIC_V3) {
    // v3 -> v4: mantém tudo, completa os campos novos e remapeia os temas
    // (v3: 0 digital, 1 analógico, 2 clima; v4: 0 matriz, 1 tomate, 2 analógico, 3 clima)
    const uint8_t themeMap[3] = {THEME_MATRIX, THEME_ANALOG, THEME_WEATHER};
    cfg.theme = cfg.theme < 3 ? themeMap[cfg.theme] : THEME_MATRIX;
    cfg.bgr = 0;
    cfg.invert = 1;
    cfg.flip = 0;
    cfg.dailyGoal = 8;
    cfg.activity = ACT_READ;
    cfg.albumShuffle = 0;
    cfg.animOff = 0;
    cfg.focusHide = 0;
    cfg.nightOffOn = 0;
    cfg.nightOffStart = 23;
    cfg.magic = SETTINGS_MAGIC;
  } else if (cfg.magic != SETTINGS_MAGIC) {
    defaultSettings();
  }
  cfg.facePkg[sizeof(cfg.facePkg) - 1] = 0;
  for (char *p = cfg.facePkg; *p; p++)  // id inválido (memória antiga): sem pacote
    if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '-' || *p == '_')) {
      cfg.facePkg[0] = 0;
      break;
    }
  if (cfg.theme >= THEME_COUNT && !(cfg.theme == THEME_PACK && cfg.facePkg[0])) cfg.theme = THEME_MATRIX;
  if (!cfg.dailyGoal) cfg.dailyGoal = 8;
  if (cfg.activity >= ACT_COUNT) cfg.activity = ACT_READ;
  if (cfg.lang > LANG_PACK) cfg.lang = 0;
  if (cfg.nightSun > 1) cfg.nightSun = 0;
  if (cfg.nightBri > 100) cfg.nightBri = 15;
  if (cfg.rotMin > 240) cfg.rotMin = 0;
  if (cfg.alexa > 1) cfg.alexa = 1;  // memória de unidades antigas (0xFF): ligado
  if (cfg.fahr > 1) cfg.fahr = 0;
  if (cfg.rainAlert > 1) cfg.rainAlert = 1;
  if (cfg.beta > 1) cfg.beta = 0;
  if (cfg.warm > 100) cfg.warm = 0;
  if (cfg.lcdGreen > 1) cfg.lcdGreen = 1;
  if (cfg.cycles > 99) cfg.cycles = 0;
  if (cfg.albumClock > 7) cfg.albumClock = 0;
  if (cfg.albumInfo > 1) cfg.albumInfo = 0;
  if (cfg.albumShuffle != ALBUM_SHUFFLE_ON) cfg.albumShuffle = 0;
  if (cfg.animOff > 1) cfg.animOff = 0;
  if (cfg.focusHide > 1) cfg.focusHide = 0;
  if (cfg.nightOffOn > 1) cfg.nightOffOn = 0;
  if (!cfg.nightOffOn || cfg.nightOffStart > 23) cfg.nightOffStart = 23;  // desligada: o byte pode ser o 0 de um relógio antigo, não meia-noite escolhida
  if (cfg.rank != RANK_SIM && cfg.rank != RANK_NAO) cfg.rank = 0;  // inclui o 1 de quem ligou os 80 MHz no teste
  if (!(fabsf(cfg.lat) <= 90 && fabsf(cfg.lon) <= 180)) cfg.lat = cfg.lon = 0;  // lixo ou NaN estouraria o String(float)
  // senha das redes do relógio: 8 letras/dígitos sem os que se confundem, sorteada pelo gerador do chip
  // na primeira vez (ou se a memória tiver lixo) e mostrada na tela quando a rede está no ar
  static const char AP_CHARS[] PROGMEM = "abcdefghjkmnpqrstuvwxyz23456789";
  // VCOM: só fica o valor que a pessoa calibrou (com a marca); lixo de memória antiga, a 1.16.0
  // (marca 0x5A) e quem nunca calibrou seguem o padrão atual
  if (cfg.vcom > 0x3F || cfg.vcomChk != (cfg.vcom ^ 0xDA)) {
    cfg.vcom = UI_VCOM_DEFAULT;
    cfg.vcomChk = 0;
  }
  bool apOk = strnlen(cfg.apPass, sizeof cfg.apPass) == 8;
  for (int i = 0; apOk && i < 8; i++) apOk = cfg.apPass[i] && memchr_P(AP_CHARS, cfg.apPass[i], sizeof AP_CHARS - 1) != nullptr;
  if (!apOk) {
    for (int i = 0; i < 8; i++) cfg.apPass[i] = pgm_read_byte(&AP_CHARS[ESP.random() % (sizeof AP_CHARS - 1)]);
    cfg.apPass[8] = 0;
    EEPROM.put(0, cfg);  // grava já (saveSettings vem mais abaixo)
    EEPROM.commit();
  }
  cfg.tz[sizeof(cfg.tz) - 1] = 0;
  cfg.otaPass[sizeof(cfg.otaPass) - 1] = 0;
  cfg.city[sizeof(cfg.city) - 1] = 0;
  if (cfg.albumDelay < 3) cfg.albumDelay = 3;
}

static bool settingsDirty = false;
static uint32_t settingsDirtyAt = 0;
static constexpr uint32_t SETTINGS_DEBOUNCE_MS = 1500;

void saveSettings() {
  settingsDirty = false;
  EEPROM.put(0, cfg);
  EEPROM.commit();
}

void saveSettingsDeferred() {
  settingsDirty = true;
  settingsDirtyAt = millis();
}

void settingsFlush(bool force) {
  if (!settingsDirty) return;
  if (!force && (uint32_t)(millis() - settingsDirtyAt) < SETTINGS_DEBOUNCE_MS) return;
  saveSettings();
}
