// Envios de fotos/GIFs, armazenamento do painel em /www e leitura de metadados de mostradores antigos.
#include "../app.h"
#include <bearssl/bearssl_hash.h>
#include "../web.h"

// "-23.5478" -> -23.5478. Lê só o que o painel manda (latitude/longitude), sem a leitura de decimais da newlib.
static float parseDec(const String &s) {
  const char *p = s.c_str();
  bool neg = *p == '-';
  if (*p == '-' || *p == '+') p++;
  float v = 0, k = 1;
  for (; *p >= '0' && *p <= '9'; p++) v = v * 10 + (*p - '0');
  if (*p == '.')
    for (p++; *p >= '0' && *p <= '9'; p++) v += (*p - '0') * (k /= 10);
  return neg ? -v : v;
}

static uint8_t argRange(const char *name, uint8_t cur, int lo, int hi) {
  if (!server.hasArg(name) || server.arg(name).length() == 0) return cur;
  return constrain(server.arg(name).toInt(), lo, hi);
}

// Caminho de mídia válido: só dentro de /image ou /gif, sem "..".
static bool mediaPath(const String &p) {
  return (p.startsWith(F("/image/")) || p.startsWith("/gif/")) && p.indexOf("..") < 0;
}

File uploadFile;

static String uploadPath, uploadError;

static UploadGate photoGate;

static void handleUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    if (uploadFile) uploadFile.close();
    photoGate.begin(false, 0);
    uploadError = "";
    uploadPath = "";
    if (!panelOk() || !uploadAuthed()) {
      uploadError = F("Proibido");
      server.client().stop();  // sem login: não lê o corpo recusado (com login, a mensagem de erro chega ao painel)
      return;
    }
    if (!fsOk) {
      uploadError = F("Sistema de arquivos indisponivel");
      return;
    }
    // nome seguro: letras, números, - _ . e no máximo 28 caracteres (limite do LittleFS é 31)
    String name;
    for (char c : up.filename)
      if (isalnum(c) || c == '-' || c == '_' || c == '.') name += c;
    while (name.indexOf("..") >= 0) name.replace("..", ".");  // mediaPath recusa "..": o arquivo não poderia ser apagado
    if (name.length() > 28) name = name.substring(name.length() - 28);
    if (!isJpg(name) && !isGif(name)) {
      uploadError = F("Use JPG ou GIF");
      return;
    }
    const String target = String(F("/image/")) + name;  // só vira uploadPath depois das recusas: abortar não pode apagar um arquivo que existia
    static_assert(ALBUM_MAX_UPLOAD == 100, "atualize tambem a mensagem de album cheio");
    if ((!albumListComplete || album.size() >= ALBUM_MAX_UPLOAD) && !LittleFS.exists(target)) {
      uploadError = tr("Album cheio (maximo 100 fotos e GIFs): apague alguns", "Album full (100 photos and GIFs at most): delete some", "Album lleno (maximo 100 fotos y GIF): borra algunos");
      return;
    }
    FSInfo fi;
    LittleFS.info(fi);
    if (fi.totalBytes - fi.usedBytes < 16384) {
      uploadError = F("Memoria cheia");
      return;
    }
    if (!LittleFS.exists("/image")) LittleFS.mkdir("/image");
    uploadPath = target;
    uploadFile = LittleFS.open(uploadPath, "w");
    if (!uploadFile) uploadError = F("Falha ao criar arquivo");
    else photoGate.begin(true, 3 * 1024 * 1024);
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!photoGate.active) return;
    if (!photoGate.take(up.currentSize)) uploadError = F("Arquivo grande demais");
    else if (uploadFile.write(up.buf, up.currentSize) != up.currentSize) uploadError = F("Memoria cheia");
    if (uploadError.length()) {
      photoGate.stop();
      uploadFile.close();
      LittleFS.remove(uploadPath);
    }
  } else if (up.status == UPLOAD_FILE_END || up.status == UPLOAD_FILE_ABORTED) {
    photoGate.stop();
    if (uploadFile) uploadFile.close();
    if (up.status == UPLOAD_FILE_ABORTED && uploadPath.length()) LittleFS.remove(uploadPath);
    if (up.status == UPLOAD_FILE_END && !uploadError.length() && isGif(uploadPath) && !validGif(uploadPath)) {
      LittleFS.remove(uploadPath);
      uploadError = tr("GIF fora do padrao", "Unsupported GIF", "GIF fuera de norma");
    } else if (up.status == UPLOAD_FILE_END && !uploadError.length() && isJpg(uploadPath)) {
      JpgResult r = validJpg(uploadPath);
      if (r == JPG_NOMEM) {  // falta de RAM não prova nada sobre o arquivo: a foto fica e o álbum a confere ao desenhar
        uploadError = tr("Foto salva, mas sem memoria para conferir agora", "Photo saved, but no memory to check it now", "Foto guardada, pero sin memoria para comprobarla ahora");
      } else if (r != JPG_OK) {
        LittleFS.remove(uploadPath);
        uploadError = tr("JPG fora do padrao", "Unsupported JPG", "JPG fuera de norma");
      }
    }
    rebuildAlbum();
  }
}

