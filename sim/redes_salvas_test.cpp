// Escolha das redes conhecidas no boot (smalltv-pomodoro/redes_salvas.h): só as que apareceram na varredura, da de sinal mais
// forte para a mais fraca, no máximo cap; nome repetido na varredura vale pelo ponto mais forte; oculta nunca é escolhida.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
#include <string>
#include "../smalltv-pomodoro/redes_salvas.h"

struct Ponto { const char *nome; int rssi; };
static int pick(const char (*nomes)[33], int ns, std::vector<Ponto> v, uint8_t *out, int cap) {
  return salvasPick(nomes, ns, (int)v.size(), [&](int i, char *d) { strncpy(d, v[i].nome, 32); d[32] = 0; }, [&](int i) { return v[i].rssi; }, out, cap);
}

int main() {
  char n[3][33] = {"casa", "trabalho", "celular"};
  uint8_t o[4];
  // nenhuma no ar: nada a tentar
  assert(pick(n, 3, {{"vizinho", -40}}, o, 2) == 0);
  assert(pick(n, 3, {}, o, 2) == 0);
  // ordem pelo sinal, não pela vaga
  assert(pick(n, 3, {{"casa", -80}, {"celular", -50}, {"trabalho", -65}}, o, 3) == 3 && o[0] == 2 && o[1] == 1 && o[2] == 0);
  // no máximo cap (duas tentativas): ficam as duas mais fortes
  assert(pick(n, 3, {{"casa", -80}, {"celular", -50}, {"trabalho", -65}}, o, 2) == 2 && o[0] == 2 && o[1] == 1);
  // só as que apareceram (a oculta não aparece e não é tentada)
  assert(pick(n, 3, {{"celular", -70}, {"vizinho", -30}}, o, 2) == 1 && o[0] == 2);
  // a mesma rede em dois pontos (repetidor): vale o mais forte
  assert(pick(n, 3, {{"casa", -85}, {"trabalho", -70}, {"casa", -55}}, o, 2) == 2 && o[0] == 0 && o[1] == 1);
  // empate: a vaga de menor número primeiro
  assert(pick(n, 3, {{"celular", -60}, {"casa", -60}}, o, 2) == 2 && o[0] == 0 && o[1] == 2);
  // vaga vazia e nome repetido nas vagas (conta uma vez só)
  char r[3][33] = {"casa", "", "casa"};
  assert(pick(r, 3, {{"casa", -50}}, o, 3) == 1 && o[0] == 0);
  char v[3][33] = {"", "", ""};
  assert(pick(v, 3, {{"casa", -50}}, o, 3) == 0);
  // nome da varredura vazio (rede oculta) nunca casa com vaga nenhuma
  assert(pick(n, 3, {{"", -30}}, o, 2) == 0);
  // mais vagas do que o pick aceita: ignora o excesso, sem estourar
  char g[6][33] = {"a", "b", "c", "d", "e", "f"};
  assert(pick(g, 6, {{"a", -50}, {"f", -10}, {"d", -20}}, o, 4) == 2 && o[0] == 3 && o[1] == 0);
  puts("redes_salvas: so as que aparecem, por sinal, no maximo cap, repetidas e ocultas ok");
  return 0;
}
