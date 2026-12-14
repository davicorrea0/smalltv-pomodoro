// Notificação HTTP temporária: só RAM, sem estado, log, backup ou LittleFS.
#include "../app.h"

static char notifyText[49];
static uint8_t notifySecs;  // bit 7: pode aparecer durante a pausa
static uint32_t notifyAt;

bool notifyActive(uint32_t now) {
  return notifyText[0] && (uint32_t)(now - notifyAt) < (uint32_t)(notifySecs & 0x7F) * 1000UL;
}

bool notifyRateLimited(uint32_t now) { return notifyAt && (uint32_t)(now - notifyAt) < 3000UL; }

void notifyClear() {
  if (!notifyText[0]) return;
  memset(notifyText, 0, sizeof notifyText);
  notifySecs = 0;
  viewUntil = 0;
  uiInvalidate();
}

void notifyStart(const char *text, uint8_t secs, bool pause, uint32_t now) {
  memset(notifyText, 0, sizeof notifyText);
  memcpy(notifyText, text, strlen(text) + 1);
  notifySecs = secs | (pause ? 0x80 : 0);
  notifyAt = now ? now : UINT32_MAX;
  uiInvalidate();
}

void notifyTick(uint32_t now) {
  if (!notifyText[0]) {
    if (notifyAt && (uint32_t)(now - notifyAt) >= 3000UL) notifyAt = 0;
    return;
  }
  bool pausa = (notifySecs & 0x80) != 0;
  if (!notifyActive(now) || !telaLivre(true, pausa)) notifyClear();
}

const char *notifyMessage() { return notifyText; }
