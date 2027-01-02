// Brilho noturno 0 = tela apagada. Quando algo precisa ser visto (aviso, comando, OTA, portal), acende neste brilho mínimo útil.
#pragma once
#include <stdint.h>
#define NIGHT_WAKE_BRI 10

// until: millis() em que a tela acesa à força termina (0 = não há); now: millis() atual (cálculo com sinal, sem estourar na virada)
inline bool wakeAtivo(uint32_t until, uint32_t now) { return until && (int32_t)(now - until) < 0; }

// b: brilho pedido (já o noturno, se for noite); acordar: algo precisa ser visto agora
inline int briEfetivo(int b, bool acordar) { return b <= 0 && acordar ? NIGHT_WAKE_BRI : b; }

// Etapa da noite: 0 = dia, 1 = brilho noturno e cor quente, 2 = tela apagada (a partir de offHour). Tudo em minutos do dia; a noite
// pode cruzar a meia-noite. Hora de apagar até 4 h antes do início (pôr do sol tardio no verão): a noite já começa apagada.
// Fora disso, hora que não cai na noite não apaga
inline uint8_t nightStage(int cur, int start, int end, bool offOn, uint8_t offHour) {
  if (start == end) return 0;
  int len = (end - start + 1440) % 1440, pos = (cur - start + 1440) % 1440;
  if (pos >= len) return 0;
  if (!offOn) return 1;
  int off = (offHour * 60 - start + 1440) % 1440;
  if (off < len) return pos >= off ? 2 : 1;
  return 1440 - off <= 240 ? 2 : 1;
}
