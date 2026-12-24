// Montagem e recuperação automática do LittleFS (storage_stats.cpp) + contratos de /rec/wipe e /api/panel:
//  1. 4M2M saudável com marca FS2A: não formata e remove /live.tmp e /live.jpg;
//  2. 4M2M com marca FS2A e begin() falhando (volta de outro firmware): formata, recria pastas, marca pend=1 e NÃO lê 0x100000;
//  3. 4M2M com marca FS2A e usedBytes > totalBytes (corrompido, ex.: smalltv-mod): não apaga /live.*, salva Keep válido (descarta arquivos corrompidos), formata, restaura e marca pend=1;
//  4. Migração 4M3M -> 4M2M (sem marca): lê Keep do FS antigo (0x100000), formata, restaura e grava marca;
//  5. Falha em format(): fsOk = false, não grava marca na EEPROM e não entra em loop.
// Uso: node sim/fs_mount_test.cjs saida.cpp; depois g++ -std=c++17 saida.cpp.
const fs = require('fs'), path = require('path');
const source = require('./fonte.cjs');
const out = process.argv[2];
if (!out) throw Error('saida.cpp obrigatoria');

function fn(sig) {
  const a = source.indexOf(sig), b = source.indexOf('\n}', a);
  if (a < 0 || b < 0) throw Error('nao achei: ' + sig);
  return source.slice(a, b + 2);
}

// Contratos do /rec/wipe e do /api/panel
{
  const a = source.indexOf('server.on("/rec/wipe", HTTP_POST'), b = source.indexOf('\n  });', a);
  if (a < 0 || b < 0) throw Error('/rec/wipe esperado');
  const wipe = source.slice(a, b);
  if (wipe.includes('if (fsOk)')) throw Error('/rec/wipe nao pode depender de fsOk para formatar');
  if (!wipe.includes('LittleFS.end();') || !wipe.includes('LittleFS.format();'))
    throw Error('/rec/wipe deve chamar LittleFS.end() e LittleFS.format()');
  if (!wipe.includes('fsLayout2() && fmtOk'))
    throw Error('/rec/wipe so pode gravar FS_MAGIC quando a formatacao der certo');
}
{
  const purge = fn('static void purgeOldPanels(');
  if (!purge.includes('LittleFS.remove("/www/" + n);')) throw Error('purgeOldPanels deve remover painéis antigos de /www');
  if (!purge.includes('dir.isDirectory()') || !purge.includes('if (!removed) break;'))
    throw Error('purgeOldPanels deve ignorar subpastas e parar quando nenhuma entrada puder ser removida');
  const up = fn('static void handlePanelUpload() {');
  const rm = up.indexOf('purgeOldPanels('), op = up.indexOf('LittleFS.open(F("/www/_novo"), "w")');
  if (rm < 0 || op < 0 || rm > op) throw Error('handlePanelUpload deve limpar /www antes de abrir /www/_novo');
  const a = source.indexOf('server.on(F("/api/panel"), HTTP_POST'), b = source.indexOf('\n  }, handlePanelUpload);', a);
  if (a < 0 || b < 0) throw Error('/api/panel esperado');
  const api = source.slice(a, b);
  for (const s of ['500', 'Memoria indisponivel', '507', 'Memoria cheia', '400', 'Painel invalido'])
    if (!api.includes(s)) throw Error('/api/panel: faltou ' + s);
}

const sessoes = fs.readFileSync(path.join(__dirname, '../smalltv-pomodoro/sessoes.h'), 'utf8')
  .split('\n').filter(l => !l.startsWith('#pragma once') && !l.startsWith('#include ')).join('\n');
const appsKey = fn('static bool appsKeyOk(const char *k, size_t n) {');
const keepValid = fn('static bool keepValid(const char *path, const uint8_t *data, size_t len) {');
const fsMount = fn('void fsMount() {');

