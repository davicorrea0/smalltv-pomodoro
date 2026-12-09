// Registro de queda: o que a memória RTC guarda além da marca e dos segundos ligado (blocos 32-33), e a regra que
// decide, no início seguinte, se houve queda. Sem Arduino: sim/crash_x_test.cpp testa a regra no PC.
//
// Blocos (palavras de 4 bytes, contados como o ESP.rtcUserMemoryRead conta; 0-31 são do eboot):
//   32 marca UPTS, 33 segundos ligado  (diagLoop, 1x/s, e o callback da queda)
//   34 menor heap livre (16 bits altos) e menor maior bloco (16 baixos) desde que ligou, 0xFFFF = sem medida
//      (também 1x/s: vale no watchdog de hardware, que não chama o callback)
//   35 marca CRSX, 36 motivo que o core passou ao callback, 37 chamador e 38 tamanho da última alocação recusada
//      (só o callback grava; o crashLoad apaga a marca em todo início)
// O 40 em diante é da hora (RtcClock) e o 44 em diante fica para a sessão.
//
// abort(), panic, new sem memória (motivo 254) e pilha estourada (253): o core chama o callback com esse motivo e
// depois reinicia como reinício por software, então o início seguinte lê rst = 4 (o mesmo de um reinício pedido).
// Só a marca CRSX separa os dois. A última alocação recusada é do core (umm_last_fail_alloc_*): pode ser anterior à
// queda e já tratada (um GIF que não coube); o painel a mostra como "última alocação recusada", não como causa.
#pragma once
#include <stdint.h>

const uint32_t RTC_CRASH_BLOCK = 32;   // 32 marca, 33 segundos ligado, 34 mínimos
const uint32_t RTC_CRASHX_BLOCK = 35;  // 35 marca, 36 motivo, 37 chamador, 38 tamanho
const uint32_t CRASH_RTC_TAG = 0x55505453;   // "UPTS"
const uint32_t CRASHX_RTC_TAG = 0x58535243;  // "CRSX"
const uint8_t CRASH_STACK_SMASH = 253, CRASH_ABORT = 254;  // REASON_USER_STACK_SMASH, REASON_USER_SWEXCEPTION_RST

struct CrashRtcX { uint32_t tag, reason, failAddr, failSize; };

// Motivo a gravar no registro (0 = não houve queda). rst: rst_info.reason deste início.
inline uint8_t crashReason(uint32_t rst, const CrashRtcX &x) {
  if (rst == 1 || rst == 2 || rst == 3) return (uint8_t)rst;  // watchdog de hardware, exceção, watchdog
  if (rst == 4 && x.tag == CRASHX_RTC_TAG && (x.reason == CRASH_STACK_SMASH || x.reason == CRASH_ABORT))
    return (uint8_t)x.reason;
  return 0;
}

inline uint32_t crashMinsPack(uint32_t heap, uint32_t blk) {
  return (heap > 0xFFFF ? 0xFFFFu : heap) << 16 | (blk > 0xFFFF ? 0xFFFFu : blk);
}
