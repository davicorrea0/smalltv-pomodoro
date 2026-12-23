// Extrai o filtro e a leitura reais do clima, para testar com ArduinoJson no host.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const weather = fs.readFileSync(path.join(__dirname, '../smalltv-pomodoro/modulos/weather.cpp'), 'utf8');
const keys = (weather.match(/^static const char K_\w+\[\] PROGMEM = .*$/gm) || []).join('\n');
const parser = weather.match(/static uint16_t pressureHpa\(JsonVariantConst value\) \{[\s\S]*?\n\}/)[0];
const filter = weather.match(/JsonDocument filter;[\s\S]*?(?=  JsonDocument doc;)/)[0];
const read = weather.match(/wx\.press = [^;]+;/)[0];
assert.match(weather, /&current=[^"]*,surface_pressure"/);

fs.writeFileSync(process.argv[2], `
#include <ArduinoJson.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#define PROGMEM
#define F(s) s
#define FPSTR(s) s
${keys}
${parser}

static uint16_t parse(const char *fixture) {
  ${filter}
  JsonDocument doc;
  assert(!deserializeJson(doc, fixture, DeserializationOption::Filter(filter)));
  assert(doc["current"]["pressure_msl"].isNull());
  assert(doc["current"]["temperature_2m"] == 25);
  struct { uint16_t press = 999; } wx;
  ${read}
  return wx.press;
}

int main() {
  assert(parse(R"({"current":{"temperature_2m":25,"surface_pressure":944.49,"pressure_msl":1013.8}})") == 944);
  assert(parse(R"({"current":{"temperature_2m":25,"surface_pressure":944.5}})") == 945);
  assert(parse(R"({"current":{"temperature_2m":25,"surface_pressure":1013}})") == 1013);
  assert(parse(R"({"current":{"temperature_2m":25,"pressure_msl":1013.8}})") == 0);
  assert(parse(R"({"current":{"temperature_2m":25,"surface_pressure":null}})") == 0);
  assert(parse(R"({"current":{"temperature_2m":25,"surface_pressure":"944.5"}})") == 0);
  assert(parse(R"({"current":{"temperature_2m":25,"surface_pressure":-1}})") == 0);
  assert(parse(R"({"current":{"temperature_2m":25,"surface_pressure":65535.5}})") == 0);
  puts("pressão: filtro, arredondamento e valores ausentes ou inválidos ok");
}
`);
