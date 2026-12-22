// Montagem e recuperação automática do LittleFS (storage_stats.cpp) + contratos de /rec/wipe e /api/panel:
//  1. 4M2M saudável com marca FS2A: não formata e remove /live.tmp e /live.jpg;
//  2. 4M2M com marca FS2A e begin() falhando (volta de outro firmware): formata, recria pastas, marca pend=1 e NÃO lê 0x100000;
//  3. 4M2M com marca FS2A e usedBytes > totalBytes (corrompido, ex.: smalltv-mod): não apaga /live.*, salva Keep válido (descarta arquivos corrompidos), formata, restaura e marca pend=1;
//  4. Migração 4M3M -> 4M2M (sem marca, 0x200000 não monta): lê Keep do FS antigo (0x100000), formata, restaura e grava marca;
//  5. Falha em format(): fsOk = false, não grava marca na EEPROM e não entra em loop;
//  6. Marca FS2A apagada (corte no commit da EEPROM) com FS são e /.l2: regrava a marca e não formata (stats e fotos intactos);
//  7. Sem marca, FS de outro firmware que monta mas não tem /.l2 (#318): continua formatando, sem ler o FS antigo;
//  8. Sem marca e FS que não monta (ou used > total, mesmo com /.l2): continua formatando;
//  9. Vindo da 1.27.0 (marca válida, sem /.l2): cria o /.l2 sem formatar nem gravar a EEPROM, e só uma vez;
// 10. Sem marca e sem /.l2, mas com o /stats.bin desta versão no FS atual: formata e o Keep vem só do FS atual
//     (o antigo em 0x100000, mesmo montando, traria de volta arquivos já apagados);
// 11. Memória cheia: sem o /.l2 gravado, não formata nem grava a EEPROM, e cria no início seguinte.
// 12. Energia cai no meio da migração (depois do format() ou com só parte dos arquivos de volta): o início seguinte relê o FS
//     antigo, e nada do histórico se perde.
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
  const up = fn('static void handlePanelUpload() {');
  const rm = up.indexOf('LittleFS.remove("/www/" + n);'), op = up.indexOf('LittleFS.open(F("/www/_novo"), "w")');
  if (rm < 0 || op < 0 || rm > op) throw Error('handlePanelUpload deve limpar /www antes de abrir /www/_novo');
  const a = source.indexOf('server.on(F("/api/panel"), HTTP_POST'), b = source.indexOf('\n  }, handlePanelUpload);', a);
  if (a < 0 || b < 0) throw Error('/api/panel esperado');
  const api = source.slice(a, b);
  for (const s of ['500', 'Memoria indisponivel', '507', 'Memoria cheia', '400', 'Painel invalido'])
    if (!api.includes(s)) throw Error('/api/panel: faltou ' + s);
}

// O /.l2 é do relógio: protegido no fsKeep e no grupo "Histórico e ajustes" do painel, nunca em "Outros"
{
  if (!fn('bool fsKeep(const String &p) {').includes('p == "/.l2"')) throw Error('fsKeep deve proteger o /.l2');
  const html = fs.readFileSync(path.join(__dirname, '../web/index.html'), 'utf8');
  const m = html.match(/\['Histórico e ajustes',p=>\[([^\]]*)\]/);
  if (!m || !m[1].includes("'/.l2'")) throw Error('painel: o /.l2 deve ficar em Historico e ajustes');
}

const sessoes = fs.readFileSync(path.join(__dirname, '../smalltv-pomodoro/sessoes.h'), 'utf8')
  .split('\n').filter(l => !l.startsWith('#pragma once') && !l.startsWith('#include ')).join('\n');
