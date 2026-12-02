// Plano de reconexão do boot (smalltv-pomodoro/wifi_fallback.h, issue #250): a tabela que o relógio usa depois que o
// caminho normal falhou, e os grupos de motivo da desconexão. Lógica pura, g++ comum.
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include "../smalltv-pomodoro/wifi_fallback.h"

static uint8_t plan(bool g, bool hint, uint8_t reason, uint8_t out[3]) { return wifiFallbackPlan(g, hint, reason, out); }

int main() {
  uint8_t p[3];
  // rede não apareceu na varredura (NO_AP_FOUND): outro modo não ajuda, nenhum passo (o portal abre como na 1.26.5)
  assert(plan(false, true, 201, p) == 0 && plan(false, false, 201, p) == 0 && plan(true, true, 201, p) == 0);
  // handshake, autenticação, associação, sem evento algum (0) e sinal perdido: 11g com o canal guardado, depois 11g varrendo
  const uint8_t motivos[] = {0, 2, 4, 14, 15, 17, 200, 202, 203, 204, 1, 8, 23, 24};
  for (uint8_t r : motivos) {
    assert(plan(false, true, r, p) == 2 && p[0] == WS_G_HINT && p[1] == WS_G_SCAN);
    assert(plan(false, false, r, p) == 1 && p[0] == WS_G_SCAN);  // sem canal guardado, não há o passo com canal
    assert(plan(true, true, r, p) == 1 && p[0] == WS_N_SCAN);   // o 11g lembrado falhou: tenta o modo de fábrica
    assert(plan(true, false, r, p) == 1 && p[0] == WS_N_SCAN);
  }
  // o plano nunca passa de 3 passos e nunca repete o 11g quando já está em 11g
  for (int g = 0; g < 2; g++) for (int h = 0; h < 2; h++) for (int r = 0; r < 256; r++) {
    uint8_t n = plan(g, h, r, p);
    assert(n <= 3);
    for (uint8_t i = 0; i < n; i++) { assert(p[i] >= WS_G_HINT && p[i] <= WS_N_SCAN); assert(!(g && p[i] != WS_N_SCAN)); assert(!(p[i] == WS_G_HINT && !h)); }
  }
  // os passos cabem em boot.wf (3 bits + o bit 8 do "conectou pelo IP"), sem colidir com os caminhos 0 a 3
  assert(WS_G_HINT == 4 && WS_G_SCAN == 5 && WS_N_SCAN == 6);
  // grupos do motivo (frase do portal)
  assert(wifiReasonClass(0) == 0 && wifiReasonClass(201) == 1);
  for (uint8_t r : {2, 14, 15, 17, 18, 19, 20, 21, 22, 23, 24, 202, 204}) assert(wifiReasonClass(r) == 2);
  for (uint8_t r : {4, 5, 6, 7, 9, 10, 11, 13, 203}) assert(wifiReasonClass(r) == 3);
  for (uint8_t r : {1, 3, 8, 200, 99}) assert(wifiReasonClass(r) == 4);
  puts("wifi_fallback: plano 11g (com e sem canal guardado), volta ao 11n, sem passo para rede ausente, grupos de motivo ok");
  return 0;
}
