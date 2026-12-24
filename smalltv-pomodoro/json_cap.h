#pragma once
// Alocador com teto de bytes para ArduinoJson 7 (inspirado no BudgetAllocator.h do smalltv-mod, WTFPL v2).
// Mantém 0 B de RAM fixa; impede que um JSON inesperado consuma o heap livre da pilha de rede/Wi-Fi.
#include <ArduinoJson.h>
#include <cstddef>
#include <cstdlib>

struct JsonCapAlloc : ArduinoJson::Allocator {
  static constexpr size_t HDR = alignof(std::max_align_t) >= sizeof(size_t) ? alignof(std::max_align_t) : sizeof(size_t);
  size_t limit, used = 0;
  explicit JsonCapAlloc(size_t maxBytes) : limit(sizeof(void *) > 4 ? maxBytes * 2 : maxBytes) {}
  void *allocate(size_t n) override {
    if (n > limit - used) return nullptr;
    uint8_t *p = (uint8_t *)malloc(HDR + n);
    if (!p) return nullptr;
    *(size_t *)p = n;
    used += n;
    return p + HDR;
  }
  void deallocate(void *ptr) override {
    if (!ptr) return;
    uint8_t *p = (uint8_t *)ptr - HDR;
    used -= *(size_t *)p;
    free(p);
  }
  void *reallocate(void *ptr, size_t n) override {
    if (!ptr) return allocate(n);
    uint8_t *p = (uint8_t *)ptr - HDR;
    size_t old = *(size_t *)p;
    if (n > old && n - old > limit - used) return nullptr;
    uint8_t *m = (uint8_t *)realloc(p, HDR + n);
    if (!m) return nullptr;
    used = used - old + n;
    *(size_t *)m = n;
    return m + HDR;
  }
};