const appsKey = fn('static bool appsKeyOk(const char *k, size_t n) {');
const keepValid = fn('static bool keepValid(const char *path, const uint8_t *data, size_t len) {');
const migr = (fs.readFileSync(path.join(__dirname, '../smalltv-pomodoro/app.h'), 'utf8').match(/FS_MIGR = (0x[0-9A-F]+);/) || [])[1] || '0x46534D47';
const fsMarkFile = fn('static void fsMarkFile() {');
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
const uint32_t FS_MAGIC = 0x46533241, FS_MIGR = ${migr};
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
static bool curBegin = true, curInfo = true, curFormat = true, oldBegin = true, curFull = false;
static size_t curUsed = 0, curTotal = 2072576;
static int curBeginCalls = 0, curFormatCalls = 0, curEndCalls = 0, curRemoveBeforeFormat = 0, oldBeginCalls = 0, curWriteOpens = 0;
static std::vector<std::string> createdDirs;
struct Corte {};               // a energia cai aqui
static int corteEscrita = -1;  // n: cai ao abrir o arquivo n + 1 para gravar depois do format() (-1: não cai)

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
    if (!isOld && m[0] == 'w') {
      if (curWriteOpens == corteEscrita) throw Corte();
      curWriteOpens++;
      if (curFull) return f;
      (*d)[p].clear();
      f.d = &(*d)[p];
      return f;
    }
    auto it = d->find(p);
    if (it == d->end()) return f;
    f.d = &it->second;
    return f;
  }
  void remove(const char *p) {
    if (!isOld && !curFormatCalls) curRemoveBeforeFormat++;
    d->erase(p);
  }
  bool exists(const char *p) { return d->count(p) > 0; }
  void mkdir(const char *p) { if (!isOld) createdDirs.push_back(p); }
};
static FS LittleFS;

${keepValid}
${fsMarkFile}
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
  curBegin = true; curInfo = true; curFormat = true; oldBegin = true; curFull = false;
  curUsed = 1024; curTotal = 2072576;
  curBeginCalls = curFormatCalls = curEndCalls = curRemoveBeforeFormat = oldBeginCalls = curWriteOpens = 0;
  corteEscrita = -1;
  eeMark = {0, 0}; eeCommits = 0; fsMark = {0, 0}; fsOk = false; layout2 = true;
}

