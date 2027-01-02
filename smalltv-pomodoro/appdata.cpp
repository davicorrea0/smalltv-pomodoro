// appdata.cpp — ver appdata.h
#include <Arduino.h>
#include <ArduinoJson.h>
#include <string.h>
#include "appdata.h"
#include "json_cap.h"

// Alocado sob demanda no primeiro appDataPut(): 0 B de RAM fixa quando nenhum miniapp usa /api/apps/data.
struct LiveEntry { uint8_t slot; int8_t step; int32_t base, lo, hi; uint32_t t0; };
struct AppDataStore {
  char nm[APPDATA_FIELDS][APPDATA_NAME + 1];  // "" = livre
  char vl[APPDATA_FIELDS][APPDATA_VALUE + 1];
  uint32_t until[APPDATA_FIELDS];             // millis() em que o campo vence
  LiveEntry live[APPDATA_LIVE_MAX];
  char liveBuf[16];
};
static AppDataStore *store = nullptr;

// vale enquanto até o vencimento falta mais que zero, em aritmética com sinal: sobrevive à volta do millis() (49,7 dias)
static bool alive(int i, uint32_t now) { return store && store->nm[i][0] && (int32_t)(store->until[i] - now) > 0; }

static const char *slotVal(int i, uint32_t now) {
  for (int m = 0; m < APPDATA_LIVE_MAX; m++) {
    if (store->live[m].slot != (uint8_t)i) continue;
    const LiveEntry &L = store->live[m];
    uint32_t dtSec = (uint32_t)(now - L.t0) / 1000u;
    int64_t raw = (int64_t)L.base + (L.step > 0 ? (int64_t)dtSec : -(int64_t)dtSec);
    int32_t cur = raw < L.lo ? L.lo : raw > L.hi ? L.hi : (int32_t)raw;
    snprintf_P(store->liveBuf, sizeof store->liveBuf, PSTR("%ld"), (long)cur);
    return store->liveBuf;
  }
  return store->vl[i];
}

void appDataClear() {
  if (!store) return;
  delete store;
  store = nullptr;
}

void appDataExpire(uint32_t now) {
  if (!store) return;
  bool any = false;
  for (int i = 0; i < APPDATA_FIELDS; i++) {
    if (store->nm[i][0] && !alive(i, now)) store->nm[i][0] = store->vl[i][0] = 0;
    else if (store->nm[i][0]) any = true;
  }
  for (int m = 0; m < APPDATA_LIVE_MAX; m++)
    if (store->live[m].slot < APPDATA_FIELDS && !alive(store->live[m].slot, now)) store->live[m].slot = 0xFF;
  if (!any) {
    delete store;
    store = nullptr;
  }
}

static int find(const char *name, uint32_t now) {
  if (!store) return -1;
  for (int i = 0; i < APPDATA_FIELDS; i++)
    if (alive(i, now) && !strcmp(store->nm[i], name)) return i;
  return -1;
}

const char *appDataGet(const char *name, uint32_t now) {
  int i = find(name, now);
  return i < 0 ? nullptr : slotVal(i, now);
}

bool appDataAt(int k, uint32_t now, const char **name, const char **value, uint32_t *leftS) {
  if (!store) return false;
  for (int i = 0; i < APPDATA_FIELDS; i++)
    if (alive(i, now) && k-- == 0) {
      *name = store->nm[i];
      *value = slotVal(i, now);
      *leftS = (store->until[i] - now + 999) / 1000;
      return true;
    }
  return false;
}

static bool nameOk(const char *k) {
  size_t n = strlen(k);
  if (n < 1 || n > APPDATA_NAME) return false;
  for (; *k; k++)
    if (!((*k >= 'a' && *k <= 'z') || (*k >= '0' && *k <= '9') || *k == '_')) return false;
  return true;
}

static void showSpace(const char *&p, const char *end) {
  while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
}

static bool notifyUtf8Ok(const char *s, size_t n) {
  const uint8_t *p = (const uint8_t *)s, *end = p + n;
  while (p < end) {
    uint8_t c = *p++;
    if (c < 0x80) continue;
    if (c >= 0xC2 && c <= 0xDF) {
      if (p == end || (*p & 0xC0) != 0x80) return false;
      p++;
    } else if (c >= 0xE0 && c <= 0xEF) {
      if (end - p < 2 || (p[1] & 0xC0) != 0x80) return false;
      if ((c == 0xE0 && (p[0] < 0xA0 || p[0] > 0xBF)) ||
          (c == 0xED && (p[0] < 0x80 || p[0] > 0x9F)) ||
          (c != 0xE0 && c != 0xED && (p[0] & 0xC0) != 0x80)) return false;
      p += 2;
    } else if (c >= 0xF0 && c <= 0xF4) {
      if (end - p < 3 || (p[1] & 0xC0) != 0x80 || (p[2] & 0xC0) != 0x80) return false;
      if ((c == 0xF0 && (p[0] < 0x90 || p[0] > 0xBF)) ||
          (c == 0xF4 && (p[0] < 0x80 || p[0] > 0x8F)) ||
          (c != 0xF0 && c != 0xF4 && (p[0] & 0xC0) != 0x80)) return false;
      p += 3;
    } else return false;
  }
  return true;
}

