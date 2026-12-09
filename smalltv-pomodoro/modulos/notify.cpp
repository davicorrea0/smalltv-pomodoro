// Notificação HTTP temporária: só RAM, sem estado, log, backup ou LittleFS.
#include "../app.h"

static char notifyText[NOTIFY_TEXT_MAX + 1];
static uint8_t notifySecs;  // bit 7: pausa; bit 6: cartão grande; bits 0 a 5: segundos
static uint32_t notifyAt;

bool notifyActive(uint32_t now) {
  return notifyText[0] && (uint32_t)(now - notifyAt) < (uint32_t)(notifySecs & 0x3F) * 1000UL;
}

bool notifyRateLimited(uint32_t now) { return notifyAt && (uint32_t)(now - notifyAt) < 3000UL; }

void notifyClear() {
  if (!notifyText[0]) return;
  memset(notifyText, 0, sizeof notifyText);
  notifySecs = 0;
  uiInvalidate();
}

void notifyStart(const char *text, uint8_t secs, bool pause, bool large, uint32_t now) {
  if (notifyText[0] && !large) uiInvalidate();  // pode descobrir parte do cartão anterior
  memset(notifyText, 0, sizeof notifyText);
  memcpy(notifyText, text, strlen(text) + 1);
  notifySecs = secs | (pause ? 0x80 : 0) | (large ? 0x40 : 0);
  notifyAt = now ? now : UINT32_MAX;
}

void notifyTick(uint32_t now) {
  if (!notifyText[0]) {
    if (notifyAt && (uint32_t)(now - notifyAt) >= 3000UL) notifyAt = 0;
    return;
  }
  bool pausa = (notifySecs & 0x80) != 0;
  if (!notifyActive(now) || !telaLivre(false, pausa)) notifyClear();
}

const char *notifyMessage() { return notifyText; }
static bool notifyLarge() { return (notifySecs & 0x40) != 0; }
static uint32_t notifyAge(uint32_t now) { return now - notifyAt; }
static uint32_t notifyLeft(uint32_t now) {
  return (uint32_t)(notifySecs & 0x3F) * 1000UL - notifyAge(now);  // chamado apenas com o aviso ativo
}
