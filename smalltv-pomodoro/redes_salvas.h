// Redes Wi-Fi conhecidas (EEPROM, vagas PrevWifi): escolha de qual tentar no boot quando a rede atual não conecta.
// Lógica pura, sem Arduino nem SDK, para o sim/redes_salvas_test.cpp rodar a mesma regra que o relógio.
#pragma once
#include <stdint.h>
#include <string.h>

const int SALVAS_MAX = 4;  // vagas que o pick aceita (hoje 3 no app.h: PREVW_N)

// Entre as vagas (nomes[i], "" = vazia) escolhe as que apareceram na varredura, da de sinal mais forte para a mais fraca, no
// máximo cap. Nome repetido na varredura (repetidor, roteador de duas bandas) vale pelo ponto mais forte; nome repetido nas
// vagas conta uma vez só (a primeira); rede oculta não aparece na varredura e por isso nunca é escolhida. Empate: a vaga de
// menor número. ssidOf(i, char[33]) copia o nome da varredura; rssiOf(i) devolve o sinal (maior = mais forte).
// Devolve quantas escolheu; os índices das vagas ficam em out.
template <class S, class R> static int salvasPick(const char nomes[][33], int ns, int nscan, S ssidOf, R rssiOf, uint8_t *out, int cap) {
  if (ns > SALVAS_MAX) ns = SALVAS_MAX;
  int sig[SALVAS_MAX];
  bool vista[SALVAS_MAX];
  char a[33];
  for (int i = 0; i < ns; i++) {
    sig[i] = -32768;
    vista[i] = false;
    bool repetida = false;
    for (int j = 0; j < i; j++)
      if (nomes[j][0] && !strcmp(nomes[i], nomes[j])) repetida = true;
    if (!nomes[i][0] || repetida) continue;
    for (int k = 0; k < nscan; k++) {
      ssidOf(k, a);
      if (!a[0] || strcmp(a, nomes[i])) continue;
      int r = rssiOf(k);
      if (!vista[i] || r > sig[i]) sig[i] = r;
      vista[i] = true;
    }
  }
  int n = 0;
  for (int i = 0; i < ns; i++) {
    if (!vista[i]) continue;
    int at = n;
    while (at > 0 && sig[out[at - 1]] < sig[i]) at--;
    if (at >= cap) continue;
    if (n == cap) n--;
    for (int j = n; j > at; j--) out[j] = out[j - 1];
    out[at] = (uint8_t)i;
    n++;
  }
  return n;
}
