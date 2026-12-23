// Cliente HTTP mínimo (DNS assíncrono) e busca do clima.
#include "../app.h"
#include "http_body.h"

int16_t sunRise = -1, sunSet = -1;  // minutos do dia (hora local), da última busca do clima

Weather wx;

HttpBackoff wxBack;  // espera entre buscas de clima: 15 min se deu certo; 2, 4, 8, 15 min a cada falha seguida

HttpBackoff hookBack;  // o mesmo para os avisos de fim de fase

static DnsCache dnsCache;

static void dnsFound(const char *name, const ip_addr_t *ip, void *) { dnsCache.done(name, ip ? (uint32_t)IPAddress(ip) : 0, millis()); }

static int dnsStart(const char *host, uint32_t &ip) {
  ip_addr_t a;
  err_t e = dns_gethostbyname(host, &a, dnsFound, nullptr);
  if (e == ERR_OK) { ip = (uint32_t)IPAddress(a); return 0; }
  return e == ERR_INPROGRESS ? 1 : -1;
}

// 1 = ip pronto (cache de 1 h), 0 = buscando, -1 = falhou
static int dnsResolve(const char *host, uint32_t &ip) { return dnsCache.get(host, millis(), ip, dnsStart); }

static bool httpLine(WiFiClient &c, String &line, uint32_t start, uint16_t timeoutMs) {
  line = "";
  while (millis() - start < timeoutMs) {
    if (c.available()) {
      int ch = c.read();
      if (ch == '\n') return true;
      if (ch < 0) continue;
      if (line.length() >= 512) return false;
      line += (char)ch;
    } else if (!c.connected()) return false;
    else delay(1);
  }
  return false;
}

// Acrescenta um decimal já limitado pelo firmware sem criar outro String no heap.
void appendFixed(String &out, float value, uint8_t digits) {
  bool neg = value < 0;
  if (neg) value = -value;
  uint32_t scale = 1;
  for (uint8_t i = 0; i < digits; i++) scale *= 10;
  uint32_t scaled = lroundf(value * scale);
  if (neg && scaled) out += '-';
  out += scaled / scale;
  if (!digits) return;
  out += '.';
  uint32_t frac = scaled % scale;
  for (uint32_t div = scale / 10; div; div /= 10) out += (char)('0' + frac / div % 10);
}

static uint32_t httpDateEpoch = 0;  // cabeçalho Date da última resposta (0 = não veio)

// Devolve também HTTP_WAIT (buscando o nome: nada foi enviado, tente no próximo laço) e HTTP_DNS (nome não resolveu).
// readMs vale para o status e os cabeçalhos; o corpo do clima tem prazo próprio.
// Com chunked != nullptr o pedido vai em HTTP/1.1 com keep-alive (quem chama lê o corpo e fecha) e *chunked diz se a
// resposta veio em pedaços. Sem ele, HTTP/1.0 com Connection: close (os avisos só olham o código).
int httpGet(WiFiClient &c, const String &url, uint16_t readMs, bool *chunked) {
  if (chunked) *chunked = false;
  httpDateEpoch = 0;
  if (!safeHttpUrl(url.c_str(), url.length())) return -1;
  int end = 7;
  while (end < (int)url.length() && url[end] != '/' && url[end] != '?') end++;
  String host = url.substring(7, end), path = url.substring(end);
  if (!path.length() || path[0] == '?') path = "/" + path;
  uint16_t port = 80;
  int colon = host.indexOf(':');
  if (colon >= 0) {
    port = host.substring(colon + 1).toInt();
    host.remove(colon);
  }
  if (!host.length() || !port) return -1;
  uint32_t ip = 0;
  int d = dnsResolve(host.c_str(), ip);
  if (d <= 0) return d ? HTTP_DNS : HTTP_WAIT;
  IPAddress addr(ip);
  if (addr[0] == 0 || addr[0] == 127 || addr[0] >= 224 || (addr[0] == 169 && addr[1] == 254) || addr == WiFi.localIP() || ip == 0xFFFFFFFFu)
    return -1;
  c.setTimeout(HTTP_CONNECT_MS);
  if (!c.connect(IPAddress(ip), port)) return -1;
  c.setTimeout(readMs);
  // Envia em partes: concatenar tudo criava um String temporário grande em toda consulta.
  c.print(F("GET "));
  c.print(path);
  c.print(chunked ? F(" HTTP/1.1\r\nHost: ") : F(" HTTP/1.0\r\nHost: "));
  c.print(host);
  c.print(chunked ? F("\r\nUser-Agent: SmallTV\r\nConnection: keep-alive\r\n\r\n")
                  : F("\r\nUser-Agent: SmallTV\r\nConnection: close\r\n\r\n"));
  uint32_t start = millis();
  String line;
  line.reserve(128);  // httpLine reutiliza a mesma capacidade para status e cabeçalhos
  if (!httpLine(c, line, start, readMs)) return -2;
  int sp = line.indexOf(' ');
  int code = sp > 0 ? line.substring(sp + 1).toInt() : 0;
  if (code <= 0) return -2;
  size_t total = line.length();
  for (int headers = 0; headers < 48; headers++) {
    if (!httpLine(c, line, start, readMs)) return -2;
    total += line.length();
    if (total > 8192) return -2;
    if (line.length() <= 1) return code;
    if (chunked && !strncasecmp_P(line.c_str(), PSTR("transfer-encoding:"), 18) && strstr_P(line.c_str(), PSTR("chunked")))
      *chunked = true;
    if (!strncasecmp_P(line.c_str(), PSTR("date:"), 5)) {
      int64_t d = httpDateToEpoch(line.c_str() + 5);
      if (d > 0) httpDateEpoch = (uint32_t)d;
    }
  }
  return -2;
}

