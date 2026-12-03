// Plano de reconexão do boot (smalltv-pomodoro/wifi_fallback.h, issue #250): a tabela que o relógio usa depois que o
// caminho normal falhou, e os grupos de motivo da desconexão. Lógica pura, g++ comum.
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include "../smalltv-pomodoro/wifi_fallback.h"

static uint8_t plan(bool g, bool hint, uint8_t out[3]) { return wifiFallbackPlan(g, hint, out); }

int main() {
  uint8_t p[3];
  // 11g com o canal guardado, depois 11g varrendo (qualquer motivo, também o 201 da #250)
  assert(plan(false, true, p) == 2 && p[0] == WS_G_HINT && p[1] == WS_G_SCAN);
  assert(plan(false, false, p) == 1 && p[0] == WS_G_SCAN);  // sem canal guardado, não há o passo com canal
  assert(plan(true, true, p) == 1 && p[0] == WS_N_SCAN);   // o 11g lembrado falhou: tenta o modo de fábrica
  assert(plan(true, false, p) == 1 && p[0] == WS_N_SCAN);
  // os passos cabem em boot.wf (3 bits + o bit 8 do "conectou pelo IP"), sem colidir com os caminhos 0 a 3
  assert(WS_G_HINT == 4 && WS_G_SCAN == 5 && WS_N_SCAN == 6);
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
  puts("wifi_fallback: plano 11g (com e sem canal guardado), volta ao 11n, também para rede não encontrada, grupos de motivo ok");
  return 0;
}