int main() {
  // 1. 4M2M saudavel com marca FS2A: nao formata, apaga /live.tmp e /live.jpg
  resetEnv();
  eeMark = {FS_MAGIC, 0};
  curDisk["/live.tmp"] = {1, 2};
  curDisk["/live.jpg"] = {3, 4};
  curDisk["/image/a.jpg"] = {5, 6};
  curDisk["/.l2"] = {};
  fsMount();
  assert(fsOk && curFormatCalls == 0 && oldBeginCalls == 0 && eeCommits == 0 && curWriteOpens == 0);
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
  assert(curDisk.count("/.l2"));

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

  // 4. Migracao 4M3M -> 4M2M (sem marca; 0x200000 cai no meio do FS antigo e nao monta): le Keep do old (0x100000)
  resetEnv();
  eeMark = {0, 0};
  curBegin = false;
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
  assert(curDisk.count("/.l2"));

  // 5. Falha em format(): fsOk = false e nao grava marca na EEPROM
  resetEnv();
  eeMark = {FS_MAGIC, 0};
  curBegin = false; curFormat = false;
  fsMount();
  assert(!fsOk && curFormatCalls == 1 && eeCommits == 0);

  // 6. Marca FS2A apagada (corte no meio do EEPROM.commit do setBootCount), FS sao com /.l2: regrava a marca sem formatar
  for (FsMark lost : {FsMark{0, 0}, FsMark{0xFFFFFFFFu, 0xFF}}) {
    resetEnv();
    eeMark = lost;
    curDisk["/.l2"] = {};
    curDisk["/stats.bin"] = makeStats(STATS_MAGIC, 33);
    curDisk["/sessoes.txt"] = strBytes("Estudo\\t25\\t5\\t15\\t4\\t2\\n");
    curDisk["/image/foto.jpg"] = {7, 7, 7};
    curDisk["/faces/meu.json"] = strBytes("{}");
    oldDisk["/stats.bin"] = makeStats(STATS_MAGIC, 1);  // nem chega a ler o FS antigo
    Disk antes = curDisk;
    fsMount();
    assert(fsOk && curFormatCalls == 0 && oldBeginCalls == 0 && curWriteOpens == 0);
    assert(eeMark.magic == FS_MAGIC && eeMark.pend == 0 && eeCommits == 1);
    assert(curDisk == antes);
    // e o inicio seguinte e um inicio normal: nada gravado
    eeCommits = 0;
    fsMount();
    assert(fsOk && curFormatCalls == 0 && eeCommits == 0 && curWriteOpens == 0 && curDisk == antes);
  }

  // 7. Sem marca, FS de outro firmware que monta mas nao tem /.l2 (#318): formata como antes
  resetEnv();
  eeMark = {0, 0};
  oldDisk["/hooks.txt"] = strBytes("http://antigo/");  // o FS antigo monta, mas nao e lido
  curDisk["/config.json"] = strBytes("{\\"outro\\":1}");
  curDisk["/image/deles.jpg"] = {1, 2};
  curDisk["/stats.bin"] = makeStats(0x12345678u);  // nome igual, formato de outro: nao entra no Keep
  fsMount();
  assert(fsOk && curFormatCalls == 1 && oldBeginCalls == 0 && !curDisk.count("/hooks.txt"));
  assert(eeMark.magic == FS_MAGIC && eeMark.pend == 1 && eeCommits == 1);
  assert(!curDisk.count("/config.json") && !curDisk.count("/image/deles.jpg") && !curDisk.count("/stats.bin"));
  assert(curDisk.count("/.l2"));

  // 8. Sem marca e FS que nao monta: formata (o /.l2 so vale com a memoria sa)
  resetEnv();
  eeMark = {0, 0};
  curBegin = false;
  oldBegin = false;
  fsMount();
  assert(fsOk && curFormatCalls == 1 && eeMark.magic == FS_MAGIC && eeMark.pend == 1 && curDisk.count("/.l2"));
  // 8b. Sem marca, com /.l2 mas used > total: formata, salvando o Keep valido
  resetEnv();
  eeMark = {0, 0};
  oldBegin = false;
  curUsed = curTotal + 8192;
  curDisk["/.l2"] = {};
  curDisk["/stats.bin"] = makeStats(STATS_MAGIC, 21);
  curDisk["/image/x.jpg"] = {1};
  fsMount();
  assert(fsOk && curFormatCalls == 1 && eeMark.magic == FS_MAGIC && eeMark.pend == 1);
  assert(curDisk["/stats.bin"] == makeStats(STATS_MAGIC, 21) && !curDisk.count("/image/x.jpg") && curDisk.count("/.l2"));

  // 9. Vindo da 1.27.0 por OTA: marca valida e FS sao sem /.l2: cria o /.l2, sem formatar nem gravar a EEPROM; so uma vez
  resetEnv();
  eeMark = {FS_MAGIC, 0};
  curDisk["/stats.bin"] = makeStats(STATS_MAGIC, 8);
  curDisk["/image/a.jpg"] = {5, 6};
  fsMount();
  assert(fsOk && curFormatCalls == 0 && oldBeginCalls == 0 && eeCommits == 0 && curWriteOpens == 1);
  assert(curDisk.count("/.l2") && curDisk["/.l2"].empty());
  assert(curDisk["/stats.bin"] == makeStats(STATS_MAGIC, 8) && curDisk.count("/image/a.jpg"));
  fsMount();
  assert(curWriteOpens == 1 && eeCommits == 0 && curFormatCalls == 0);

  // 10. Sem marca e sem /.l2 (marca perdida antes do primeiro inicio com /.l2):
  //     formata, mas o /stats.bin desta versao vem do FS atual
  resetEnv();
  eeMark = {0, 0};
  oldBegin = false;
  curDisk["/stats.bin"] = makeStats(STATS_MAGIC, 17);
  curDisk["/apps.key"] = strBytes("0123456789abcdef0123456789abcdef");
  fsMount();
  assert(fsOk && curFormatCalls == 1 && oldBeginCalls == 0 && eeMark.pend == 1);
  assert(curDisk["/stats.bin"] == makeStats(STATS_MAGIC, 17));
  assert(curDisk["/apps.key"] == strBytes("0123456789abcdef0123456789abcdef"));
  // 10b. FS antigo montando com arquivos de antes da migracao: nao e lido (nada de /rotation.txt ou /hooks.txt ja apagados)
  resetEnv();
  eeMark = {0, 0};
  curDisk["/stats.bin"] = makeStats(STATS_MAGIC, 17);
  oldDisk["/stats.bin"] = makeStats(STATS_MAGIC, 2);
  oldDisk["/rotation.txt"] = strBytes("t:0,p:bento");
  oldDisk["/hooks.txt"] = strBytes("http://antigo/");
  fsMount();
  assert(fsOk && curFormatCalls == 1 && oldBeginCalls == 0);
  assert(curDisk["/stats.bin"] == makeStats(STATS_MAGIC, 17));
  assert(!curDisk.count("/rotation.txt") && !curDisk.count("/hooks.txt"));

  // 11. Memoria cheia vindo da 1.27.0: o /.l2 nao grava; nao formata nem grava a EEPROM, e cria no inicio seguinte
  resetEnv();
  eeMark = {FS_MAGIC, 0};
  curFull = true;
  curDisk["/stats.bin"] = makeStats(STATS_MAGIC, 4);
  curDisk["/image/a.jpg"] = {5, 6};
  fsMount();
  assert(fsOk && curFormatCalls == 0 && oldBeginCalls == 0 && eeCommits == 0 && curWriteOpens == 1);
  assert(!curDisk.count("/.l2") && curDisk["/stats.bin"] == makeStats(STATS_MAGIC, 4) && curDisk.count("/image/a.jpg"));
  curFull = false;
  fsMount();
  assert(curFormatCalls == 0 && eeCommits == 0 && curDisk.count("/.l2"));

  // 12. Energia cai na migracao 4M3M -> 4M2M: logo depois do format() (0) e com 1 ou 2 arquivos ja de volta
  for (int feitos = 0; feitos < 3; feitos++) {
    resetEnv();
    curBegin = false;
    oldDisk["/stats.bin"] = makeStats(STATS_MAGIC, 12);
    oldDisk["/rotation.txt"] = strBytes("t:0,p:bento");
    oldDisk["/apps.key"] = strBytes("fedcba9876543210fedcba9876543210");
    corteEscrita = feitos;
    bool caiu = false;
    try { fsMount(); } catch (Corte &) { caiu = true; }
    assert(caiu && curFormatCalls == 1 && (int)curDisk.size() == feitos && eeMark.magic != FS_MAGIC);
    corteEscrita = -1;
    fsMark = {0, 0}; fsOk = false;  // religou: a RAM zera, a flash e a EEPROM ficam
    fsMount();
    assert(fsOk && oldBeginCalls == 2 && eeMark.magic == FS_MAGIC && eeMark.pend == 1);
    assert(curDisk["/stats.bin"] == makeStats(STATS_MAGIC, 12));
    assert(curDisk["/rotation.txt"] == strBytes("t:0,p:bento"));
    assert(curDisk["/apps.key"] == strBytes("fedcba9876543210fedcba9876543210") && curDisk.count("/.l2"));
    int formatos = curFormatCalls, gravou = eeCommits;
    fsMount();  // e o inicio seguinte e normal
    assert(fsOk && curFormatCalls == formatos && eeCommits == gravou);
  }

  puts("fs_mount: 4M2M saudavel, begin falha, used>total com Keep validado, migracao 4M3M->4M2M, falha de format(), "
       "marca perdida com /.l2, outro firmware sem /.l2, vindo da 1.27.0, Keep so do FS atual, memoria cheia e queda de energia na migracao");
  return 0;
}
`);
