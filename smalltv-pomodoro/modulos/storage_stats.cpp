// Sistema de arquivos (montagem e migração 4M3M→4M2M), histórico de focos e uso de espaço.
#include "../app.h"
#include "../sessoes.h"

static uint8_t statsPending = 0;  // focos terminados antes da hora ser confirmada (gravados no histórico depois)

// ---------- memória de arquivos (LittleFS) ----------
bool fsOk = false;

// O símbolo _FS_start vem do script do linker do layout escolhido (eagle.flash.4m2m.ld: 0x40400000).
bool fsLayout2() { return (uint32_t)&_FS_start == 0x40400000; }

static bool keepValid(const char *path, const uint8_t *data, size_t len) {
  if (!strcmp(path, "/stats.bin")) {
    if (len != sizeof(StatsHead) + STATS_DAYS) return false;
    StatsHead h;
    memcpy(&h, data, sizeof h);
    return h.magic == STATS_MAGIC;
  }
  if (!strcmp(path, "/sessoes.txt")) return sessoesValidar((const char *)data, len) == SESSOES_OK;
  if (!strcmp(path, "/apps.key")) return appsKeyOk((const char *)data, len);
  return len > 0 && !memchr(data, 0, len);
}

// Monta o LittleFS SEM formatar à toa: se falhar, os arquivos ficam intactos. Exceções:
//  - migração 4M3M (0x100000) -> 4M2M (0x200000): sem a marca na EEPROM, salva dados críticos do FS antigo, formata e marca `pend`;
//  - memória 4M2M já marcada, mas ilegível ou corrompida (begin() falha ou usedBytes > totalBytes, ex.: volta de outro firmware):
//    tenta 3 vezes e, se não abrir, NÃO formata: fsOk = false, e o carregador (web/loader.html) oferece o botão Formatar.
//    O pedido grava FS_PEDE e reinicia: se a memória abrir, tudo volta como estava; se não, salva o que estiver íntegro e
//    válido, formata, recria as pastas e marca `pend` para o painel oferecer restauração do backup.
// A marca FS2A também fica como o arquivo vazio /.l2 dentro do LittleFS: o setBootCount grava a EEPROM em todo início, e um
// corte de energia no meio desse commit apaga a marca. Sem FS2A, mas com a memória sã e o /.l2, só regrava a marca.
static void fsMarkFile() {
  if (LittleFS.exists(F("/.l2"))) return;
  File f = LittleFS.open(F("/.l2"), "w");
  if (f) f.close();
}

