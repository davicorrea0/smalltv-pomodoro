// fake.h: o mínimo do núcleo ESP8266 para compilar o loader.cpp no PC (teste/loader_teste.cpp).
// A tela é um ST7789 de mentira que guarda o quadro; o Updater, o Wi-Fi e o servidor só registram as chamadas.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <string>
#include <vector>
#include <functional>

#define PROGMEM
#define PGM_P const char *
#define PSTR(s) (s)
#define F(s) (s)
#define FPSTR(s) (s)
#define pgm_read_byte(p) (*(const uint8_t *)(p))
#define pgm_read_word(p) (*(const uint16_t *)(p))
#define strlen_P strlen
#define snprintf_P snprintf
#define LOW 0
#define HIGH 1
#define OUTPUT 1
#define MSBFIRST 1
#define SPI_MODE3 3
#define U_FLASH 0
typedef const char __FlashStringHelper;

inline void delay(unsigned) {}
inline void yield() {}
inline size_t strlcpy(char *d, const char *s, size_t n) {
  size_t l = strlen(s);
  if (n) { size_t c = l < n - 1 ? l : n - 1; memcpy(d, s, c); d[c] = 0; }
  return l;
}

struct String : std::string {
  String() {}
  String(const char *s) : std::string(s ? s : "") {}
  String(const std::string &s) : std::string(s) {}
  const char *c_str() const { return std::string::c_str(); }
};
inline String operator+(const String &a, const String &b) { return String(std::string(a) + std::string(b)); }

// ---- tela: ST7789 de mentira ----
extern uint16_t fb[240 * 240];
void fakePin(int pin, int v);
void fakeSpi(uint8_t b);
inline void pinMode(int, int) {}
inline void digitalWrite(int pin, int v) { fakePin(pin, v); }
struct SPISettings { SPISettings(uint32_t, int, int) {} };
struct FakeSpi {
  void begin() {}
  void beginTransaction(SPISettings) {}
  void write(uint8_t b) { fakeSpi(b); }
  void write16(uint16_t w) { fakeSpi(w >> 8); fakeSpi(w & 255); }
  void writePattern(const uint8_t *p, uint8_t n, uint32_t rep) { while (rep--) for (uint8_t i = 0; i < n; i++) fakeSpi(p[i]); }
};
extern FakeSpi SPI;

struct FakeSerial {
  void begin(int) {}
  template <class... A> void printf_P(const char *f, A... a) { (void)f; }
  void println(const char *) {}
  void println(const String &) {}
};
extern FakeSerial Serial;

// ---- Wi-Fi ----
enum { WL_CONNECTED = 3, WIFI_STA = 1, WIFI_AP = 2 };
struct IP { String toString() const { return "192.168.4.1"; } };
struct FakeWiFi {
  void persistent(bool) {}
  void mode(int) {}
  void hostname(const char *) {}
  void begin(const char *, const char *) {}
  int status() { return 0; }
  bool softAP(const char *) { return true; }
  IP softAPIP() { return {}; }
  IP localIP() { return {}; }
};
extern FakeWiFi WiFi;

// ---- flash e atualização ----
uint32_t crc32(const void *data, size_t length, uint32_t crc = 0xffffffff);
extern int ebootClears;
inline void eboot_command_clear() { ebootClears++; }
struct FakeEsp {
  uint32_t getFreeSketchSpace() { return 0x300000 - 0x50000; }
  void restart();
};
extern FakeEsp ESP;
struct FakeUpdate {
  bool running = false, err = false, scheduled = false;
  size_t want = 0, got = 0, begins = 0;
  bool begin(size_t n, int) { begins++; running = true; err = false; want = n; got = 0; return true; }
  size_t write(const uint8_t *, size_t n) { got += n; return n; }
  bool end(bool evenIfRemaining = false) {
    if (!running) return false;
    running = false;
    if (err) return false;
    if (evenIfRemaining || got == want) scheduled = true;
    return scheduled;
  }
  bool hasError() { return err; }
  bool isRunning() { return running; }
  String getErrorString() { return "fake error"; }
};
extern FakeUpdate Update;

// ---- servidor ----
enum { HTTP_GET, HTTP_POST, HTTP_OPTIONS };
enum { UPLOAD_FILE_START, UPLOAD_FILE_WRITE, UPLOAD_FILE_END, UPLOAD_FILE_ABORTED };
struct HTTPUpload {
  int status;
  String filename;
  size_t totalSize, currentSize, contentLength;
  uint8_t buf[2048];
};
struct FakeClient { void setNoDelay(bool) {} void stop() {} };
struct ESP8266WebServer {
  typedef std::function<void()> Fn;
  struct Route { String uri; int method; Fn fn, up; };
  std::vector<Route> routes;
  HTTPUpload up;
  String lang, body;
  int code = 0;
  explicit ESP8266WebServer(int) {}
  void on(const char *u, int m, Fn f) { routes.push_back({u, m, f, nullptr}); }
  void on(const char *u, int m, Fn f, Fn g) { routes.push_back({u, m, f, g}); }
  void begin() {}
  void handleClient() {}
  void collectHeaders(const char *) {}
  String header(const char *) { return lang; }
  HTTPUpload &upload() { return up; }
  FakeClient client() { return {}; }
  void sendHeader(const char *, const char *) {}
  void send(int c, const char *, const String &b) { code = c; body = b; }
  void send_P(int c, const char *, const char *b) { code = c; body = b; }
  Route *find(const char *u, int m) { for (auto &r : routes) if (r.uri == u && r.method == m) return &r; return nullptr; }
};
