// Custo de um pacote: pixels escritos por quadro (media e pior) em 300 quadros de 100 ms com uma virada de minuto,
// divididos pelo desenho completo (a medida do #114/#98). Usado por custo_miniapp.cpp e por previa_miniapp.cpp "-".
// A tela precisa contar em "escritos" cada pixel desenhado; o pacote ja deve estar carregado.
#pragma once
#include "../smalltv-pomodoro/appdata.h"
#include "../smalltv-pomodoro/facepack.h"

struct Custo { long cheio; double medio, pior; };

template <class T> Custo medirCusto(T &tela, UiState st) {
  tela.escritos = 0;
  facePackRender(st, true);
  Custo c = {tela.escritos, 0, 0};
  const int quadros = 300, min0 = st.now.tm_min;
  st.now.tm_sec = 0;
  for (int k = 0; k < quadros; k++) {
    st.ms += 100;
    st.now.tm_sec = (k / 10) % 60;
    if (k == 150) st.now.tm_min = (min0 + 1) % 60;  // virada de minuto no meio
    appDataExpire(st.ms);
    tela.escritos = 0;
    facePackRender(st, false);
    double r = c.cheio ? (double)tela.escritos / c.cheio : 0;
    c.medio += r / quadros;
    if (r > c.pior) c.pior = r;
  }
  return c;
}