static void sendFiles() {
  if (!readOk()) return;
  String j;
  j.reserve(704);
  jsonBegin();
  j = F("{\"files\":[");
  bool first = true;
  for (size_t i = 0; i < album.size(); i++) {
    const char *n = album[i];
    File f = LittleFS.open(n, "r");
    if (!first) j += ',';
    first = false;
    j += F("{\"n\":\"");
    jsonEscapeAppend(j, n);
    j += F("\",\"s\":");
    j += (uint32_t)(f ? f.size() : 0);
    j += '}';
    if (f) f.close();
    if (j.length() > 640) jsonFlush(j);
  }
  j += "]}";
  jsonEnd(j);
}

// ---------- painel na memória de arquivos ----------
// O painel (~19 KB comprimido) não ocupa a flash do programa: fica em /www/<hash>.gz, onde <hash> são os
// 24 primeiros hex do SHA-256 do arquivo, calculado aqui ao receber. O firmware só serve o arquivo com o
// PANEL_HASH desta versão (web.h); sem ele, manda o carregador, que baixa o painel do site (com SRI) e
// envia para /api/panel. Um arquivo qualquer enviado ali só ganha outro nome e nunca é servido; aceitar
// outros hashes deixa o painel instalar o da próxima versão antes de gravar o firmware novo.
File panelUpload;

static UploadGate panelGate;

static br_sha256_context panelSha;

static String panelResult;

static void handlePanelUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    if (panelUpload) panelUpload.close();
    panelGate.begin(false, 0);
    panelResult = "";
    if (!panelOk() || !uploadAuthed()) {
      server.client().stop();  // sem login: não lê o painel recusado
      return;
    }
    if (!fsOk) return;
    if (!LittleFS.exists("/www")) LittleFS.mkdir("/www");
    panelUpload = LittleFS.open(F("/www/_novo"), "w");
    if (!panelUpload) return;
    br_sha256_init(&panelSha);
    panelGate.begin(true, 65536);
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!panelGate.active) return;
    if (!panelGate.take(up.currentSize) || panelUpload.write(up.buf, up.currentSize) != up.currentSize) {
      panelGate.stop();
      panelUpload.close();
      LittleFS.remove(F("/www/_novo"));
      return;
    }
    br_sha256_update(&panelSha, up.buf, up.currentSize);
  } else if (up.status == UPLOAD_FILE_END || up.status == UPLOAD_FILE_ABORTED) {
    bool ok = panelGate.active && up.status == UPLOAD_FILE_END && panelGate.bytes > 18;
    panelGate.stop();
    if (panelUpload) panelUpload.close();
    if (!ok) {
      LittleFS.remove(F("/www/_novo"));
      return;
    }
    uint8_t d[32];
    br_sha256_out(&panelSha, d);
    char hex[25];
    for (int i = 0; i < 12; i++) snprintf(hex + i * 2, 3, "%02x", d[i]);
    String name = String("/www/") + hex + ".gz";
    LittleFS.remove(name);
    LittleFS.rename(F("/www/_novo"), name);
    // guarda só o desta versão e o recém-chegado (o da próxima, durante uma atualização)
    Dir dir = LittleFS.openDir("/www");
    std::vector<String> old;
    while (dir.next())
      if (dir.fileName() != String(hex) + ".gz" && !dir.fileName().equals(F(PANEL_HASH ".gz"))) old.push_back(dir.fileName());
    for (const String &n : old) LittleFS.remove("/www/" + n);
    panelResult = hex;
  }
}

