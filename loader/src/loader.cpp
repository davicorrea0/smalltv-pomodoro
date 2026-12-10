// loader.cpp: firmware pequeno de duas etapas para o GeekMagic SmallTV Ultra (ESP8266), com a cara do Pomo Desk.
//
// Para que serve: o atualizador de fábrica de algumas unidades reserva tanto espaço para fotos que recusa um
// firmware completo ("Not Enough Space"). Este loader é pequeno o bastante para passar por ele; depois de
// instalado, a página dele (http://192.168.4.1) aceita o firmware inteiro: o Pomo Desk, o original da GeekMagic ou
// outro firmware para ESP8266. Também é o caminho para trocar de firmware e voltar.
//
// A tela mostra a rede e o endereço, a barra de progresso do envio e o resultado, com as cores, o tomate e a fonte
// em pixels do Pomo Desk (a mesma fonte 6x8 da Adafruit GFX que o relógio usa). O desenho são poucos comandos do
// ST7789, sem biblioteca gráfica e sem buffer.
//
// Crédito: baseado no loader do smalltv-mod (giovi321/smalltv-mod#109, commit 2d3b3f1, licença WTFPL; ver
// LICENSE.smalltv-mod e NOTICE). A fonte é da Adafruit GFX (BSD, aviso em loader_font.h).
//
// Não toca em LittleFS, EEPROM nem na memória RTC (além do comando do gerenciador de boot que o Updater grava).
// Rede: sem LOADER_SSID na compilação, abre a rede aberta "SmallTV-Loader" em 192.168.4.1. O build publicado é
// sempre sem LOADER_SSID (senão levaria a rede de quem compilou).
#ifdef LOADER_BUILD
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <SPI.h>
#include <Updater.h>
#include <eboot_command.h>
#include <coredecls.h>   // crc32()
#include "board_esp8266.h"
#include "loader_font.h"

#ifndef LOADER_SSID
#define LOADER_SSID ""
#endif
#ifndef LOADER_PASS
#define LOADER_PASS ""
#endif

static ESP8266WebServer server(80);

// ---- idioma: o do navegador (Accept-Language); antes de alguém abrir a página, inglês ---------------------------
// Cada texto da tela tem os quatro idiomas separados por '|', na ordem pt|en|es|de. Só ASCII: a fonte vai de 32 a 126.
static uint8_t g_lang = 1;

static void langFrom(const String& h) {
  static const char kL[] PROGMEM = "pt" "en" "es" "de";
  for (uint8_t i = 0; i < 4; i++)
    if (h.length() >= 2 && tolower(h[0]) == (char)pgm_read_byte(kL + 2 * i) && tolower(h[1]) == (char)pgm_read_byte(kL + 2 * i + 1)) g_lang = i;
}

// Copia para out o trecho do idioma atual de "pt|en|es|de" (na flash).
static const char* L(PGM_P s) {
  static char out[44];
  uint8_t part = 0, n = 0;
  for (char c; (c = pgm_read_byte(s)); s++) {
    if (c == '|') { if (part++ == g_lang) break; continue; }
    if (part == g_lang && n < sizeof out - 1) out[n++] = c;
  }
  out[n] = 0;
  return out;
}

// ---- tela (ST7789 240x240, SPI modo 3) ----------------------------------------------------------------------------
// Paleta do Pomo Desk (smalltv-pomodoro/ui_kit.h), em RGB565.
#define RGB(r, g, b) (uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))
#define C_BG    RGB(0, 0, 0)
#define C_CARD  RGB(22, 22, 26)
#define C_CARD2 RGB(44, 44, 50)
#define C_TEXT  RGB(242, 242, 242)
#define C_MUTED RGB(125, 125, 135)
#define C_WORK  RGB(255, 90, 71)     // coral
#define C_SHORT RGB(62, 207, 122)    // verde
#define C_SUN   RGB(255, 196, 40)    // amarelo
#define SCR_W   240
#define BL_ON   (TFT_BL_DEFAULT_INVERTED ? LOW : HIGH)
#define BL_OFF  (TFT_BL_DEFAULT_INVERTED ? HIGH : LOW)

static void tftCmd(uint8_t c) {
  digitalWrite(TFT_DC, LOW);
  SPI.write(c);
  digitalWrite(TFT_DC, HIGH);
}