fs.writeFileSync(out, `#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cassert>
#include <map>
#include <memory>
#include <new>
#include <string>
#include <vector>
#include <algorithm>
#define F(s) (s)
#define PSTR(s) (s)
struct String : std::string { using std::string::string; String(const std::string &s) : std::string(s) {} };
static const char *tr(const char *pt, const char *, const char *) { return pt; }
static void message(const char *, const char *, const char *) {}

${sessoes}
${appsKey}

struct StatsHead { uint32_t magic; uint16_t lastDay, best; uint32_t total; };
const uint32_t STATS_MAGIC = 0x544F4D31;
const uint16_t STATS_DAYS = 371;
struct FsMark { uint32_t magic; uint8_t pend; };
const uint32_t FS_MAGIC = 0x46533241;
const int FS_OFF = 433;
static FsMark fsMark = {0, 0};
static bool fsOk = false;
static bool layout2 = true;
static bool fsLayout2() { return layout2; }

static FsMark eeMark = {0, 0};
static int eeCommits = 0;
struct {
  void get(int off, FsMark &m) { assert(off == FS_OFF); m = eeMark; }
  void put(int off, const FsMark &m) { assert(off == FS_OFF); eeMark = m; }
  void commit() { eeCommits++; }
} EEPROM;

struct LittleFSConfig {
  bool autoFmt = true;
  void setAutoFormat(bool v) { autoFmt = v; }
};
struct FSInfo { size_t usedBytes = 0, totalBytes = 0; };
struct File {
  std::vector<uint8_t> *d = nullptr;
  size_t pos = 0;
  operator bool() const { return d != nullptr; }
  size_t size() const { return d->size(); }
  size_t read(uint8_t *b, size_t n) {
    size_t r = std::min(n, d->size() - pos);
    if (r) memcpy(b, d->data() + pos, r);
    pos += r;
    return r;
  }
  size_t write(const uint8_t *b, size_t n) {
    if (pos + n > d->size()) d->resize(pos + n);
    if (n) memcpy(d->data() + pos, b, n);
    pos += n;
    return n;
  }
  void close() { d = nullptr; }
};

namespace littlefs_impl {
struct LittleFSImpl { LittleFSImpl(uint32_t, uint32_t, int, int, int) {} };
}
struct FSImplPtr {
  explicit FSImplPtr(littlefs_impl::LittleFSImpl *p) { delete p; }
};

using Disk = std::map<std::string, std::vector<uint8_t>>;
static Disk curDisk, oldDisk;
static bool curBegin = true, curInfo = true, curFormat = true, oldBegin = true;
static size_t curUsed = 0, curTotal = 2072576;
static int curBeginCalls = 0, curFormatCalls = 0, curEndCalls = 0, curRemoveBeforeFormat = 0, oldBeginCalls = 0;
static std::vector<std::string> createdDirs;

struct FS {
  Disk *d;
  bool isOld;
  FS() : d(&curDisk), isOld(false) {}
  explicit FS(FSImplPtr) : d(&oldDisk), isOld(true) {}
  void setConfig(const LittleFSConfig &c) { assert(!c.autoFmt); }
  bool begin() {
    if (isOld) { oldBeginCalls++; return oldBegin; }
    curBeginCalls++;
    return curBegin;
  }
  void end() { if (!isOld) curEndCalls++; }
  bool info(FSInfo &fi) {
    if (!curInfo) return false;
    fi.usedBytes = curUsed;
    fi.totalBytes = curTotal;
    return true;
  }
  bool format() {
    curFormatCalls++;
    if (!curFormat) return false;
    curDisk.clear();
    curBegin = true;
    curInfo = true;
    curUsed = 0;
    return true;
  }
  File open(const char *p, const char *m) {
    File f;
    if (!isOld && m[0] == 'w') { (*d)[p].clear(); f.d = &(*d)[p]; return f; }
    auto it = d->find(p);
    if (it == d->end()) return f;
    f.d = &it->second;
    return f;
  }
  void remove(const char *p) {
    if (!isOld && !curFormatCalls) curRemoveBeforeFormat++;
    d->erase(p);
  }
  void mkdir(const char *p) { if (!isOld) createdDirs.push_back(p); }
};
static FS LittleFS;

${keepValid}
${fsMount}

static std::vector<uint8_t> makeStats(uint32_t magic, uint16_t best = 5) {
  std::vector<uint8_t> v(sizeof(StatsHead) + STATS_DAYS, 0);
  StatsHead h = {magic, 20000, best, 42};
  memcpy(v.data(), &h, sizeof h);
  v[sizeof(StatsHead)] = 3;
  return v;
}
static std::vector<uint8_t> strBytes(const char *s) { return std::vector<uint8_t>(s, s + strlen(s)); }
static void resetEnv() {
  curDisk.clear(); oldDisk.clear(); createdDirs.clear();
  curBegin = true; curInfo = true; curFormat = true; oldBegin = true;
  curUsed = 1024; curTotal = 2072576;
  curBeginCalls = curFormatCalls = curEndCalls = curRemoveBeforeFormat = oldBeginCalls = 0;
  eeMark = {0, 0}; eeCommits = 0; fsMark = {0, 0}; fsOk = false; layout2 = true;
}

int main() {
  // 1. 4M2M saudavel com marca FS2A: nao formata, apaga /live.tmp e /live.jpg
  resetEnv();
  eeMark = {FS_MAGIC, 0};
  curDisk["/live.tmp"] = {1, 2};
  curDisk["/live.jpg"] = {3, 4};
  curDisk["/image/a.jpg"] = {5, 6};
  fsMount();
  assert(fsOk && curFormatCalls == 0 && oldBeginCalls == 0 && eeCommits == 0);
  assert(!curDisk.count("/live.tmp") && !curDisk.count("/live.jpg") && curDisk.count("/image/a.jpg"));

  // 2. 4M2M com marca FS2A, begin() falha (volta de outro firmware): formata sem ler 0x100000 e marca pend=1
  resetEnv();
  eeMark = {FS_MAGIC, 0};
  curBegin = false;
  oldDisk["/stats.bin"] = makeStats(STATS_MAGIC);
  fsMount();
  assert(fsOk && curFormatCalls == 1 && oldBeginCalls == 0 && curRemoveBeforeFormat == 0);
  assert(eeMark.magic == FS_MAGIC && eeMark.pend == 1 && eeCommits == 1);
  assert(createdDirs == (std::vector<std::string>{"/image", "/gif", "/faces"}));

  // 3. 4M2M com marca FS2A, begin() ok mas usedBytes > totalBytes (corrompido): salva Keep valido, descarta corrompidos e formata
  resetEnv();
  eeMark = {FS_MAGIC, 0};
  curUsed = 4294279168u;
  curDisk["/live.tmp"] = {1};
  curDisk["/stats.bin"] = makeStats(STATS_MAGIC, 9);
  curDisk["/rotation.txt"] = strBytes("t:0,p:bento");
  curDisk["/rotime.txt"] = strBytes("p:bento=10");
  curDisk["/hooks.txt"] = strBytes("http://127.0.0.1/ok\\n\\n");
  curDisk["/sessoes.txt"] = strBytes("Estudo\\t25\\t5\\t15\\t4\\t2\\n");
  curDisk["/apps.key"] = strBytes("0123456789abcdef0123456789abcdef");
  curDisk["/image/lixo.jpg"] = {9, 9};
  fsMount();
  assert(fsOk && curFormatCalls == 1 && oldBeginCalls == 0 && curRemoveBeforeFormat == 0);
  assert(eeMark.magic == FS_MAGIC && eeMark.pend == 1);
  assert(curDisk["/stats.bin"] == makeStats(STATS_MAGIC, 9));
  assert(curDisk["/rotation.txt"] == strBytes("t:0,p:bento"));
  assert(curDisk["/rotime.txt"] == strBytes("p:bento=10"));
  assert(curDisk["/hooks.txt"] == strBytes("http://127.0.0.1/ok\\n\\n"));
  assert(curDisk["/sessoes.txt"] == strBytes("Estudo\\t25\\t5\\t15\\t4\\t2\\n"));
  assert(curDisk["/apps.key"] == strBytes("0123456789abcdef0123456789abcdef"));
  assert(!curDisk.count("/image/lixo.jpg"));

  // 3b. Keep corrompido (magic errado, sessoes sem \\n, apps.key curta, hooks com byte nulo) e descartado
  resetEnv();
  eeMark = {FS_MAGIC, 0};
  curUsed = curTotal + 8192;
  curDisk["/stats.bin"] = makeStats(0x12345678u);
  curDisk["/sessoes.txt"] = strBytes("SemFim");
  curDisk["/apps.key"] = strBytes("curta");
  curDisk["/hooks.txt"] = {'h', 't', 0, 'p'};
  fsMount();
  assert(fsOk && curFormatCalls == 1);
  assert(!curDisk.count("/stats.bin") && !curDisk.count("/sessoes.txt") && !curDisk.count("/apps.key") && !curDisk.count("/hooks.txt"));

  // 4. Migracao 4M3M -> 4M2M (sem marca): le Keep do old (0x100000), formata e restaura
  resetEnv();
  eeMark = {0, 0};
  curDisk["/image/antigo.jpg"] = {1};
  oldDisk["/stats.bin"] = makeStats(STATS_MAGIC, 12);
  oldDisk["/sessoes.txt"] = strBytes("Foco\\t50\\t10\\t20\\t2\\t4\\n");
  oldDisk["/apps.key"] = strBytes("fedcba9876543210fedcba9876543210");
  fsMount();
  assert(fsOk && curFormatCalls == 1 && oldBeginCalls == 1);
  assert(eeMark.magic == FS_MAGIC && eeMark.pend == 1);
  assert(curDisk["/stats.bin"] == makeStats(STATS_MAGIC, 12));
  assert(curDisk["/sessoes.txt"] == strBytes("Foco\\t50\\t10\\t20\\t2\\t4\\n"));
  assert(curDisk["/apps.key"] == strBytes("fedcba9876543210fedcba9876543210"));
  assert(!curDisk.count("/image/antigo.jpg"));

  // 5. Falha em format(): fsOk = false e nao grava marca na EEPROM
  resetEnv();
  eeMark = {FS_MAGIC, 0};
  curBegin = false; curFormat = false;
  fsMount();
  assert(!fsOk && curFormatCalls == 1 && eeCommits == 0);

  puts("fs_mount: 4M2M saudavel, begin falha, used>total com Keep validado, migracao 4M3M->4M2M e falha de format()");
  return 0;
}
`);
