// Regra do registro de queda (smalltv-pomodoro/crash_x.h): quando um início conta como queda.
#include <cstdio>
#include "../smalltv-pomodoro/crash_x.h"

static int falhas = 0;
static void conf(bool ok, const char *o) {
  if (!ok) { std::printf("crash_x: FALHOU %s\n", o); falhas++; }
}

int main() {
  const CrashRtcX vazio = {0, 0, 0, 0};
  const CrashRtcX abort = {CRASHX_RTC_TAG, CRASH_ABORT, 0x40212345, 4096};
  const CrashRtcX pilha = {CRASHX_RTC_TAG, CRASH_STACK_SMASH, 0, 0};
  const CrashRtcX excecao = {CRASHX_RTC_TAG, 2, 0, 0};
  const CrashRtcX lixo = {0xDEADBEEF, CRASH_ABORT, 1, 2};
  const CrashRtcX marcaSemMotivo = {CRASHX_RTC_TAG, 0, 0, 0};
  // watchdog de hardware, exceção e watchdog contam sempre, com ou sem a marca
  for (uint32_t r = 1; r <= 3; r++) {
    conf(crashReason(r, vazio) == r, "1-3 sem marca");
    conf(crashReason(r, abort) == r, "1-3 vence a marca");
  }
  // abort e pilha: o início seguinte é rst 4, e só a marca separa de um reinício pedido
  conf(crashReason(4, abort) == CRASH_ABORT, "abort");
  conf(crashReason(4, pilha) == CRASH_STACK_SMASH, "pilha estourada");
  conf(crashReason(4, vazio) == 0, "reinício pedido (atualização, ajuste, comando)");
  conf(crashReason(4, lixo) == 0, "lixo na RTC depois da tomada");
  conf(crashReason(4, excecao) == 0, "marca de exceção com rst 4 não vira queda");
  conf(crashReason(4, marcaSemMotivo) == 0, "marca sem motivo");
  // ligado na tomada, saída da economia e reinício por fora nunca contam
  const uint32_t outros[] = {0, 5, 6, 253, 254};
  for (uint32_t r : outros) conf(crashReason(r, abort) == 0, "outros motivos do rst");
  // mínimos: 16 bits cada, saturam
  conf(crashMinsPack(30744, 30024) == (30744u << 16 | 30024u), "mínimos");
  conf(crashMinsPack(0xFFFFFFFF, 0xFFFFFFFF) == 0xFFFFFFFFu, "sem medida");
  conf(crashMinsPack(70000, 5) >> 16 == 0xFFFF, "satura");
  if (falhas) return 1;
  std::printf("crash_x: ok (abort e pilha só com a marca CRSX e rst 4; 1-3 sempre; reinício pedido e lixo não contam)\n");
  return 0;
}