const char *notifyParse(const char *body, size_t len, char *text, size_t textCap, uint8_t *secs, uint8_t *pause) {
  if (len > NOTIFY_BODY_MAX) return PSTR("corpo grande demais");
  const char *p = body, *end = body + len;
  bool gotText = false, gotSecs = false, gotPause = false;
  char parsedText[49];
  size_t textLen = 0;
  uint8_t parsedSecs = 10, parsedPause = 0;

  showSpace(p, end);
  if (p == end || *p++ != '{') return PSTR("JSON invalido");
  for (;;) {
    showSpace(p, end);
    if (p == end || *p != '"') return PSTR("JSON invalido");
    const char *key = ++p;
    while (p < end && *p != '"' && *p != '\\' && (uint8_t)*p >= 0x20) p++;
    if (p == end || *p != '"') return PSTR("JSON invalido");
    size_t keyLen = (size_t)(p - key);
    p++;
    showSpace(p, end);
    if (p == end || *p++ != ':') return PSTR("JSON invalido");
    showSpace(p, end);

    if (keyLen == 4 && !memcmp(key, "text", 4)) {
      if (gotText) return PSTR("JSON invalido");
      gotText = true;
      if (p == end || *p++ != '"') return PSTR("text invalido");
      const char *begin = p;
      while (p < end && *p != '"' && *p != '\\' && (uint8_t)*p >= 0x20) p++;
      textLen = (size_t)(p - begin);
      if (p == end || *p++ != '"' || textLen < 1 || textLen > 48 || !notifyUtf8Ok(begin, textLen))
        return PSTR("text invalido");
      memcpy(parsedText, begin, textLen);
      parsedText[textLen] = 0;
    } else if (keyLen == 1 && *key == 's') {
      if (gotSecs) return PSTR("JSON invalido");
      gotSecs = true;
      if (p == end || *p < '1' || *p > '9') return PSTR("s fora de 3 a 30");
      unsigned v = 0;
      do {
        v = v * 10 + (unsigned)(*p++ - '0');
        if (v > 30) return PSTR("s fora de 3 a 30");
      } while (p < end && *p >= '0' && *p <= '9');
      if (v < 3) return PSTR("s fora de 3 a 30");
      parsedSecs = (uint8_t)v;
    } else if (keyLen == 5 && !memcmp(key, "pause", 5)) {
      if (gotPause) return PSTR("JSON invalido");
      gotPause = true;
      if (p == end || (*p != '0' && *p != '1')) return PSTR("pause deve ser 0 ou 1");
      parsedPause = (uint8_t)(*p++ - '0');
    } else return PSTR("JSON invalido");

    showSpace(p, end);
    if (p == end) return PSTR("JSON invalido");
    if (*p == ',') { p++; continue; }
    if (*p++ == '}') break;
    return PSTR("JSON invalido");
  }
  showSpace(p, end);
  if (p != end) return PSTR("JSON invalido");
  if (!gotText) return PSTR("text obrigatorio");
  if (!text || textCap <= textLen || !secs || !pause) return PSTR("text invalido");
  memcpy(text, parsedText, textLen + 1);
  *secs = parsedSecs;
  *pause = parsedPause;
  return nullptr;
}