static void tftWindow(int x, int y, int w, int h) {
  tftCmd(0x2A); SPI.write16(x); SPI.write16(x + w - 1);   // CASET
  tftCmd(0x2B); SPI.write16(y); SPI.write16(y + h - 1);   // RASET
  tftCmd(0x2C);                                           // RAMWR
}

static void scrFill(int x, int y, int w, int h, uint16_t c) {
  if (w <= 0 || h <= 0) return;
  const uint8_t px[2] = { uint8_t(c >> 8), uint8_t(c) };
  tftWindow(x, y, w, h);
  SPI.writePattern(px, 2, (uint32_t)w * h);
}

static void scrChar(int x, int y, char ch, uint8_t s, uint16_t fg, uint16_t bg) {
  if (ch < 32 || ch > 126) ch = '?';
  const uint8_t* g = kFont5x7 + (ch - 32) * 5;
  tftWindow(x, y, 6 * s, 8 * s);
  for (uint8_t row = 0; row < 8; row++)
    for (uint8_t sy = 0; sy < s; sy++)
      for (uint8_t col = 0; col < 6; col++) {
        const bool on = col < 5 && ((pgm_read_byte(g + col) >> row) & 1);
        for (uint8_t sx = 0; sx < s; sx++) SPI.write16(on ? fg : bg);
      }
}

// Texto centralizado; str pode estar na flash (PSTR) ou na RAM.
static void scrText(int y, uint8_t s, uint16_t fg, const char* str, uint16_t bg = C_BG) {
  int n = strlen_P(str);
  while (s > 1 && n * 6 * s - s > SCR_W - 8) s--;   // nome de rede longo: letra menor
  int x = (SCR_W - (n * 6 * s - s)) / 2;
  if (x < 0) x = 0;
  for (int i = 0; i < n && x + 6 * s <= SCR_W; i++, x += 6 * s)
    scrChar(x, y, pgm_read_byte(str + i), s, fg, bg);
}

