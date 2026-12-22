// Lógica pura do Wi-Fi (sem Arduino nem SDK), para os testes do sim/ rodarem o mesmo código que o relógio: grupos do
// motivo da desconexão (frase do portal) e conferência da rede escolhida no painel. O plano de reconexão em 11g que dava
// nome a este arquivo saiu na 1.26.10 (issue #250: a troca de modo gravava a flash do SDK a cada volta).
#pragma once
#include <stdint.h>

// Grupos do motivo da última desconexão, para a frase do portal (0 nenhuma, 1 rede não encontrada, 2 senha/segurança,
// 3 associação recusada, 4 sinal perdido ou outro)
inline uint8_t wifiReasonClass(uint8_t r) {
  switch (r) {
    case 0: return 0;
    case 201: return 1;
    case 2: case 14: case 15: case 17: case 18: case 19: case 20: case 21: case 22: case 23: case 24: case 202: case 204: return 2;
    case 4: case 5: case 6: case 7: case 9: case 10: case 11: case 13: case 203: return 3;
    default: return 4;
  }
}

// Rede escolhida no painel: nome de 1 a 32 bytes; senha vazia (rede aberta, como no portal), de 8 a 63 caracteres, ou 64
// dígitos hex (o núcleo trata 64 como a chave já calculada)
inline bool wifiCredOk(const char *ssid, unsigned ssidLen, const char *psk, unsigned pskLen) {
  if (!ssidLen || ssidLen > 32 || !ssid[0]) return false;
  if (!pskLen) return true;
  if (pskLen < 8 || pskLen > 64) return false;
  if (pskLen < 64) return true;
  for (unsigned i = 0; i < 64; i++) {
    char c = psk[i] | 0x20;
    if (!((psk[i] >= '0' && psk[i] <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}

// Potência máxima de TX do Wi-Fi adaptativa por RSSI (unidades de 0,25 dBm: 56 = 14 dBm, 68 = 17 dBm, 82 = 20,5 dBm).
// Faixas de histerese (-58..-56 e -69..-67) evitam oscilar a potência em sinal no limite.
inline uint8_t wifiTargetTpw(int rssi, uint8_t cur) {
  if (rssi >= -55) return 56;
  if (rssi <= -70) return 82;
  if (rssi <= -59 && rssi >= -66) return 68;
  return cur;
}
