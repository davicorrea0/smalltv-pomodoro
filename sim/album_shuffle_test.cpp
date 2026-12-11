#include "../smalltv-pomodoro/album_shuffle.h"
#include <assert.h>
#include <stdio.h>

int main() {
  // o excedente do gerador é descartado (sorteia de novo) e um álbum de 1 item não sorteia
  unsigned draws = 0;
  auto rejectOnce = [&] { return draws++ ? uint32_t{0} : UINT32_MAX; };
  assert(albumRandomNext(3, 0, rejectOnce) == 1 && draws == 2);
  assert(albumRandomNext(1, 0, rejectOnce) == 0 && draws == 2);

  uint32_t seed = 17;
  auto random32 = [&] { return seed = seed * 1664525u + 1013904223u; };
  for (size_t count = 2; count <= 128; ++count) {
    for (size_t current = 0; current < count; ++current) {
      unsigned seen[128] = {};
      for (unsigned i = 0; i < count * 40; ++i) {
        size_t next = albumRandomNext(count, current, random32);
        assert(next < count && next != current);  // nunca repete o que está na tela
        seen[next]++;
      }
      for (size_t i = 0; i < count; ++i) assert(i == current || seen[i]);  // todos os outros saem
    }
  }
  assert(albumRandomNext(4, 9, random32) < 4);  // índice antigo maior que a lista (lista encolheu): continua válido
  puts("Álbum aleatório: nunca repete o item da tela, todos os outros saem, de 2 a 128 itens");
}
