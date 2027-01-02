// Brilho noturno 0 = tela apagada. Quando algo precisa ser visto (aviso, comando, OTA, portal), acende neste brilho mínimo útil.
#pragma once
#include <stdint.h>
#define NIGHT_WAKE_BRI 10

// until: millis() em que a tela acesa à força termina (0 = não há); now: millis() atual (cálculo com sinal, sem estourar na virada)
inline bool wakeAtivo(uint32_t until, uint32_t now) { return until && (int32_t)(now - until) < 0; }

// b: brilho pedido (já o noturno, se for noite); acordar: algo precisa ser visto agora
inline int briEfetivo(int b, bool acordar) { return b <= 0 && acordar ? NIGHT_WAKE_BRI : b; }

// Estágio do horário noturno: 0 = dia, 1 = noite (brilho noturno + cor quente), 2 = noite com tela desligada após offHour
inline uint8_t nightStage(int curMin, int startMin, int endMin, bool offOn, uint8_t offHour) {
  if (startMin == endMin) return 0;
  int nightLen = (endMin - startMin + 1440) % 1440;
  int posCur = (curMin - startMin + 1440) % 1440;
  if (posCur >= nightLen) return 0;
  if (!offOn) return 1;
  int posOff = ((int)offHour * 60 - startMin + 1440) % 1440;
  if (posOff < nightLen) return posCur >= posOff ? 2 : 1;
  return (1440 - posOff < 240) ? 2 : 1;  // pôr do sol após offHour (verão em alta latitude) -> já desligado
}