static const char WX_HOST[] PROGMEM = "api.open-meteo.com";

// Chaves do filtro e do JSON na flash. Atenção: o ArduinoJson 7 copia para o heap a chave que chega como FPSTR, então o
// pico de heap durante a busca do clima sobe (~250 B); a RAM fixa cai. Testar com GIF tocando.
static const char K_MINUTELY[] PROGMEM = "minutely_15";
static const char K_PRECIP[] PROGMEM = "precipitation";
static const char K_PRECIP_PROB[] PROGMEM = "precipitation_probability";
static const char K_CURRENT[] PROGMEM = "current";
static const char K_TEMP[] PROGMEM = "temperature_2m";
static const char K_HUM[] PROGMEM = "relative_humidity_2m";
static const char K_CODE[] PROGMEM = "weather_code";
static const char K_DAY[] PROGMEM = "is_day";
static const char K_TIME[] PROGMEM = "time";
static const char K_UTC_OFF[] PROGMEM = "utc_offset_seconds";
static const char K_TIMEZONE[] PROGMEM = "timezone";
static const char K_DAILY[] PROGMEM = "daily";
static const char K_PRECIP_MAX[] PROGMEM = "precipitation_probability_max";
static const char K_TEMP_MAX[] PROGMEM = "temperature_2m_max";
static const char K_TEMP_MIN[] PROGMEM = "temperature_2m_min";
static const char K_SUNRISE[] PROGMEM = "sunrise";
static const char K_SUNSET[] PROGMEM = "sunset";

static uint16_t pressureHpa(JsonVariantConst value) {
  if (!value.is<float>()) return 0;
  const float hpa = value.as<float>();
  return hpa >= 0.5f && hpa < 65535.5f ? (uint16_t)lroundf(hpa) : 0;
}

