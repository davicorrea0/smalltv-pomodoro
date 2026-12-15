// Lógica pura do Wi-Fi (smalltv-pomodoro/wifi_fallback.h): grupos do motivo da desconexão (frase do portal) e a rede
// escolhida no painel. O plano de reconexão em 11g saiu na 1.26.10 (issue #250). g++ comum.
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include "../smalltv-pomodoro/wifi_fallback.h"

int main() {
  // rede escolhida no painel
  assert(wifiCredOk("casa", 4, "", 0) && wifiCredOk("casa", 4, "12345678", 8) && !wifiCredOk("", 0, "12345678", 8) && !wifiCredOk("casa", 4, "1234567", 7));
  char h[66]; for (int i = 0; i < 65; i++) h[i] = 'a'; h[65] = 0;
  assert(wifiCredOk("casa", 4, h, 63) && wifiCredOk("casa", 4, h, 64) && !wifiCredOk("casa", 4, h, 65) && !wifiCredOk(h, 33, "", 0));
  h[10] = 'z'; assert(!wifiCredOk("casa", 4, h, 64) && wifiCredOk("casa", 4, h, 63));
  // grupos do motivo (frase do portal)
  assert(wifiReasonClass(0) == 0 && wifiReasonClass(201) == 1);
  for (uint8_t r : {2, 14, 15, 17, 18, 19, 20, 21, 22, 23, 24, 202, 204}) assert(wifiReasonClass(r) == 2);
  for (uint8_t r : {4, 5, 6, 7, 9, 10, 11, 13, 203}) assert(wifiReasonClass(r) == 3);
  for (uint8_t r : {1, 3, 8, 200, 99}) assert(wifiReasonClass(r) == 4);
  puts("wifi_fallback: rede do painel e grupos de motivo ok");
  return 0;
}
