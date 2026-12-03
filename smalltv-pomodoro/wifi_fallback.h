// Plano de reconexão do boot quando a rede salva não conecta (issue #250: roteadores novos, como o UniFi U7). Lógica pura,
// sem Arduino nem SDK, para o sim/wifi_fallback_test.cpp rodar a mesma tabela que o relógio.
// O SDK do ESP8266 (NONOS) às vezes se atrapalha com os elementos 11n/HE dos beacons e com o handshake de roteadores recentes;
// o contorno conhecido é fixar o modo do rádio em 11g. Nunca mexe na exigência de WPA (wifiHarden): só no modo do rádio e no
// canal/BSSID guardados.
#pragma once
#include <stdint.h>

// Passos depois que o caminho normal (connectStored) falhou. O número também vai para boot.wf (4 a 6, ver bootWifiPath).
enum WifiStep : uint8_t {
  WS_G_HINT = 4,  // rádio em 11g, com o canal e o BSSID guardados
  WS_G_SCAN = 5,  // rádio em 11g, varrendo os canais
  WS_N_SCAN = 6,  // volta ao modo de fábrica (11n), varrendo: só quando o 11g lembrado deixou de funcionar
};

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

// Escreve em out (3 posições) a ordem dos passos e devolve quantos são.
//  gNow: o rádio já está em 11g (modo lembrado da última vez que funcionou)
//  hasHint: há canal e BSSID guardados para esta rede
// Vale para qualquer motivo, também "rede não encontrada" (201): foi o que o usuário da #250 viu com a rede no ar.
inline uint8_t wifiFallbackPlan(bool gNow, bool hasHint, uint8_t out[3]) {
  uint8_t n = 0;
  if (gNow) {
    out[n++] = WS_N_SCAN;  // o 11g lembrado já falhou no caminho normal: tenta o modo de fábrica antes de desistir
  } else {
    if (hasHint) out[n++] = WS_G_HINT;
    out[n++] = WS_G_SCAN;
  }
  return n;
}