void fsMount() {
  LittleFSConfig fcfg;
  fcfg.setAutoFormat(false);
  LittleFS.setConfig(fcfg);
  bool fsBad = true;
  for (uint8_t i = 0; i < 3 && fsBad; i++) {  // uma leitura ruim ao ligar não pode custar as fotos
    if (i) {
      if (fsOk) LittleFS.end();
      delay(150);
    }
    fsOk = LittleFS.begin();
    FSInfo fi;
    fsBad = !fsOk || !LittleFS.info(fi) || fi.usedBytes > fi.totalBytes;
  }
  // A capa ao vivo só vale com o relógio ligado (a versão dela mora na RAM): o /live.tmp de um envio cortado por queda
  // de energia e o /live.jpg que ninguém mais mostra ocupam até 64 KB cada um até a próxima capa.
  if (!fsBad) {
    LittleFS.remove(F("/live.tmp"));
    LittleFS.remove(F("/live.jpg"));
  }
  if (!fsLayout2()) return;
  EEPROM.get(FS_OFF, fsMark);
  bool pedido = fsMark.magic == FS_PEDE;
  bool migrating = fsMark.magic != FS_MAGIC && !pedido;
  bool resume = fsMark.magic == FS_MIGR;  // a energia caiu no meio da migração: o FS atual está vazio ou pela metade
  if (fsMark.magic == FS_MAGIC) {
    if (fsBad) {  // nunca apaga sem pedido
      if (fsOk) LittleFS.end();
      fsOk = false;
      return;
    }
    fsMarkFile();  // relógio vindo da 1.27 ou de antes: ganha o /.l2 no primeiro início
    return;
  }
  // marca perdida na EEPROM com a memória desta versão, ou pedido de formatar com a memória abrindo de novo: nada a apagar
  if (!fsBad && (pedido || LittleFS.exists(F("/.l2")))) {
    fsMark = {FS_MAGIC, pedido ? fsMark.pend : (uint8_t)0};
    EEPROM.put(FS_OFF, fsMark);
    EEPROM.commit();
    return;
  }
  message("SmallTV Pomodoro", tr("Reorganizando a memória", "Reorganizing storage", "Reorganizando la memoria"), "...");
  // Antes de formatar, guarda o que couber em pequenos arquivos de configuração/histórico (validados antes de restaurar).
  struct Keep { const char *path; std::unique_ptr<uint8_t[]> data; size_t len; } keep[] = {
      {"/stats.bin", nullptr, 0}, {"/rotation.txt", nullptr, 0}, {"/rotime.txt", nullptr, 0},
      {"/hooks.txt", nullptr, 0}, {"/sessoes.txt", nullptr, 0}, {"/apps.key", nullptr, 0}};
  auto readKeep = [&](FS &src) {
    for (Keep &k : keep) {
      File f = src.open(k.path, "r");
      size_t sz = f ? f.size() : 0;
      if (!f || !sz || sz > 2048) { if (f) f.close(); continue; }
      k.data.reset(new (std::nothrow) uint8_t[sz]);
      size_t got = k.data ? f.read(k.data.get(), sz) : 0;
      f.close();
      if (got == sz && keepValid(k.path, k.data.get(), got)) k.len = got;
      else { k.data.reset(); k.len = 0; }
    }
  };
  // Uma fonte só. Se o FS atual monta, é ele, também sem marca: o que tiver de válido é o mais novo. O antigo em 0x100000
  // só na migração 4M3M de verdade (ali 0x200000 não monta): depois dela, os blocos dele podem sobreviver e trariam de
  // volta /hooks.txt, /rotation.txt e /apps.key já apagados.
  if (fsOk && !resume) readKeep(LittleFS);
  langPackClose();
  if (fsOk) LittleFS.end();
  if (migrating && (!fsOk || resume)) {
    FS old(FSImplPtr(new littlefs_impl::LittleFSImpl(0x100000, 0x3FA000 - 0x100000, 256, 8192, 2)));
    LittleFSConfig ocfg;
    ocfg.setAutoFormat(false);
    old.setConfig(ocfg);
    if (old.begin()) {
      readKeep(old);
      old.end();
      if (!resume) {  // o format() não toca no começo do FS antigo: se a energia cair antes da FS2A, o próximo início relê daqui
        fsMark = {FS_MIGR, 0};
        EEPROM.put(FS_OFF, fsMark);
        EEPROM.commit();
      }
    }
  }
  if (pedido && fsMark.pend != 1) {  // se a energia cair depois do format(), o painel ainda oferece restaurar o backup
    fsMark.pend = 1;
    EEPROM.put(FS_OFF, fsMark);
    EEPROM.commit();
  }
  fsOk = LittleFS.format() && LittleFS.begin();
  if (!fsOk) return;  // sem marca (ou falha ao recuperar): tenta de novo no próximo início
  LittleFS.mkdir("/image");
  LittleFS.mkdir("/gif");
  LittleFS.mkdir("/faces");
  for (Keep &k : keep) {
    if (!k.len) continue;
    File f = LittleFS.open(k.path, "w");
    if (f) {
      f.write(k.data.get(), k.len);
      f.close();
    }
  }
  fsMark = {FS_MAGIC, 1};
  EEPROM.put(FS_OFF, fsMark);
  EEPROM.commit();
  fsMarkFile();  // depois da marca: um corte entre os dois só adia o /.l2 para o próximo início, sem perder o pend
}

