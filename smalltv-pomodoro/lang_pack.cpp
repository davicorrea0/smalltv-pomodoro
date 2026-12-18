// lang_pack.cpp: leitor do /lang.pack. Sem cache: cada glifo e cada texto é lido do arquivo na hora (18 B e
// até 48 B), com busca binária de poucas leituras de 2 ou 4 bytes. O arquivo fica aberto só com o idioma 6 ativo, e
// tudo o que o pacote aberto usa (arquivo, cabeçalho, sufixo do dia) fica no heap: sem ele, a RAM fixa é um ponteiro.
#include "lang_pack.h"
#include "lang_pack_core.h"
#include <new>

#ifdef ESP8266
#include "src/littlefs/LittleFS.h"  // a cópia do projeto (app.h), não a do core
typedef File LpFile;
static bool lpFOpen(LpFile &f, bool tmp, uint32_t &size) {
  f = LittleFS.open(tmp ? F("/lang.tmp") : F("/lang.pack"), "r");
  if (!f) return false;
  size = f.size();
  return true;
}
static void lpFClose(LpFile &f) {
  if (f) f.close();
}
static bool lpFRead(LpFile &f, uint32_t off, uint8_t *dst, uint16_t n) { return f && f.seek(off) && f.read(dst, n) == n; }
#else  // simulador: o /lang.pack é o arquivo de langPackSimFile (sem ele, não há pacote)
#include <stdio.h>
const char *langPackSimFile = nullptr, *langPackSimTmp = nullptr;
struct LpFile {
  FILE *p = nullptr;
};
static bool lpFOpen(LpFile &f, bool tmp, uint32_t &size) {
  const char *path = tmp ? langPackSimTmp : langPackSimFile;
  f.p = path ? fopen(path, "rb") : nullptr;
  if (!f.p) return false;
  fseek(f.p, 0, SEEK_END);
  size = (uint32_t)ftell(f.p);
  return true;
}
static void lpFClose(LpFile &f) {
  if (f.p) fclose(f.p);
  f.p = nullptr;
}
static bool lpFRead(LpFile &f, uint32_t off, uint8_t *dst, uint16_t n) {
  return f.p && fseek(f.p, off, SEEK_SET) == 0 && fread(dst, 1, n, f.p) == n;
}
#endif

static bool lpRd(void *ctx, uint32_t off, uint8_t *dst, uint16_t n) { return lpFRead(*(LpFile *)ctx, off, dst, n); }

struct LpOpen {
  LpFile f;
  LpHdr h;
  char dsuf[8];  // sufixo do dia ("日"), lido uma vez: a data é desenhada a cada troca de minuto
};
static LpOpen *lp = nullptr;

bool langPackCheckTmp() {
  LpFile f;
  uint32_t size = 0;
  if (!lpFOpen(f, true, size)) return false;
  LpHdr h;
  const bool ok = lpCheck(lpRd, &f, size, h);
  lpFClose(f);
  return ok;
}

bool langPackOpen() {
  langPackClose();
  LpOpen *o = new (std::nothrow) LpOpen();
  if (!o) return false;
  uint32_t size = 0;
  if (!lpFOpen(o->f, false, size) || !lpCheck(lpRd, &o->f, size, o->h)) {
    lpFClose(o->f);
    delete o;
    return false;
  }
  if (!lpText(lpRd, &o->f, o->h, lpFnvC("@DSUF"), o->dsuf, sizeof o->dsuf)) o->dsuf[0] = 0;
  lp = o;
  return true;
}

void langPackClose() {
  if (!lp) return;
  lpFClose(lp->f);
  delete lp;
  lp = nullptr;
}

bool langPackOn() { return lp != nullptr; }

bool langPackText(uint32_t hash, char *dst, size_t n) {
  if (!lp || n < 2) return false;
  if (n > 64) n = 64;
  return lpText(lpRd, &lp->f, lp->h, hash, dst, n);
}

bool langPackGlyph(uint16_t cp, uint8_t *out18) { return lp && lpGlyph(lpRd, &lp->f, lp->h, cp, out18); }
uint8_t langPackOrder() { return lp ? lp->h.ordem : 0; }
const char *langPackCode() { return lp ? lp->h.code : ""; }
const char *langPackDaySuffix() { return lp ? lp->dsuf : ""; }
uint32_t langPackCrc() { return lp ? lp->h.crc : 0; }