// O tomate do Pomo Desk (assets/tomate_*.txt, 16x16, 4 bits por pixel), em escala 3.
static const uint16_t kTomPal[] PROGMEM = {0x2c06, 0x662a, 0xa923, 0xea05, 0xfc8f, 0x2861, 0xfd14};
static const uint8_t kTomFeliz[] PROGMEM = {
  0x00, 0x00, 0x00, 0x12, 0x21, 0x00, 0x00, 0x00, 0x00, 0x00, 0x12, 0x22, 0x22, 0x21, 0x00, 0x00,
  0x00, 0x03, 0x44, 0x12, 0x21, 0x44, 0x30, 0x00, 0x00, 0x34, 0x44, 0x41, 0x14, 0x44, 0x43, 0x00,
  0x03, 0x45, 0x54, 0x44, 0x44, 0x44, 0x44, 0x30, 0x03, 0x45, 0x44, 0x44, 0x44, 0x44, 0x44, 0x30,
  0x34, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x43, 0x34, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x43,
  0x34, 0x44, 0x46, 0x44, 0x44, 0x64, 0x44, 0x43, 0x34, 0x44, 0x46, 0x44, 0x44, 0x64, 0x44, 0x43,
  0x34, 0x47, 0x44, 0x44, 0x44, 0x44, 0x74, 0x43, 0x03, 0x44, 0x44, 0x64, 0x46, 0x44, 0x44, 0x30,
  0x03, 0x44, 0x44, 0x46, 0x64, 0x44, 0x44, 0x30, 0x00, 0x33, 0x44, 0x44, 0x44, 0x44, 0x33, 0x00,
  0x00, 0x00, 0x33, 0x33, 0x33, 0x33, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static const uint8_t kTomFocado[] PROGMEM = {
  0x00, 0x00, 0x00, 0x12, 0x21, 0x00, 0x00, 0x00, 0x00, 0x00, 0x12, 0x22, 0x22, 0x21, 0x00, 0x00,
  0x00, 0x03, 0x44, 0x12, 0x21, 0x44, 0x30, 0x00, 0x00, 0x34, 0x44, 0x41, 0x14, 0x44, 0x43, 0x00,
  0x03, 0x45, 0x54, 0x44, 0x44, 0x44, 0x44, 0x30, 0x03, 0x45, 0x44, 0x44, 0x44, 0x44, 0x44, 0x30,
  0x34, 0x44, 0x64, 0x44, 0x44, 0x46, 0x44, 0x43, 0x34, 0x44, 0x46, 0x44, 0x44, 0x64, 0x44, 0x43,
  0x34, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x43, 0x34, 0x44, 0x46, 0x44, 0x44, 0x64, 0x44, 0x43,
  0x34, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x43, 0x03, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x30,
  0x03, 0x44, 0x44, 0x66, 0x66, 0x44, 0x44, 0x30, 0x00, 0x33, 0x44, 0x44, 0x44, 0x44, 0x33, 0x00,
  0x00, 0x00, 0x33, 0x33, 0x33, 0x33, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static const uint8_t kTomRelax[] PROGMEM = {
  0x00, 0x00, 0x00, 0x12, 0x21, 0x00, 0x00, 0x00, 0x00, 0x00, 0x12, 0x22, 0x22, 0x21, 0x00, 0x00,
  0x00, 0x03, 0x44, 0x12, 0x21, 0x44, 0x30, 0x00, 0x00, 0x34, 0x44, 0x41, 0x14, 0x44, 0x43, 0x00,
  0x03, 0x45, 0x54, 0x44, 0x44, 0x44, 0x44, 0x30, 0x03, 0x45, 0x44, 0x44, 0x44, 0x44, 0x44, 0x30,
  0x34, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x43, 0x34, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x43,
  0x34, 0x44, 0x46, 0x44, 0x44, 0x64, 0x44, 0x43, 0x34, 0x44, 0x64, 0x64, 0x46, 0x46, 0x44, 0x43,
  0x34, 0x47, 0x44, 0x44, 0x44, 0x44, 0x74, 0x43, 0x03, 0x44, 0x44, 0x46, 0x64, 0x44, 0x44, 0x30,
  0x03, 0x44, 0x44, 0x47, 0x74, 0x44, 0x44, 0x30, 0x00, 0x33, 0x44, 0x44, 0x44, 0x44, 0x33, 0x00,
  0x00, 0x00, 0x33, 0x33, 0x33, 0x33, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static void scrTomato(const uint8_t* px, int y) {   // centralizado, escala 3; pixels vizinhos iguais num retângulo só
  const int x = 120 - 24;
  for (int r = 0; r < 16; r++)
    for (int c = 0; c < 16;) {
      auto at = [&](int i) { uint8_t b = pgm_read_byte(px + i / 2); return i & 1 ? b & 15 : b >> 4; };
      int i = r * 16 + c, v = at(i), run = 1;
      while (c + run < 16 && at(i + run) == v) run++;
      scrFill(x + c * 3, y + r * 3, run * 3, 3, v ? pgm_read_word(kTomPal + v - 1) : C_BG);
      c += run;
    }
}

static void scrClear() { scrFill(0, 0, SCR_W, SCR_W, C_BG); }

static void scrBegin() {
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, BL_OFF);
  pinMode(TFT_CS, OUTPUT);
  digitalWrite(TFT_CS, LOW);         // selecionada de vez; LOW também é o nível de boot do GPIO15
  pinMode(TFT_DC, OUTPUT);
  digitalWrite(TFT_DC, HIGH);
  pinMode(TFT_RST, OUTPUT);
  digitalWrite(TFT_RST, LOW);
  delay(20);
  digitalWrite(TFT_RST, HIGH);
  delay(150);
  SPI.begin();
  SPI.beginTransaction(SPISettings(40000000, MSBFIRST, SPI_MODE3));  // o único usuário do SPI
  tftCmd(0x01); delay(150);          // SWRESET
  tftCmd(0x11); delay(120);          // SLPOUT
  tftCmd(0x3A); SPI.write(0x55);     // COLMOD: 16 bits
  tftCmd(0x36); SPI.write(0x00);     // MADCTL: sem girar, RGB
  tftCmd(0x21);                      // INVON (painel IPS)
  tftCmd(0x13);                      // NORON
  scrClear();
  tftCmd(0x29); delay(10);           // DISPON
  digitalWrite(TFT_BL, BL_ON);
}

static const char* g_net = "";   // a rede mostrada na tela (literal)
static char        g_url[16];    // o endereço mostrado na tela
static uint8_t     g_scr = 0;    // 0 início, 1 envio, 2 falha, 3 reiniciando

// Cartão com a rede e o endereço, de y a y + 96.
static void scrWhere(int y) {
  scrFill(8, y, SCR_W - 16, 96, C_CARD);
  scrText(y + 10, 1, C_MUTED, L(PSTR("1. Conecte-se ao Wi-Fi|1. Join the Wi-Fi|1. Conectate al Wi-Fi|1. WLAN verbinden")), C_CARD);
  scrText(y + 24, 2, C_SUN, g_net, C_CARD);
  scrText(y + 54, 1, C_MUTED, L(PSTR("2. Abra no navegador|2. Open in the browser|2. Abre en el navegador|2. Im Browser oeffnen")), C_CARD);
  scrText(y + 68, 2, C_SUN, g_url, C_CARD);
}

static void scrHome() {
  g_scr = 0;
  scrClear();
  scrTomato(kTomFeliz, 8);
  scrText(64, 2, C_TEXT, PSTR("SmallTV Loader"));
  scrWhere(90);
  scrText(200, 1, C_MUTED, L(PSTR("e envie o firmware (.bin)|and upload the firmware (.bin)|y envia el firmware (.bin)|und die Firmware (.bin) senden")));
  scrText(222, 1, C_CARD2, PSTR("smalltv-pomodoro"));
}

// Guarda a rede e o endereço: o "tente de novo" diz para onde ir.
static void scrFail(const char* why) {
  g_scr = 2;
  scrClear();
  scrTomato(kTomRelax, 4);
  scrText(56, 2, C_WORK, L(PSTR("Nao atualizou|Update failed|No se actualizo|Fehlgeschlagen")));
  scrText(78, 1, C_TEXT, why);
  scrText(92, 1, C_MUTED, L(PSTR("Nada mudou. Tente de novo:|Nothing changed. Try again:|Nada cambio. Intenta de nuevo:|Nichts passiert. Nochmal:")));
  scrWhere(110);
  scrText(216, 1, C_MUTED, L(PSTR("nao precisa desligar|no need to unplug|no hace falta desconectar|kein Neustart noetig")));
}

// Barra no estilo da tela de início do Pomo Desk: moldura de cantos recortados e 20 blocos de 8x8.
#define BAR_N 20
#define BAR_W (BAR_N * 10 - 2 + 8)
#define BAR_X (120 - BAR_W / 2)
#define BAR_Y 122
static int16_t g_barPx = -1;   // pixels acesos (-1: barra nova)

static void scrBar(int px) {
  for (int i = 0; i < BAR_N; i++) {
    int was = g_barPx - i * 8, now = px - i * 8;
    was = was < 0 ? 0 : was > 8 ? 8 : was;
    now = now < 0 ? 0 : now > 8 ? 8 : now;
    if (was == now && g_barPx >= 0) continue;
    const int x = BAR_X + 4 + i * 10;
    scrFill(x, BAR_Y + 4, now, 8, C_WORK);
    scrFill(x + now, BAR_Y + 4, 8 - now, 8, C_CARD2);
  }
  g_barPx = px;
}

static void scrProgress(uint8_t pct) {
  char buf[5];
  snprintf_P(buf, sizeof(buf), PSTR("%u%%"), pct);
  scrBar(pct * BAR_N * 8 / 100);
  scrFill(60, 148, 120, 24, C_BG);
  scrText(148, 3, C_TEXT, buf);
}

static void scrBusy() {
  g_scr = 1;
  scrClear();
  scrTomato(kTomFocado, 18);
  scrText(76, 2, C_TEXT, L(PSTR("Atualizando|Updating|Actualizando|Aktualisiere")));
  scrText(100, 1, C_MUTED, L(PSTR("recebendo o firmware|receiving the firmware|recibiendo el firmware|Firmware wird empfangen")));
  const int h = 16;
  scrFill(BAR_X + 2, BAR_Y, BAR_W - 4, 2, C_MUTED);
  scrFill(BAR_X + 2, BAR_Y + h - 2, BAR_W - 4, 2, C_MUTED);
  scrFill(BAR_X, BAR_Y + 2, 2, h - 4, C_MUTED);
  scrFill(BAR_X + BAR_W - 2, BAR_Y + 2, 2, h - 4, C_MUTED);
  g_barPx = -1;
  scrProgress(0);
  scrText(196, 2, C_SUN, L(PSTR("Nao desligue|Do not unplug|No lo desconectes|Nicht ausstecken")));
}

// Fica "Não desligue": depois do reinício o gerenciador de boot ainda copia o firmware novo para o lugar, e a tela
// pode apagar enquanto isso.
static void scrDone() {
  g_scr = 3;
  scrProgress(100);
  scrTomato(kTomFeliz, 18);
  scrFill(0, 72, SCR_W, 40, C_BG);
  scrText(76, 2, C_SHORT, L(PSTR("Reiniciando|Restarting|Reiniciando|Neustart")));
  scrText(100, 1, C_MUTED, L(PSTR("o firmware novo ja vai abrir|the new firmware starts next|el firmware nuevo ya abre|gleich startet die neue Firmware")));
  scrText(220, 1, C_MUTED, L(PSTR("ate o firmware novo abrir|until the new firmware starts|hasta que abra el nuevo|bis die neue Firmware laeuft")));
}

// ---- página e /update ---------------------------------------------------------------------------------------------
// Só firmware. As mesmas chamadas do ESP8266HTTPUpdateServer (begin com o espaço livre, write, end(true), reiniciar),
// sem o formulário de sistema de arquivos. A página fica em / e em /update e sempre envia para /update; mostra o
// progresso também no navegador. Textos da página em pt/en/es/de pelo idioma do navegador.
static const char kPage[] PROGMEM =
  "<!DOCTYPE html><html><head><meta charset=utf-8>"
  "<meta name=viewport content='width=device-width,initial-scale=1'><title>SmallTV Loader</title><style>"
  "body{font:16px system-ui,sans-serif;background:#111;color:#eee;max-width:420px;margin:auto;padding:20px}"
  "h2{color:#ff5a47;margin:.2em 0}input,button{width:100%;box-sizing:border-box;padding:12px;margin:8px 0;"
  "border-radius:10px;border:1px solid #333;background:#1c1c1c;color:#eee;font:inherit}"
  "button{background:#ff5a47;border:0;font-weight:700}progress{width:100%;accent-color:#ff5a47}small{color:#888}"
  "</style></head><body><h2>SmallTV Loader</h2><p id=t></p>"
  "<form method=POST action=/update enctype=multipart/form-data><input type=file name=firmware accept=.bin required>"
  "<button id=b>Upload</button></form><progress id=p max=100 value=0 hidden></progress><p id=m></p>"
  "<small id=s></small><script>"
  "var L={pt:['Envie o arquivo .bin do firmware: o Pomo Desk, o original da GeekMagic ou outro para ESP8266. O .bin.gz n\\u00e3o \\u00e9 aceito.',"
  "'Enviar','Enviando, n\\u00e3o desligue o rel\\u00f3gio...','Pronto. O rel\\u00f3gio est\\u00e1 reiniciando com o firmware novo.','N\\u00e3o atualizou, nada mudou:',"
  "'Baseado no loader do smalltv-mod (WTFPL).'],"
  "en:['Upload the firmware .bin file: Pomo Desk, the GeekMagic original or another ESP8266 firmware. A .bin.gz is not accepted.',"
  "'Upload','Uploading, do not unplug the clock...','Done. The clock is restarting with the new firmware.','Update failed, nothing changed:',"
  "'Based on the smalltv-mod loader (WTFPL).'],"
  "es:['Env\\u00eda el archivo .bin del firmware: el Pomo Desk, el original de GeekMagic u otro para ESP8266. El .bin.gz no se acepta.',"
  "'Enviar','Enviando, no desconectes el reloj...','Listo. El reloj se reinicia con el firmware nuevo.','No se actualiz\\u00f3, nada cambi\\u00f3:',"
  "'Basado en el loader de smalltv-mod (WTFPL).'],"
  "de:['Die Firmware-Datei .bin senden: Pomo Desk, das GeekMagic-Original oder eine andere ESP8266-Firmware. .bin.gz geht nicht.',"
  "'Senden','Wird gesendet, Uhr nicht ausstecken...','Fertig. Die Uhr startet mit der neuen Firmware.','Fehlgeschlagen, nichts ge\\u00e4ndert:',"
  "'Basiert auf dem smalltv-mod-Loader (WTFPL).']},"
  "T=L[(navigator.language||'').slice(0,2)]||L.en,$=function(i){return document.getElementById(i)},f=document.forms[0];"
  "$('t').textContent=T[0];$('b').textContent=T[1];$('s').textContent=T[5];"
  "f.onsubmit=function(e){e.preventDefault();var x=new XMLHttpRequest(),d=new FormData(),p=$('p');"
  "d.append('firmware',f.firmware.files[0]);p.hidden=false;f.hidden=true;$('m').textContent=T[2];"
  "x.upload.onprogress=function(e){if(e.lengthComputable)p.value=e.loaded*100/e.total};"
  "x.onload=function(){var ok=x.responseText.indexOf('Update error')<0;p.value=ok?100:p.value;"
  "$('m').textContent=ok?T[3]:T[4]+' '+x.responseText.replace('Update error: ','');if(!ok)f.hidden=false};"
  "x.onerror=function(){$('m').textContent=T[4];f.hidden=false};x.open('POST','/update');x.send(d)}"
  "</script></body></html>";
static const char kSuccess[] PROGMEM =
  "<META http-equiv=\"refresh\" content=\"15;URL=/\">Update Success! Rebooting...";

static bool        g_ok    = false;     // o último envio foi gravado e conferido pelo Update.end()
static bool        g_first = false;     // o próximo pedaço é o primeiro do arquivo
static const char* g_err   = nullptr;   // por que o arquivo foi recusado (PSTR); nada fica agendado
static uint8_t     g_pct   = 0;
static uint32_t    g_room, g_got, g_size, g_want, g_crc;   // ver checkChunk()
static uint8_t     g_field[8];

static void sendPage() {
  langFrom(server.header(F("Accept-Language")));
  if (g_scr == 0) scrHome();   // a tela passa a falar o idioma de quem abriu a página
  server.send_P(200, PSTR("text/html"), kPage);
}

static void corsHeaders() {
  server.sendHeader(F("Access-Control-Allow-Headers"), F("*"));
  server.sendHeader(F("Access-Control-Allow-Origin"), F("*"));
}

// Desiste do envio. Update.end() sem true só fecha, mas, se todos os bytes pedidos já foram gravados, o núcleo
// agenda a troca mesmo assim; por isso o comando do gerenciador de boot é sempre apagado em toda falha.
static void cancelUpdate() {
  Update.end();
  eboot_command_clear();
}

static const char kNotEsp[] PROGMEM = "not an ESP8266 firmware image";
static const char kBadCrc[] PROGMEM = "image size/CRC check failed";

// O primeiro pedaço decide, antes do Update.begin() e de qualquer escrita na flash. Imagem gzip (.bin.gz) é
// recusada: o Updater::end() não a confere e o eboot apaga e regrava o programa enquanto descompacta, então um .gz
// cortado deixaria o relógio reiniciando sem parar. Imagens do ESP32 e do C2 também começam com 0xE9: o ponto de
// entrada (bytes 4 a 7) tem de estar onde começa uma imagem do ESP8266, 0x40100000..0x4010FFFF.
static const char* refuseImage(const uint8_t* b, size_t n) {
  if (n && b[0] == 0x1F) return PSTR(".bin.gz not accepted: upload the .bin");
  if (n < 8 || b[0] != 0xE9) return kNotEsp;
  const uint32_t entry = b[4] | b[5] << 8 | (uint32_t)b[6] << 16 | (uint32_t)b[7] << 24;
  if ((entry & 0xFFFF0000) != 0x40100000) return kNotEsp;
  return nullptr;
}

// A cada pedaço, antes de gravar. O elf2bin põe a imagem do programa em 0x1000, também começando com 0xE9, e em
// 4112..4119 o tamanho da imagem e um CRC-32 do arquivo inteiro com esses 8 bytes zerados: a conta que o
// ESP.checkFlashCRC() faz no boot. Tamanho e CRC são comparados no fim, antes do Update.end(true) agendar a cópia:
// um .bin cortado ou corrompido é recusado em vez de copiado por cima do loader.
static const char* checkChunk(const uint8_t* p, size_t n) {
  for (size_t i = 0; i < n; i++, g_got++) {
    uint8_t v = p[i];
    if (g_got == 4096 && v != 0xE9) return kNotEsp;
    if (g_got >= 4112 && g_got < 4120) { g_field[g_got - 4112] = v; v = 0; }
    g_crc = crc32(&v, 1, g_crc);
    if (g_got == 4119) {
      memcpy(&g_size, g_field, 4);
      memcpy(&g_want, g_field + 4, 4);
      if (g_size < 4120 || g_size > g_room) return kBadCrc;
    }
    if (g_size && g_got >= g_size) return kBadCrc;   // maior que a própria imagem
  }
  return nullptr;
}

static const char* checkEnd() {
  if (g_got < 4120 || g_got < g_size) return PSTR("file is truncated");
  return g_crc == g_want ? nullptr : kBadCrc;
}

static void handleUpload() {
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    g_ok    = false;
    g_first = true;
    g_err   = nullptr;
    g_pct   = 0;
    g_got   = g_size = g_want = 0;
    g_crc   = 0xFFFFFFFF;
    if (Update.isRunning()) cancelUpdate();   // nada que uma tentativa anterior deixou aberto
    langFrom(server.header(F("Accept-Language")));
    Serial.printf_P(PSTR("Update: %s\n"), up.filename.c_str());
    scrBusy();
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (g_first) {
      g_first = false;
      g_err = refuseImage(up.buf, up.currentSize);
      if (g_err) {
        scrFail(g_err);
      } else {
        g_room = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000;
        Update.begin(g_room, U_FLASH);   // uma falha fica em Update.getError()
      }
    }
    if (g_err) return;   // recusado: deixa o resto do pedido passar, sem gravar nada
    if ((g_err = checkChunk(up.buf, up.currentSize))) {
      cancelUpdate();
      scrFail(g_err);
      return;
    }
    if (!Update.hasError()) Update.write(up.buf, up.currentSize);   // escrita curta marca o erro
    if (up.contentLength && !Update.hasError()) {   // o pedido inteiro: a barra termina umas centenas de bytes antes de 100
      uint32_t pct = (uint64_t)(up.totalSize + up.currentSize) * 100u / up.contentLength;
      if (pct > 99) pct = 99;   // 100 só depois do Update.end(true)
      if (pct != g_pct) { g_pct = pct; scrProgress(pct); }
    }
  } else if (up.status == UPLOAD_FILE_END) {
    // true: tamanho = bytes recebidos; com erro só fecha, e uma nova tentativa funciona
    if (!g_err && !g_first) {
      if (!Update.hasError()) g_err = checkEnd();
      if (g_err || Update.hasError()) cancelUpdate();
      else if (!(g_ok = Update.end(true))) eboot_command_clear();
    }
    Serial.printf_P(PSTR("Update %s: %u\n"), g_ok ? "ok" : "failed", up.totalSize);
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    cancelUpdate();
    g_ok = false;
    scrFail(g_err ? g_err : PSTR("upload aborted"));
  }
}

static void handleUpdateDone() {
  corsHeaders();
  if (!g_ok) {
    String err = g_err ? String(FPSTR(g_err))
               : Update.hasError() ? Update.getErrorString() : String(F("no firmware received"));
    g_err = nullptr;
    scrFail(err.c_str());
    server.send(200, F("text/html"), String(F("Update error: ")) + err);
    return;
  }
  scrDone();
  server.client().setNoDelay(true);
  server.send_P(200, PSTR("text/html"), kSuccess);
  delay(100);
  server.client().stop();
  ESP.restart();
}

void setup() {
  Serial.begin(115200);
  Serial.println(F("\nSmallTV Loader"));
  WiFi.persistent(false);
  scrBegin();

  const char* ssid = LOADER_SSID;
  bool joined = false;
  if (ssid[0]) {
    WiFi.mode(WIFI_STA);
    WiFi.hostname("smalltv-loader");
    WiFi.begin(LOADER_SSID, LOADER_PASS);
    for (int i = 0; i < 120 && WiFi.status() != WL_CONNECTED; i++) { delay(250); yield(); }
    joined = (WiFi.status() == WL_CONNECTED);
  }
  if (!joined) {
    WiFi.mode(WIFI_AP);
    WiFi.softAP("SmallTV-Loader");        // rede aberta -> http://192.168.4.1
  }

  String ip = joined ? WiFi.localIP().toString() : WiFi.softAPIP().toString();
  Serial.println(ip);
  g_net = joined ? ssid : "SmallTV-Loader";
  strlcpy(g_url, ip.c_str(), sizeof(g_url));
  scrHome();

  // O endereço sozinho abre a página; /update continua valendo para as instruções e links que já existem.
  server.collectHeaders("Accept-Language");
  server.on(F("/"), HTTP_GET, sendPage);
  server.on(F("/update"), HTTP_GET, sendPage);
  server.on(F("/update"), HTTP_OPTIONS, [] {
    corsHeaders();
    server.send(200, F("text/html"), F("y"));
  });
  server.on(F("/update"), HTTP_POST, handleUpdateDone, handleUpload);
  server.begin();
}

void loop() {
  server.handleClient();
  yield();
}
#endif  // LOADER_BUILD