StatsHead stats = {0, 0, 0, 0};

uint16_t statsStreak = 0, statsBest = 0;

static bool statsWritePending = false;

static uint16_t statsPendingDay = 0;

static uint8_t statsPendingCount = 0;

// dias desde 1970-01-01 para a data local (algoritmo "days from civil")
static uint16_t dayNumber(const struct tm &t) {
  int y = t.tm_year + 1900, m = t.tm_mon + 1;
  y -= m <= 2;
  int era = y / 400, yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + t.tm_mday - 1;
  return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

// lê os 371 dias em ordem (o mais antigo primeiro); false sem arquivo
static bool statsRead(uint8_t *days) {
  File f = fsOk ? LittleFS.open("/stats.bin", "r") : File();
  if (!f || f.size() != sizeof(StatsHead) + STATS_DAYS) return false;
  uint8_t ring[STATS_DAYS];
  f.seek(sizeof(StatsHead));
  f.read(ring, STATS_DAYS);
  f.close();
  for (int i = 0; i < STATS_DAYS; i++) days[i] = ring[(stats.lastDay + 1 + i) % STATS_DAYS];
  return true;
}

void statsCompute() {
  uint8_t d[STATS_DAYS];
  statsStreak = 0;
  if (stats.magic == STATS_MAGIC && statsRead(d)) {
    int i = STATS_DAYS - 1;
    if (d[i] < cfg.dailyGoal) i--;  // hoje ainda não bateu: a sequência vem até ontem
    for (; i >= 0 && d[i] >= cfg.dailyGoal; i--) statsStreak++;
  }
  if (statsStreak > stats.best) stats.best = statsStreak;
  statsBest = stats.best;
}

// grava o dia "day" com "count" focos, zerando os dias pulados desde o último registro
static void statsWrite(uint16_t day, uint8_t count) {
  if (!fsOk) return;
  // LittleFS 2.5.1 pode corromper dados com dois arquivos abertos para escrita. Um upload permanece
  // aberto entre chamadas de handleClient(), então conserva só a atualização mais recente do histórico
  // e a grava depois que o upload terminar.
  if (fsWriterBusy()) {
    statsPendingDay = day;
    statsPendingCount = count;
    statsWritePending = true;
    return;
  }
  File f = LittleFS.open("/stats.bin", "r+");
  bool fresh = !f || f.size() != sizeof(StatsHead) + STATS_DAYS;  // sem arquivo (ou memória formatada)
  if (fresh) {
    if (f) f.close();
    f = LittleFS.open("/stats.bin", "w+");
  }
  if (!f) return;
  if (!fresh && stats.magic == STATS_MAGIC && day < stats.lastDay) {  // hora voltou para trás: não apaga nada
    f.close();
    return;
  }
  if (fresh || stats.magic != STATS_MAGIC || day - stats.lastDay >= STATS_DAYS) {
    if (stats.magic != STATS_MAGIC) stats = {STATS_MAGIC, day, 0, 0};
    // cabeçalho e os 371 dias em sequência desde o começo: o LittleFS não deixa pular para além do fim
    // do arquivo (o seek falha). Até a 1.18.2 este trecho pulava o cabeçalho num arquivo vazio, o arquivo
    // ficava com 371 bytes e o boot seguinte descartava o histórico (ver statsLoad).
    uint8_t zero[64] = {0};
    f.seek(0);
    f.write((const uint8_t *)&stats, sizeof stats);
    for (int i = 0; i < STATS_DAYS; i += sizeof zero) f.write(zero, min((int)sizeof zero, STATS_DAYS - i));
  } else
    for (uint16_t d = stats.lastDay + 1; d < day; d++) {  // dias com o relógio desligado: zero
      f.seek(sizeof(StatsHead) + d % STATS_DAYS);
      f.write((uint8_t)0);
      yield();  // lacuna de semanas: cada seek+write no LittleFS apaga um bloco, e sem ceder tempo o watchdog reiniciava
    }
  f.seek(sizeof(StatsHead) + day % STATS_DAYS);
  f.write(count);
  stats.lastDay = day;
  f.seek(0);
  f.write((const uint8_t *)&stats, sizeof stats);
  f.close();
}

// histórico (o mais antigo primeiro) para o jardim, as conquistas, o cartão de compartilhar e o backup
void sendStats() {
  // na recuperação dispensa a senha (como /update), mas mantém a conferência de Host do readOk()
  if (recoveryMode) {
    if (!hostOk()) { deny(); return; }
  } else if (!readOk()) return;
  uint8_t d[STATS_DAYS];
  bool ok = stats.magic == STATS_MAGIC && statsRead(d);
  String j;
  j.reserve(704);
  jsonBegin();
  j = F("{\"day\":");
  j += stats.lastDay;
  j += F(",\"goal\":");
  j += cfg.dailyGoal;
  j += F(",\"streak\":");
  j += statsStreak;
  j += F(",\"best\":");
  j += statsBest;
  j += F(",\"total\":");
  j += stats.total;
  j += F(",\"days\":[");
  for (int i = 0; i < STATS_DAYS; i++) {
    if (i) j += ',';
    j += ok ? d[i] : 0;
    if (j.length() > 640) jsonFlush(j);
  }
  j += "]}";
  jsonEnd(j);
}

// o arquivo tem exatamente este cabeçalho e estes dias?
static bool statsFileIs(const char *path, const StatsHead &head, const uint8_t *ring) {
  File f = LittleFS.open(path, "r");
  if (!f) return false;
  StatsHead h;
  bool same = f.size() == sizeof h + STATS_DAYS && f.read((uint8_t *)&h, sizeof h) == sizeof h && !memcmp(&h, &head, sizeof h);
  uint8_t b[64];
  for (int i = 0; same && i < STATS_DAYS; i += sizeof b) {
    size_t n = min((int)sizeof b, STATS_DAYS - i);
    same = (size_t)f.read(b, n) == n && !memcmp(b, ring + i, n);
  }
  f.close();
  return same;
}

// restaura o histórico de um backup: "days" = contagens do mais antigo ao dia "day". Aceita tudo o que
// /api/stats exporta (STATS_DAYS dias, inclusive). Com mais dias (backup de outra versão), guarda os STATS_DAYS
// mais recentes: o anel não comporta mais, e recusar deixaria o painel sem restaurar nada.
void handleStatsImport() {
  if (!guard()) return;
  if (!fsOk || !server.hasArg("days") || !server.hasArg("day")) {
    server.send_P(400, PSTR("text/plain"), PSTR("Backup invalido"));
    return;
  }
  const String &d = server.arg("days");
  std::vector<uint8_t> v;
  v.reserve(min((size_t)STATS_DAYS, d.length() / 2 + 1));
  for (int i = 0; i < (int)d.length();) {
    int e = d.indexOf(',', i);
    if (e < 0) e = d.length();
    int n = d.substring(i, e).toInt();
    if (v.size() >= STATS_DAYS) v.erase(v.begin());
    v.push_back(n < 0 ? 0 : n > 255 ? 255 : n);
    i = e + 1;
  }
  long rawDay = server.arg("day").toInt(), rawBest = server.arg("best").toInt(), rawTotal = server.arg("total").toInt();
  if (v.empty() || rawDay < 0 || rawDay > 65535 || rawBest < 0 || rawBest > 65535 || rawTotal < 0) {
    server.send_P(400, PSTR("text/plain"), PSTR("Backup invalido"));
    return;
  }
  uint16_t day = (uint16_t)rawDay;
  StatsHead head = {STATS_MAGIC, day, (uint16_t)rawBest, (uint32_t)rawTotal};
  uint8_t ring[STATS_DAYS] = {0};
  for (size_t i = 0; i < v.size(); i++) ring[(day - (v.size() - 1) + i) % STATS_DAYS] = v[i];
  // Grava à parte, relê e só então troca: com a memória cheia (ou uma falha no close(), que não devolve erro) o
  // histórico de antes continua inteiro no arquivo e na RAM, e o painel recebe a falha em vez de um "ok" falso.
  File fh = LittleFS.open("/stats.tmp", "w");
  bool saved = fh && fh.write((const uint8_t *)&head, sizeof head) == sizeof head && fh.write(ring, STATS_DAYS) == STATS_DAYS;
  if (fh) fh.close();
  saved = saved && statsFileIs("/stats.tmp", head, ring) && LittleFS.rename("/stats.tmp", "/stats.bin");
  if (saved) {
    stats = head;
    statsWritePending = false;
    statsCompute();
  } else LittleFS.remove("/stats.tmp");
  server.send_P(saved ? 200 : 500, PSTR("text/plain"), saved ? PSTR("ok") : PSTR("falhou"));
}

void statsLoad() {
  File f = fsOk ? LittleFS.open("/stats.bin", "r") : File();
  size_t n = f ? f.size() : 0;
  if (n == sizeof(StatsHead) + STATS_DAYS) f.read((uint8_t *)&stats, sizeof stats);
  else if (n >= STATS_DAYS && n < sizeof(StatsHead) + STATS_DAYS) {
    // arquivo curto gravado até a 1.18.2 (ver statsWrite): mesmo cabeçalho e os dias a partir do byte 12,
    // só que faltando o fim. Recupera o que tem e regrava no tamanho certo.
    uint8_t ring[STATS_DAYS] = {0};
    f.read((uint8_t *)&stats, sizeof stats);
    f.read(ring, n - sizeof(StatsHead));
    f.close();
    File w = stats.magic == STATS_MAGIC ? LittleFS.open("/stats.bin", "w") : File();
    if (w) {
      w.write((const uint8_t *)&stats, sizeof stats);
      w.write(ring, STATS_DAYS);
      w.close();
    }
  }
  if (f) f.close();
  if (stats.magic != STATS_MAGIC) stats = {0, 0, 0, 0};
  statsCompute();
}

void statsFocus() {
  struct tm t;
  if (!localNow(t) || !timeTrusted()) {  // sem hora confirmada: guarda e grava quando confirmar (statsFlush)
    if (statsPending < 255) statsPending++;
    return;
  }
  stats.total++;
  statsWrite(dayNumber(t), cfg.todayCount > 255 ? 255 : cfg.todayCount);
  if (!statsWritePending) statsCompute();
}

void statsFlush(const struct tm &t) {
  if (!statsPending) return;
  stats.total += statsPending;
  statsPending = 0;
  statsWrite(dayNumber(t), cfg.todayCount > 255 ? 255 : cfg.todayCount);
  statsCompute();
}

int16_t statsCountForDay(const struct tm &t) {
  if (!fsOk || stats.magic != STATS_MAGIC) return -1;
  uint16_t day = dayNumber(t);
  if (stats.lastDay < day) return 0;
  if (day + STATS_DAYS <= stats.lastDay) return -1;
  File f = LittleFS.open("/stats.bin", "r");
  if (!f || f.size() != sizeof(StatsHead) + STATS_DAYS) {
    if (f) f.close();
    return -1;
  }
  uint8_t v = 0;
  f.seek(sizeof(StatsHead) + day % STATS_DAYS);
  int got = f.read(&v, 1);
  f.close();
  return got == 1 ? (int16_t)v : -1;
}

void statsRollover(const struct tm &t) {
  statsWrite(dayNumber(t), cfg.todayCount > 255 ? 255 : cfg.todayCount);
  if (!statsWritePending) statsCompute();
}

uint32_t fsInfoAt = 0;  // quando o espaço livre foi medido para o painel (0 = medir de novo)

// ---------- armazenamento: tudo o que ocupa a memória de arquivos ----------
// O álbum mostra só fotos e GIFs, mas a memória guarda mais: mostradores baixados, o painel, o histórico
// e, em relógios que vieram do firmware original, os arquivos dele. /api/storage lista tudo, em partes
// (sem montar a lista inteira na RAM); /api/fsdelete apaga um arquivo ou uma pasta inteira, menos o que
// o relógio precisa para funcionar (fsKeep).
bool fsKeep(const String &p) {
  if (p == F("/stats.bin") || p == F("/.l2") || p == F("/hooks.txt") || p == F("/rotation.txt") || p == F("/rotime.txt") || p == F("/apps.key") ||
      p == F("/sessoes.txt") || p == F("/sessoes.tmp") || p == F("/live.tmp") || p == F("/www") || p.startsWith(F("/www/"))) return true;
  if ((p == F("/lang.pack") || p == F("/lang.tmp")) && cfg.lang == LANG_PACK) return true;  // pacote de idioma em uso
  if (p == F("/image") || p == F("/gif") || p == F("/faces")) return true;  // as pastas ficam; o que está dentro pode sair
  return cfg.theme == THEME_PACK && p.startsWith(String(F("/faces/")) + cfg.facePkg + ".");  // mostrador em uso
}

void sendStorage() {
  if (!readOk()) return;
  static FSInfo fi;
  if (fsOk) LittleFS.info(fi);
  server.sendHeader("Cache-Control", F("no-store"));
  jsonBegin();
  char head[96];
  snprintf_P(head, sizeof head, PSTR("{\"used\":%lu,\"total\":%lu,\"block\":%lu,\"files\":["),
             (unsigned long)(fsOk ? fi.usedBytes : 0),
             (unsigned long)(fsOk ? fi.totalBytes : 0),
             (unsigned long)(fsOk ? fi.blockSize : 0));
  server.sendContent(head);
  std::vector<String> dirs = {"/"};
  bool first = true;
  int n = 0;
  for (size_t k = 0; fsOk && k < dirs.size() && n < 1000; k++) {  // pasta por pasta (em largura)
    Dir d = LittleFS.openDir(dirs[k]);
    String base = dirs[k] == "/" ? "" : dirs[k];
    String chunk;
    while (d.next() && n < 1000) {
      String p = base + "/" + d.fileName();
      bool dir = d.isDirectory();
      if (dir && dirs.size() < 64) dirs.push_back(p);
      chunk += first ? F("{\"p\":\"") : F(",{\"p\":\"");
      first = false;
      jsonEscapeAppend(chunk, p.c_str());
      chunk += F("\",\"s\":");
      chunk += dir ? 0 : d.fileSize();
      if (dir) chunk += F(",\"d\":1");
      if (fsKeep(p)) chunk += F(",\"k\":1");
      chunk += '}';
      n++;
      if (chunk.length() > 700) {
        server.sendContent(chunk);
        chunk = "";
      }
      yield();
    }
    if (chunk.length()) server.sendContent(chunk);
  }
  server.sendContent("]}");
  server.sendContent("");  // fim da resposta em partes
}

// apaga a pasta p e tudo dentro (no máximo 8 níveis); os nomes são lidos antes de apagar
bool fsRemoveAll(const String &p, int depth) {
  if (depth > 8) return false;
  std::vector<String> files, dirs;
  Dir d = LittleFS.openDir(p);
  while (d.next()) (d.isDirectory() ? dirs : files).push_back(p + "/" + d.fileName());
  bool ok = true;
  for (const String &f : files) ok = LittleFS.remove(f) && ok;
  for (const String &s : dirs) ok = fsRemoveAll(s, depth + 1) && ok;
  if (LittleFS.exists(p)) ok = LittleFS.rmdir(p) && ok;  // o LittleFS do núcleo pode já ter tirado a pasta vazia
  return ok;
}

bool fsWriterBusy() {
  return uploadFile;
}

void statsFlush() {
  if (!statsWritePending || fsWriterBusy()) return;
  uint16_t day = statsPendingDay;
  uint8_t count = statsPendingCount;
  statsWritePending = false;
  statsWrite(day, count);
  if (!statsWritePending) statsCompute();
}