const char *appShowParse(const char *body, size_t len, char *pkg, size_t pkgCap, uint8_t *secs) {
  if (len > APPSHOW_BODY_MAX) return PSTR("corpo grande demais");
  const char *p = body, *end = body + len;
  bool gotPkg = false, gotSecs = false;
  char parsedPkg[24];
  size_t pkgLen = 0;
  uint8_t parsedSecs = 0;

  showSpace(p, end);
  if (p == end || *p++ != '{') return PSTR("JSON invalido");
  for (;;) {
    showSpace(p, end);
    if (p == end || *p != '"') return PSTR("JSON invalido");
    const char *key = ++p;
    while (p < end && *p != '"' && *p != '\\' && (uint8_t)*p >= 0x20) p++;
    if (p == end || *p != '"') return PSTR("JSON invalido");
    size_t keyLen = (size_t)(p - key);
    p++;
    showSpace(p, end);
    if (p == end || *p++ != ':') return PSTR("JSON invalido");
    showSpace(p, end);

    if (keyLen == 3 && !memcmp(key, "pkg", 3)) {
      if (gotPkg) return PSTR("JSON invalido");
      gotPkg = true;
      if (p == end || *p++ != '"') return PSTR("pkg invalido");
      pkgLen = 0;
      while (p < end && *p != '"') {
        char c = *p++;
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-') || pkgLen >= 23)
          return PSTR("pkg invalido");
        parsedPkg[pkgLen++] = c;
      }
      if (p == end || *p++ != '"' || !pkgLen) return PSTR("pkg invalido");
      parsedPkg[pkgLen] = 0;
      if (parsedPkg[0] == '_') return PSTR("pkg invalido");  // "_novo" e afins são os temporários do envio de pacote
    } else if (keyLen == 1 && *key == 's') {
      if (gotSecs) return PSTR("JSON invalido");
      gotSecs = true;
      if (p == end || *p < '1' || *p > '9') return PSTR("s fora de 5 a 60");
      unsigned v = 0;
      bool grande = false;
      do {
        unsigned dig = (unsigned)(*p++ - '0');
        if (v > 6 || (v == 6 && dig > 0)) grande = true;
        else v = v * 10 + dig;
      } while (p < end && *p >= '0' && *p <= '9');
      if (grande || v < 5 || v > 60) return PSTR("s fora de 5 a 60");
      parsedSecs = (uint8_t)v;
    } else return PSTR("JSON invalido");

    showSpace(p, end);
    if (p == end) return PSTR("JSON invalido");
    if (*p == ',') { p++; continue; }
    if (*p++ == '}') break;
    return PSTR("JSON invalido");
  }
  showSpace(p, end);
  if (p != end) return PSTR("JSON invalido");
  if (!gotPkg) return PSTR("pkg invalido");
  if (!gotSecs) return PSTR("s fora de 5 a 60");
  if (!pkg || pkgCap <= pkgLen || !secs) return PSTR("pkg invalido");
  memcpy(pkg, parsedPkg, pkgLen + 1);
  *secs = parsedSecs;
  return nullptr;
}

