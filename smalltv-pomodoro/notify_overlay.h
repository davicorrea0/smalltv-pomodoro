// Aviso de LAN: um único texto, sem heap, fila, persistência ou relógio civil.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

constexpr size_t NOTIFY_TEXT_MAX = 48;
// Pior caso: 48 caracteres ASCII escapados como \uXXXX, mais chaves e espaços.
constexpr size_t NOTIFY_BODY_MAX = 320;
constexpr uint32_t NOTIFY_INTERVAL_MS = 3000;

struct NotifyMessage {
  char text[NOTIFY_TEXT_MAX + 1]{};
  uint8_t secs = 10;
};

namespace notifyJson {
inline void space(const char *&p, const char *end) {
  while (p < end && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) ++p;
}

inline bool take(const char *&p, const char *end, char c) {
  if (p == end || *p != c) return false;
  ++p;
  return true;
}

inline bool hex(const char *&p, const char *end, uint32_t &value) {
  value = 0;
  for (int i = 0; i < 4; ++i) {
    if (p == end) return false;
    unsigned char c = *p++;
    uint8_t d;
    if (c >= '0' && c <= '9') d = c - '0';
    else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
    else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
    else return false;
    value = (value << 4) | d;
  }
  return true;
}

inline bool scalar(const char *&p, const char *end, uint32_t &cp) {
  if (p == end) return false;
  const unsigned char c = *p++;
  if (c == '\\') {
    if (p == end) return false;
    cp = static_cast<unsigned char>(*p++);
    if (cp != 'u') return cp == '"' || cp == '/' || cp == '\\';
    if (!hex(p, end, cp)) return false;
    if (cp >= 0xD800 && cp <= 0xDBFF) {
      uint32_t low;
      if (!take(p, end, '\\') || !take(p, end, 'u') ||
          !hex(p, end, low) || low < 0xDC00 || low > 0xDFFF) return false;
      cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
    }
  } else if (c < 0x80) {
    cp = c;
  } else {
    uint8_t extra = c < 0xC2 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : c < 0xF5 ? 3 : 0;
    if (!extra || end - p < extra) return false;
    cp = c & (0x7F >> (extra + 1));
    for (uint8_t i = 0; i < extra; ++i) {
      const unsigned char b = *p++;
      if ((b & 0xC0) != 0x80) return false;
      cp = (cp << 6) | (b & 0x3F);
    }
    if (cp < (extra == 1 ? 0x80u : extra == 2 ? 0x800u : 0x10000u)) return false;
  }
  return cp >= 0x20 && !(cp >= 0x7F && cp <= 0x9F) &&
         !(cp >= 0xD800 && cp <= 0xDFFF) && cp <= 0x10FFFF;
}

inline bool string(const char *&p, const char *end, char *out, size_t cap) {
  if (!take(p, end, '"')) return false;
  size_t n = 0;
  bool visible = false;
  while (p < end && *p != '"') {
    uint32_t cp;
    if (!scalar(p, end, cp)) return false;
    const uint8_t k = cp < 0x80 ? 1 : cp < 0x800 ? 2 : cp < 0x10000 ? 3 : 4;
    if (n + k >= cap) return false;
    if (cp != ' ') visible = true;
    if (k == 1) out[n] = static_cast<char>(cp);
    else {
      for (uint8_t i = k - 1; i > 0; --i) {
        out[n + i] = static_cast<char>(0x80 | (cp & 0x3F));
        cp >>= 6;
      }
      out[n] = static_cast<char>((k == 2 ? 0xC0 : k == 3 ? 0xE0 : 0xF0) | cp);
    }
    n += k;
  }
  out[n] = 0;
  return visible && take(p, end, '"');
}
}  // namespace notifyJson

inline bool notifyParse(const char *body, size_t len, NotifyMessage &out) {
  if (!body || !len || len > NOTIFY_BODY_MAX) return false;
  using namespace notifyJson;
  NotifyMessage msg;
  const char *p = body, *end = body + len;
  bool sawText = false, sawSecs = false;
  space(p, end);
  if (!take(p, end, '{')) return false;
  for (;;) {
    space(p, end);
    char key[5];
    if (!string(p, end, key, sizeof key)) return false;
    space(p, end);
    if (!take(p, end, ':')) return false;
    space(p, end);
    if (!strcmp(key, "text") && !sawText) {
      if (!string(p, end, msg.text, sizeof msg.text)) return false;
      sawText = true;
    } else if (!strcmp(key, "s") && !sawSecs) {
      if (p == end || *p < '1' || *p > '9') return false;
      unsigned secs = *p++ - '0';
      if (p < end && *p >= '0' && *p <= '9') secs = secs * 10 + (*p++ - '0');
      if (secs < 3 || secs > 30) return false;
      msg.secs = static_cast<uint8_t>(secs);
      sawSecs = true;
    } else return false;
    space(p, end);
    if (take(p, end, '}')) break;
    if (!take(p, end, ',')) return false;
  }
  space(p, end);
  if (!sawText || p != end) return false;
  out = msg;
  return true;
}

class NotifySlot {
 public:
  bool rateLimited(uint32_t now) const { return seen_ && now - started_ < NOTIFY_INTERVAL_MS; }

  void replace(const NotifyMessage &msg, uint32_t now) {
    msg_ = msg;
    started_ = now;
    seen_ = true;
  }

  bool active() const { return msg_.text[0] != 0; }
  const char *text() const { return msg_.text; }
  void clear() { msg_ = NotifyMessage{}; }

  // Cancela (não adia) se a UI ocupou a tela. Pulsos ocorrem mesmo se o relógio não for renderizado.
  bool tick(uint32_t now, bool mayShow) {
    if (!active() || (mayShow && now - started_ < uint32_t(msg_.secs) * 1000u)) return false;
    clear();
    return true;
  }

 private:
  NotifyMessage msg_;
  uint32_t started_ = 0;
  bool seen_ = false;
};
