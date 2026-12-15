// Regras da sessão do Pomodoro na memória RTC (smalltv-pomodoro/sessao_rtc.h).
#include <cstdio>
#include <cstring>
#include "../smalltv-pomodoro/sessao_rtc.h"

static int falhas = 0;
static void conf(bool ok, const char *o) {
  if (!ok) { std::printf("sessao_rtc: FALHOU %s\n", o); falhas++; }
}

int main() {
  const uint32_t CAL = 4096 * 6;  // 6 µs por tick, como a RTC do ESP8266 (~6,1)
  const uint32_t T0 = 1000000;
  uint32_t left = 0;
  // foco andando, 3 s de reinício: volta com 3 s a menos
  SessionRtc s = sessionRtcMake(1, true, 2, 2, 25 * 60000u, 600000u, T0);
  conf(sessionRtcRestore(s, 4, T0 + 500000, CAL, &left) && left == 597000u, "reinício por software tira o tempo parado");
  // pausado: o tempo que falta não muda
  SessionRtc p = sessionRtcMake(2, false, 2, 2, 5 * 60000u, 120000u, T0);
  conf(sessionRtcRestore(p, 4, T0 + 5000000, CAL, &left) && left == 120000u, "pausado não perde tempo");
  // travamentos também voltam
  for (uint32_t r = 1; r <= 3; r++) conf(sessionRtcRestore(s, r, T0 + 1000, CAL, &left), "watchdog e exceção voltam");
  // tomada, economia, reinício por fora: não voltam
  const uint32_t nao[] = {0, 5, 6, 7};
  for (uint32_t r : nao) conf(!sessionRtcRestore(s, r, T0 + 1000, CAL, &left), "tomada e outros não voltam");
  // acabou durante o reinício: 1 ms, para terminar pelo caminho normal
  SessionRtc f = sessionRtcMake(1, true, 0, 0, 25 * 60000u, 2000u, T0);
  conf(sessionRtcRestore(f, 4, T0 + 1000000, CAL, &left) && left == 1u, "fase vencida termina no primeiro passo");
  // parado há mais de 10 min: não volta
  conf(!sessionRtcRestore(p, 4, T0 + 100000001u, CAL, &left), "mais de 10 min não volta");
  conf(sessionRtcRestore(p, 4, T0 + 99000000u, CAL, &left), "menos de 10 min volta");
  // ticks que voltaram para trás (outra ligação): diferença enorme, não volta
  conf(!sessionRtcRestore(p, 4, T0 - 10, CAL, &left), "ticks para trás");
  // checksum, marca e campos fora da faixa
  SessionRtc x = s; x.remainingMs++;
  conf(!sessionRtcRestore(x, 4, T0, CAL, &left), "checksum pega mudança");
  x = s; x.magic = 0; x.chk = sessionRtcChk(x);
  conf(!sessionRtcRestore(x, 4, T0, CAL, &left), "sem marca");
  conf(!sessionRtcRestore(sessionRtcMake(0, true, 0, 0, 60000, 1000, T0), 4, T0, CAL, &left), "fase parada não grava");
  conf(!sessionRtcRestore(sessionRtcMake(4, true, 0, 0, 60000, 1000, T0), 4, T0, CAL, &left), "fase desconhecida");
  conf(!sessionRtcRestore(sessionRtcMake(1, true, 0, 0, 60000, 70000, T0), 4, T0, CAL, &left), "falta mais que o total");
  conf(!sessionRtcRestore(sessionRtcMake(1, true, 0, 0, 100 * 60000u, 1000, T0), 4, T0, CAL, &left), "fase acima de 99 min");
  conf(!sessionRtcRestore(sessionRtcMake(1, true, 0, 0, 60000, 0, T0), 4, T0, CAL, &left), "nada faltando");
  conf(!sessionRtcRestore(s, 4, T0, 0, &left), "sem calibração da RTC");
  // lixo da memória (tomada): nunca passa
  unsigned ok = 0;
  uint32_t seed = 12345;
  for (int i = 0; i < 100000; i++) {
    SessionRtc g;
    uint8_t *b = (uint8_t *)&g;
    for (unsigned k = 0; k < sizeof g; k++) { seed = seed * 1103515245u + 12345u; b[k] = seed >> 16; }
    if (sessionRtcRestore(g, 4, g.ticks, CAL, &left)) ok++;
  }
  conf(ok == 0, "lixo aleatório não vira sessão");
  if (falhas) return 1;
  std::printf("sessao_rtc: ok (volta depois de reinício e travamento, não depois da tomada; tempo parado descontado; 10 min; 100 mil lixos recusados)\n");
  return 0;
}