static bool fetchWeather() {
  WiFiClient client;
  String url;
  url.reserve(384);
  url = F("http://");
  url += FPSTR(WX_HOST);
  url += F("/v1/forecast?latitude=");
  appendFixed(url, cfg.lat, 4);
  url += F("&longitude=");
  appendFixed(url, cfg.lon, 4);
  url += F("&current=temperature_2m,relative_humidity_2m,weather_code,is_day,surface_pressure"
           "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,sunrise,sunset"
           "&minutely_15=precipitation,precipitation_probability&forecast_minutely_15=4"
           "&timezone=auto&forecast_days=");
  url += UI_DAYS;
  // keep-alive: desde 27/11/2026, com Connection: close a resposta do Open-Meteo chegava cortada no relógio logo
  // depois do primeiro pacote (536 B; o resto se perdia quando o servidor fechava), enquanto um PC recebia tudo.
  // Pedindo keep-alive o servidor não fecha; o relógio lê até o fim do JSON e fecha ele mesmo (client.stop()).
  bool chunked;
  int code = httpGet(client, url, 3000, &chunked);
  if (code != 200) {
    wx.err = code;  // código HTTP do serviço, ou negativo: -1 não conectou, -2 resposta cortada, -4 nome não resolveu
    return false;
  }
  if (!timeValid() && httpDateEpoch) softTime(httpDateEpoch, 3);  // reserva só para mostrar até o SNTP chegar
  JsonDocument filter;
  filter[FPSTR(K_MINUTELY)][FPSTR(K_PRECIP)] = true;  // 4 quartos de hora a partir do atual: a próxima hora
  filter[FPSTR(K_MINUTELY)][FPSTR(K_PRECIP_PROB)] = true;
  filter[FPSTR(K_CURRENT)][FPSTR(K_TEMP)] = true;
  filter[FPSTR(K_CURRENT)][FPSTR(K_HUM)] = true;
  filter[FPSTR(K_CURRENT)][FPSTR(K_CODE)] = true;
  filter[FPSTR(K_CURRENT)][FPSTR(K_DAY)] = true;
  filter[FPSTR(K_CURRENT)][F("surface_pressure")] = true;
  filter[FPSTR(K_CURRENT)][FPSTR(K_TIME)] = true;  // hora local do serviço: a segunda fonte que confirma a do SNTP
  filter[FPSTR(K_UTC_OFF)] = true;
  filter[FPSTR(K_TIMEZONE)] = true;  // fuso da cidade: o painel confere se bate com o do relógio
  filter[FPSTR(K_DAILY)][FPSTR(K_CODE)] = true;
  filter[FPSTR(K_DAILY)][FPSTR(K_PRECIP_MAX)] = true;
  filter[FPSTR(K_DAILY)][FPSTR(K_TEMP_MAX)] = true;
  filter[FPSTR(K_DAILY)][FPSTR(K_TEMP_MIN)] = true;
  filter[FPSTR(K_DAILY)][FPSTR(K_SUNRISE)] = true;
  filter[FPSTR(K_DAILY)][FPSTR(K_SUNSET)] = true;
  JsonDocument doc;
  HttpBody body{client, millis(), HTTP_BODY_MAX};  // prazo e teto próprios do corpo
  body.chunked = chunked;
  DeserializationError err = deserializeJson(doc, body, DeserializationOption::Filter(filter));
  client.stop();
  if (err || doc[FPSTR(K_CURRENT)][FPSTR(K_TEMP)].isNull()) {
    wx.err = err ? 1000 + (int)err.code() : 2000;  // 1000+: JSON inválido ou incompleto; 2000: veio sem a temperatura
    return false;
  }
  wx.t = doc[FPSTR(K_CURRENT)][FPSTR(K_TEMP)];
  wx.hum = doc[FPSTR(K_CURRENT)][FPSTR(K_HUM)];
  wx.press = pressureHpa(doc[FPSTR(K_CURRENT)][F("surface_pressure")]);
  wx.code = doc[FPSTR(K_CURRENT)][FPSTR(K_CODE)];
  wx.day = doc[FPSTR(K_CURRENT)][FPSTR(K_DAY)] | 1;
  wx.tmax = doc[FPSTR(K_DAILY)][FPSTR(K_TEMP_MAX)][0];
  wx.tmin = doc[FPSTR(K_DAILY)][FPSTR(K_TEMP_MIN)][0];
  // a resposta vem em HTTP puro: limita antes de converter os decimais de /api/state
  for (float *v : {&wx.t, &wx.tmax, &wx.tmin}) *v = isfinite(*v) ? constrain(*v, -99.0f, 99.0f) : 0;
  // vai chover: o primeiro quarto de hora com chuva de verdade (≥ 0,1 mm e chance ≥ 40%), se agora
  // ainda não chove. O atual vira "em instantes" (5); os seguintes, 15/30/45 min.
  bool rainingNow = (wx.code >= 51 && wx.code <= 67) || (wx.code >= 80 && wx.code <= 82) || wx.code >= 95;
  JsonArrayConst qp = doc[FPSTR(K_MINUTELY)][FPSTR(K_PRECIP)], qc = doc[FPSTR(K_MINUTELY)][FPSTR(K_PRECIP_PROB)];
  wx.rainIn = 0;
  for (int i = 0; !rainingNow && i < 4 && i < (int)qp.size(); i++)
    if (qp[i].as<float>() >= 0.1f && (qc[i].isNull() || qc[i].as<int>() >= 40)) {
      wx.rainIn = i ? i * 15 : 5;
      break;
    }
  JsonArrayConst dc = doc[FPSTR(K_DAILY)][FPSTR(K_CODE)], dmax = doc[FPSTR(K_DAILY)][FPSTR(K_TEMP_MAX)],
                 dmin = doc[FPSTR(K_DAILY)][FPSTR(K_TEMP_MIN)], drain = doc[FPSTR(K_DAILY)][FPSTR(K_PRECIP_MAX)];
  wx.nd = 0;
  for (int i = 0; i < UI_DAYS && i < (int)dc.size() && i < (int)dmax.size() && i < (int)dmin.size(); i++) {
    auto deg = [](float v) { return (int8_t)constrain(lroundf(v), -99, 99); };
    wx.d[i] = {dc[i].as<uint8_t>(), deg(dmin[i].as<float>()), deg(dmax[i].as<float>()),
               drain[i].isNull() ? (uint8_t)255 : (uint8_t)constrain(drain[i].as<int>(), 0, 100)};
    wx.nd = i + 1;
  }
  // "2026-10-21T05:31" (hora local, timezone=auto) -> minutos do dia
  auto minutes = [](const char *iso) {
    const char *p = iso ? strchr(iso, 'T') : nullptr;
    return p && strlen(p) >= 6 ? (p[1] - '0') * 600 + (p[2] - '0') * 60 + (p[4] - '0') * 10 + (p[5] - '0') : -1;
  };
  sunRise = minutes(doc[FPSTR(K_DAILY)][FPSTR(K_SUNRISE)][0] | (const char *)nullptr);
  sunSet = minutes(doc[FPSTR(K_DAILY)][FPSTR(K_SUNSET)][0] | (const char *)nullptr);
  int64_t local = isoToEpoch(doc[FPSTR(K_CURRENT)][FPSTR(K_TIME)] | (const char *)nullptr);
  // Com hora de reserva (RTC ou cabeçalho HTTP) o clima só confirmaria contra a mesma fonte: espera o SNTP.
  if (local > 0 && !timeSoft) {  // confere a hora (veio por TCP): confirma a atual ou a que o SNTP trouxe e foi desfeita
    timeval tv;
    gettimeofday(&tv, nullptr);
    int64_t want = timeGuard.onWeather(local - doc[FPSTR(K_UTC_OFF)].as<int32_t>(), tv.tv_sec, millis());
    if (want != tv.tv_sec) {
      timeval w = {(time_t)want, 0};
      settimeofday(&w, nullptr);
    }
  }
  strlcpy(wx.tzName, doc[FPSTR(K_TIMEZONE)] | "", sizeof wx.tzName);
  for (char *c = wx.tzName; *c; c++)  // nome IANA ("America/Sao_Paulo"): só isso vai para o JSON do estado
    if (!isalnum((unsigned char)*c) && !strchr("/_+-", *c)) *c = 0;
  wx.utcOff = doc[FPSTR(K_UTC_OFF)] | 0;
  wx.err = 0;
  wx.okAt = millis();
  wx.ok = true;
  wx.version++;
  return true;
}

