#pragma once
#include <stddef.h>
#include <stdint.h>

// Ordem aleatória do álbum sem vetor (0 B de RAM fixa): sorteia entre os outros count - 1 itens, então o que está na
// tela nunca sai de novo em seguida. Sem a garantia de "todos antes de repetir", que custaria 1 byte por item.
template <typename Random>
size_t albumRandomNext(size_t count, size_t current, Random random32) {
  if (count < 2) return 0;
  const uint32_t others = count - 1;
  const uint32_t limit = UINT32_MAX - UINT32_MAX % others;  // descarta o excedente: cada item com o mesmo peso
  uint32_t value;
  do { value = random32(); } while (value >= limit);
  const size_t pick = value % others;
  return pick >= current % count ? pick + 1 : pick;
}
