#include "../smalltv-pomodoro/notify_overlay.h"
#include <assert.h>
#include <string>
#include <type_traits>

static bool parse(const std::string &s, NotifyMessage &m) { return notifyParse(s.data(), s.size(), m); }

int main() {
  static_assert(sizeof(NotifySlot) <= 64, "o aviso usa um único slot pequeno em RAM");
  NotifyMessage m;
  assert(parse(R"({"text":"Máquina pronta"})", m));
  assert(strcmp(m.text, "Máquina pronta") == 0 && m.secs == 10);
  assert(parse(R"({"s":30, "text":"Jo\u00e3o: \"oi\" \uD83D\uDE0A"})", m));
  assert(strcmp(m.text, "João: \"oi\" 😊") == 0 && m.secs == 30);
  assert(parse(R"({"text":")" + std::string(48, 'a') + R"(","s":3})", m));
  assert(strlen(m.text) == 48 && m.secs == 3);
  assert(!parse(R"({"text":")" + std::string(49, 'a') + R"("})", m));
  assert(!parse(R"({"text":"teste","s":2})", m));
  assert(!parse(R"({"text":"teste","s":31})", m));
  assert(!parse(R"({"text":"teste","s":3.0})", m));
  assert(!parse(R"({"text":"teste","s":030})", m));
  assert(!parse(R"({"text":"teste","s":"3"})", m));
  assert(!parse(R"({"text":"teste","text":"duplicado"})", m));
  assert(!parse(R"({"text":"teste","s":3,"s":4})", m));
  assert(!parse(R"({"text":"teste","outro":true})", m));
  assert(!parse(R"({"text":"teste",})", m));
  assert(!parse(R"({"text":"teste"}lixo)", m));
  assert(!parse(R"({"text":15})", m));
  assert(!parse(R"({"text":""})", m));
  assert(!parse(R"({"text":"  "})", m));
  assert(!parse(R"({"text":"\u0000"})", m));
  assert(!parse(R"({"text":"\uD800"})", m));
  assert(!parse(R"({"text":"\uDC00"})", m));
  assert(!parse(R"({"text":"\u007f"})", m));
  assert(!parse("{\"text\":\"\xf0\x80\x80\x80\"}", m)); // UTF-8 overlong
  assert(!parse("{\"text\":\"\xf4\x90\x80\x80\"}", m)); // acima de U+10FFFF
  assert(!parse("{\"text\":\"\xe2\x82\"}", m)); // sequência truncada
  assert(!parse("{\"text\":\"linha\noutra\"}", m));
  assert(!parse(std::string(NOTIFY_BODY_MAX, ' ') + "{}", m));
  assert(!notifyParse(nullptr, 1, m));
  assert(strlen(m.text) == 48 && m.secs == 3); // erros não sobrescrevem o aviso inteiro

  NotifySlot s;
  assert(!s.active() && !s.rateLimited(1));
  assert(parse(R"({"text":"Primeiro","s":5})", m));
  s.replace(m, UINT32_MAX - 1500);
  assert(s.rateLimited(1498) && !s.rateLimited(1499)); // atravessou millis() = 0
  assert(s.active() && !s.tick(1499, true));
  assert(parse(R"({"text":"Segundo","s":3})", m));
  s.replace(m, 1499);
  assert(strcmp(s.text(), "Segundo") == 0);
  assert(!s.tick(4498, true) && s.tick(4499, true) && !s.active());
  s.replace(m, 8000);
  assert(s.tick(8010, false) && !s.active() && !s.tick(8100, true)); // tela ocupada cancela, não enfileira
  s.replace(m, 12000);
  s.clear();
  assert(!s.active() && !s.text()[0] && s.rateLimited(12001)); // revogar chave limpa tela, conserva limite
}