void weatherLoop() {
  if (!cfg.weatherOn || !cfg.city[0] || WiFi.status() != WL_CONNECTED) return;
  if (!wxBack.due(millis())) return;
  // a cada 15 min; falhando, espera 2, 4, 8 e 15 min. O nome vem do cache; buscando, o laço segue (sem parar)
  uint32_t ip;
  char host[sizeof WX_HOST];
  strcpy_P(host, WX_HOST);
  int d = dnsResolve(host, ip);
  if (d == 0) return;
  diagWhere = 1;
  if (d < 0) wx.err = HTTP_DNS;
  bool ok = d > 0 && fetchWeather();
  if (ok) wxBack.ok(millis(), 15UL * 60000UL);
  else {
    wxBack.fail(millis());
    // Três falhas seguidas (~6 min pelo backoff): o painel avisa, a tela sem leitura troca "Buscando clima" por
    // "indisponível" e o aviso de chuva sai (vale só para a próxima hora). A última leitura fica até WX_STALE_MS desde
    // a última busca que deu certo, para uma instabilidade curta do serviço não apagar o clima; depois some da tela.
    // O nascer e o pôr do sol ficam: mudam 1 a 2 min por dia, e apagá-los faria o "seguir o sol" cair no horário
    // fixo no meio da noite.
    if (wxBack.fails == 3) {
      wx.rainIn = 0;
      wx.version++;
    }
    if (wxBack.fails >= 3 && wx.ok && millis() - wx.okAt >= WX_STALE_MS) {
      wx.ok = false;
      wx.version++;
    }
  }
}
