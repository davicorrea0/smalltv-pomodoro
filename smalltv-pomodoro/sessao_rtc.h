// Sessão do Pomodoro que passa por um reinício por software ou por um travamento: a fase, o tempo que falta e os
// focos do ciclo ficam na memória RTC (blocos 44-49), que o reinício não apaga. Tirar da tomada apaga a RTC e o
// reinício é "ligado na tomada": aí a sessão não volta, de propósito. Sem Arduino: sim/sessao_rtc_test.cpp testa.
//
// O tempo parado no reinício é medido pelo próprio relógio da RTC (ticks de system_get_rtc_time, que contam durante
// o reinício; cal = período do tick em µs, Q12, como no RtcClock da hora). Com a fase andando, esse tempo sai do que
// falta; parada há mais de 10 min (ou se os ticks não fecham), a sessão é descartada.
#pragma once
#include <stdint.h>

const uint32_t RTC_SESSION_BLOCK = 44;          // 44-49 (24 bytes); 40-43 são da hora (RtcClock)
const uint32_t SESSION_RTC_MAGIC = 0x504F4D53;  // "POMS"
const uint32_t SESSION_RTC_MAX_US = 600000000u; // 10 min parado: depois disso a sessão não volta
const uint32_t SESSION_PHASE_MAX_MS = 99u * 60000u;

struct SessionRtc {
  uint32_t magic;
  uint8_t phase, running, cycleDone, sessionFoci;  // phase: 1 foco, 2 pausa, 3 pausa longa (0 = parado, não grava)
  uint32_t totalMs, remainingMs, ticks, chk;
};
static_assert(sizeof(SessionRtc) == 24, "a sessão na RTC mudou de tamanho");

inline uint32_t sessionRtcChk(const SessionRtc &s) {
  uint32_t h = 2166136261u;
  const uint8_t *p = (const uint8_t *)&s;
  for (unsigned i = 0; i < sizeof s - sizeof s.chk; i++) h = (h ^ p[i]) * 16777619u;
  return h ^ 0x9E3779B9u;
}

inline SessionRtc sessionRtcMake(uint8_t phase, bool running, uint8_t cycleDone, uint8_t foci, uint32_t totalMs,
                                 uint32_t remainingMs, uint32_t ticks) {
  SessionRtc s = {SESSION_RTC_MAGIC, phase, (uint8_t)(running ? 1 : 0), cycleDone, foci, totalMs, remainingMs, ticks, 0};
  s.chk = sessionRtcChk(s);
  return s;
}

// Motivos de reinício em que a sessão volta: 1 watchdog de hardware, 2 exceção, 3 watchdog, 4 reinício por software
// (atualização, ajuste, comando, abort). 0 ligado na tomada, 5 saída da economia e 6 reinício por fora: não volta.
inline bool sessionRtcReason(uint32_t rst) { return rst >= 1 && rst <= 4; }

// Confere o registro e devolve em *left o que falta agora (já sem o tempo parado, se a fase andava). false: não volta.
inline bool sessionRtcRestore(const SessionRtc &s, uint32_t rst, uint32_t nowTicks, uint32_t cal, uint32_t *left) {
  if (!sessionRtcReason(rst) || s.magic != SESSION_RTC_MAGIC || s.chk != sessionRtcChk(s) || !cal) return false;
  if (s.phase < 1 || s.phase > 3 || s.running > 1 || !s.totalMs || s.totalMs > SESSION_PHASE_MAX_MS) return false;
  if (!s.remainingMs || s.remainingMs > s.totalMs) return false;
  uint64_t us = ((uint64_t)(uint32_t)(nowTicks - s.ticks) * cal) >> 12;
  if (us > SESSION_RTC_MAX_US) return false;
  uint32_t r = s.remainingMs;
  if (s.running) {
    uint32_t ms = (uint32_t)(us / 1000u);
    r = ms >= r ? 1 : r - ms;  // acabou durante o reinício: termina no primeiro passo, pelo caminho normal
  }
  *left = r;
  return true;
}