// ETag = PANEL_HASH: o navegador revalida sempre (no-cache) e, com o painel desta versão em cache, recebe 304 sem
// corpo em vez dos ~30 KB. Depois de um OTA o hash é outro, então o If-None-Match antigo não bate e vem o painel
// novo. O 304 só sai depois do login (readOk) e só com /www/<hash>.gz presente: o carregador não leva ETag.
static void sendPanel() {
  if (!readOk()) return;  // com senha, o navegador pede o login já ao abrir o painel
  secHeaders();
  server.sendHeader("Cache-Control", "no-cache");  // depois de atualizar o firmware, o navegador busca o painel novo
  File f = fsOk ? LittleFS.open("/www/" PANEL_HASH ".gz", "r") : File();
  if (f) {
    server.sendHeader(F("ETag"), F("\"" PANEL_HASH "\""));
    // Comparar pelo tamanho também: o core 3.1.2 "limpa" o cabeçalho de um pedido para o outro com String::clear(),
    // que só zera o tamanho e deixa os bytes. Pelo c_str(), um pedido sem If-None-Match via o ETag do pedido anterior
    // e recebia 304 vazio (página em branco, até em aba anônima) até o relógio reiniciar.
    const String &inm = server.header(F("If-None-Match"));
    if (inm.length() == sizeof("\"" PANEL_HASH "\"") - 1 && !strcmp_P(inm.c_str(), PSTR("\"" PANEL_HASH "\""))) server.send(304);
    else server.streamFile(f, "text/html");  // .gz: o servidor manda "Content-Encoding: gzip"
    f.close();
    return;
  }
  server.sendHeader("Content-Encoding", "gzip");
  server.send_P(200, "text/html", (PGM_P)LOADER_HTML_GZ, sizeof(LOADER_HTML_GZ));
}

// Miniapp instalado com um firmware anterior: o <id>.txt tem só 3 linhas, sem os campos de fora. Acha os campos lendo
// o .json em pedaços de 64 B, sem carregar o pacote no motor (o que trocaria o mostrador ativo). Só lê: quem chama
// grava a 4ª linha depois de percorrer o diretório (facesFieldsSave), uma vez só por pacote.
static String facesFieldsScan(const String &id) {
  File j = LittleFS.open("/faces/" + id + ".json", "r");
  if (!j) return String();
  FieldScan sc;
  sc.begin();
  uint8_t b[64];
  for (int n; (n = j.read(b, sizeof b)) > 0;)
    for (int i = 0; i < n; i++) sc.feed((char)b[i]);
  j.close();
  return String(sc.out);
}

// grava a 4ª linha dos .txt antigos achados na listagem: "id\tcampos\n" por pacote. Mostrador comum também
// ganha a linha (vazia), e da próxima listagem em diante nada é lido nem gravado de novo.
static void facesFieldsSave(const String &pend) {
  for (int a = 0, e; (e = pend.indexOf('\n', a)) > a; a = e + 1) {
    int tab = pend.indexOf('\t', a);
    File t = LittleFS.open("/faces/" + pend.substring(a, tab) + ".txt", "a");
    if (!t) continue;
    t.print(pend.substring(tab + 1, e));
    t.print('\n');
    t.close();
  }
}