const char *appDataPut(const char *body, size_t len, uint32_t now) {
  if (len > APPDATA_BODY_MAX) return PSTR("corpo grande demais");
  // no máximo 3 níveis: raiz -> values/live -> vetor [passo, min, max] de "live"
  JsonCapAlloc jcap(4096);
  JsonDocument doc(&jcap);
  if (deserializeJson(doc, body, len, DeserializationOption::NestingLimit(3))) return PSTR("JSON invalido");
  if (!doc.is<JsonObject>()) return PSTR("esperado objeto");
  JsonObject root = doc.as<JsonObject>();
  bool hasLive = false;
  for (JsonPair p : root) {
    const char *rk = p.key().c_str();
    if (!strcmp(rk, "ttl") || !strcmp(rk, "values")) continue;
    if (!strcmp(rk, "live")) { hasLive = true; continue; }
    return PSTR("chave desconhecida");
  }
  JsonVariantConst t = root["ttl"];
  if (!t.is<int32_t>()) return PSTR("ttl invalido");
  int32_t ttl = t.as<int32_t>();
  if (ttl < 10 || ttl > 86400) return PSTR("ttl fora de 10 a 86400");
  JsonVariantConst vs = root["values"];
  if (!vs.is<JsonObjectConst>()) return PSTR("values ausente");
  JsonObjectConst vals = vs.as<JsonObjectConst>();
  if (vals.size() < 1) return PSTR("values vazio");
  if (vals.size() > (size_t)APPDATA_PUT_MAX) return PSTR("campos demais no envio");

  // valida tudo antes de mudar qualquer coisa
  char name[APPDATA_PUT_MAX][APPDATA_NAME + 1], val[APPDATA_PUT_MAX][APPDATA_VALUE + 1];
  bool isInt[APPDATA_PUT_MAX] = {};
  int32_t intVal[APPDATA_PUT_MAX] = {};
  int n = 0;
  for (JsonPairConst p : vals) {
    const char *k = p.key().c_str();
    if (!nameOk(k)) return PSTR("nome de campo invalido");
    for (int j = 0; j < n; j++)
      if (!strcmp(name[j], k)) return PSTR("campo repetido");
    JsonVariantConst v = p.value();
    if (v.is<const char *>()) {
      const char *s = v.as<const char *>();
      if (strlen(s) > (size_t)APPDATA_VALUE) return PSTR("valor grande demais");
      strcpy(val[n], s);
    } else if (v.is<int32_t>()) {
      isInt[n] = true;
      intVal[n] = v.as<int32_t>();
      snprintf_P(val[n], sizeof val[n], PSTR("%ld"), (long)intVal[n]);
    } else return PSTR("valor deve ser texto ou inteiro");
    strcpy(name[n], k);
    n++;
  }

  struct PendingLive { int valIdx; int8_t step; int32_t lo, hi; };
  PendingLive pendLive[APPDATA_LIVE_MAX];
  int nLive = 0, newActiveLive = 0;
  if (hasLive) {
    JsonVariantConst lvv = root["live"];
    if (!lvv.is<JsonObjectConst>()) return PSTR("live invalido");
    JsonObjectConst lives = lvv.as<JsonObjectConst>();
    if (lives.size() > (size_t)APPDATA_LIVE_MAX) return PSTR("live demais no envio");
    for (JsonPairConst p : lives) {
      const char *k = p.key().c_str();
      if (!nameOk(k)) return PSTR("nome de campo invalido");
      int vi = -1;
      for (int j = 0; j < n; j++)
        if (!strcmp(name[j], k)) { vi = j; break; }
      if (vi < 0 || !isInt[vi]) return PSTR("live exige inteiro em values");
      for (int j = 0; j < nLive; j++)
        if (pendLive[j].valIdx == vi) return PSTR("campo repetido em live");
      JsonVariantConst av = p.value();
      if (!av.is<JsonArrayConst>()) return PSTR("live deve ser [passo,min,max]");
      JsonArrayConst arr = av.as<JsonArrayConst>();
      if (arr.size() != 3 || !arr[0].is<int32_t>() || !arr[1].is<int32_t>() || !arr[2].is<int32_t>())
        return PSTR("live deve ser [passo,min,max]");
      int32_t stp = arr[0].as<int32_t>(), lo = arr[1].as<int32_t>(), hi = arr[2].as<int32_t>();
      if (stp < -1 || stp > 1 || lo > hi) return PSTR("live fora da faixa");
      pendLive[nLive++] = {vi, (int8_t)stp, lo, hi};
      if (stp != 0) newActiveLive++;
    }
  }

  // lugar para todos? (um campo que já existe reusa o seu; os novos precisam de um livre ou vencido)
  int slot[APPDATA_PUT_MAX];
  bool usado[APPDATA_FIELDS] = {};
  for (int j = 0; j < n; j++)
    if ((slot[j] = find(name[j], now)) >= 0) usado[slot[j]] = true;
  for (int j = 0, i = 0; j < n; j++) {
    if (slot[j] >= 0) continue;
    while (i < APPDATA_FIELDS && (usado[i] || alive(i, now))) i++;
    if (i == APPDATA_FIELDS) return PSTR("armazem cheio: espere campos vencerem");
    slot[j] = i;
    usado[i++] = true;
  }

  // os slots de contadores vivos que ficam ocupados (outros campos vivos não tocados neste envio) + os novos != 0 cabem?
  int keptLive = 0;
  if (store) {
    for (int m = 0; m < APPDATA_LIVE_MAX; m++) {
      uint8_t s = store->live[m].slot;
      if (s >= APPDATA_FIELDS || !alive(s, now)) continue;
      bool touched = false;
      for (int j = 0; j < n; j++)
        if (slot[j] == s) { touched = true; break; }
      if (!touched) keptLive++;
    }
  }
  if (keptLive + newActiveLive > APPDATA_LIVE_MAX) return PSTR("live cheio");

  if (!store) {
    store = new (std::nothrow) AppDataStore();
    if (!store) return PSTR("sem memoria");
    memset(store, 0, sizeof *store);
    for (int m = 0; m < APPDATA_LIVE_MAX; m++) store->live[m].slot = 0xFF;
  }
  // aplica: só os campos do envio, todos com o ttl dele
  uint32_t fim = now + (uint32_t)ttl * 1000u;
  for (int j = 0; j < n; j++) {
    strcpy(store->nm[slot[j]], name[j]);
    strcpy(store->vl[slot[j]], val[j]);
    store->until[slot[j]] = fim;
  }
  for (int m = 0; m < APPDATA_LIVE_MAX; m++) {
    uint8_t s = store->live[m].slot;
    if (s >= APPDATA_FIELDS || !alive(s, now)) { store->live[m].slot = 0xFF; continue; }
    for (int j = 0; j < n; j++)
      if (slot[j] == s) { store->live[m].slot = 0xFF; break; }
  }
  for (int k = 0; k < nLive; k++) {
    if (pendLive[k].step == 0) continue;
    for (int m = 0; m < APPDATA_LIVE_MAX; m++) {
      if (store->live[m].slot < APPDATA_FIELDS) continue;
      int vi = pendLive[k].valIdx;
      store->live[m] = {(uint8_t)slot[vi], pendLive[k].step, intVal[vi], pendLive[k].lo, pendLive[k].hi, now};
      break;
    }
  }
  return nullptr;
}
