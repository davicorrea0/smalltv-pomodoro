// Uploads multipart do painel e de miniapps (foto/GIF, capa ao vivo, pacote do painel).
// Todos usam o mesmo File uploadFile (um envio por vez).
#include "../app.h"
#include <bearssl/bearssl_hash.h>
#include "../web.h"

static bool uploadWriteChunk(UploadGate &gate, HTTPUpload &up, bool &tooBig) {
  tooBig = !gate.take(up.currentSize);
  return !tooBig && uploadFile.write(up.buf, up.currentSize) == up.currentSize;
}

static void purgeOldPanels(const char *keepHex) {
  for (uint8_t pass = 0; pass < 8; pass++) {
    Dir dir = LittleFS.openDir(F("/www"));
    char old[4][32];
    uint8_t nOld = 0;
    while (dir.next() && nOld < 4) {
      if (dir.isDirectory()) continue;
      String fn = dir.fileName();
      if (!fn.equals(F(PANEL_HASH ".gz")) && (!keepHex || fn != String(keepHex) + ".gz")) {
        strlcpy(old[nOld], fn.c_str(), sizeof old[0]);
        nOld++;
      }
    }
    if (!nOld) break;
    bool removed = false;
    for (uint8_t i = 0; i < nOld; i++) {
      String n = old[i];
      removed |= LittleFS.remove(String(F("/www/")) + n);
    }
    yield();
    if (!removed) break;
  }
}

// Caminho de mídia válido: só dentro de /image ou /gif, sem "..".
static bool mediaPath(const String &p) {
  return (p.startsWith(F("/image/")) || p.startsWith("/gif/")) && p.indexOf("..") < 0;
}

// Arquivo de envio único (foto, pacote e painel) e SHA-256 único (firmware e painel, uploadSha em ota_update.cpp).
// Invariante: um envio por vez. O ESP8266WebServer lê o multipart inteiro dentro de um handleClient e cada handler
// reinicia o seu estado no UPLOAD_FILE_START. Se o servidor um dia virar assíncrono, isto precisa voltar a ser separado.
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
    if (!isJpg(name) && !isGif(name) && !isQoi565(name)) {
      uploadError = F("Use JPG, GIF ou Q565");
      return;
    }
    const String target = String(F("/image/")) + name;  // só vira uploadPath depois das recusas: abortar não pode apagar um arquivo que existia
    static_assert(ALBUM_MAX_UPLOAD == 100, "atualize tambem a mensagem de album cheio");
    if ((!albumListComplete || album.size() >= ALBUM_MAX_UPLOAD) && !LittleFS.exists(target)) {
      uploadError = tr("Álbum cheio (100 fotos e GIFs): apague alguns", "Album full (100 photos and GIFs): delete some", "Álbum lleno (100 fotos y GIF): borra algunos");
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
    gifOkForget();  // pode trocar um GIF já conferido, com o mesmo nome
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
      uploadError = tr("GIF fora do padrão", "Unsupported GIF", "GIF fuera de norma");
    } else if (up.status == UPLOAD_FILE_END && !uploadError.length() && isQoi565(uploadPath) && !validQoi565(uploadPath)) {
      LittleFS.remove(uploadPath);
      uploadError = tr("Q565 fora do padrão", "Unsupported Q565", "Q565 fuera de norma");
    } else if (up.status == UPLOAD_FILE_END && !uploadError.length() && isJpg(uploadPath)) {
      JpgResult r = validJpg(uploadPath);
      if (r == JPG_NOMEM) {  // falta de RAM não prova nada sobre o arquivo: a foto fica e o álbum a confere ao desenhar
        uploadError = tr("Foto salva, sem memória para conferir agora", "Photo saved, but no memory to check it now", "Foto guardada, sin memoria para comprobarla");
      } else if (r != JPG_OK) {
        LittleFS.remove(uploadPath);
        uploadError = tr("JPG fora do padrão", "Unsupported JPG", "JPG fuera de norma");
      }
    }
    rebuildAlbum();
    uploadPath = "";
  }
}

static UploadGate liveGate;
static String liveUploadErr;
static uint16_t liveUploadErrCode = 0;
static bool liveUploadSeen = false, liveUploadAuthed = false;

static void handleLiveImageUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    if (uploadFile) uploadFile.close();
    liveGate.begin(false, 0);
    liveUploadErr = "";
    liveUploadErrCode = 0;
    liveUploadSeen = true;
    liveUploadAuthed = false;
    uint16_t ac = appsUploadAuth();
    if (ac) {
      liveUploadErrCode = ac;
      liveUploadErr = FPSTR(appsAuthErrMsg(ac));
      server.client().stop();
      return;
    }
    liveUploadAuthed = true;
    if (!fsOk) {
      liveUploadErrCode = 500;
      liveUploadErr = F("Sistema de arquivos indisponivel");
      return;
    }
    const FSInfo &fi = fsInfoCached(true);
    if (fi.totalBytes - fi.usedBytes < 16384) {
      liveUploadErrCode = 507;
      liveUploadErr = F("Memoria cheia");
      return;
    }
    uploadFile = LittleFS.open(F("/live.tmp"), "w");
    if (!uploadFile) {
      liveUploadErrCode = 500;
      liveUploadErr = F("Falha ao criar arquivo");
    } else {
      liveGate.begin(true, 65536);
    }
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!liveGate.active) return;
    bool tooBig = false;
    if (!uploadWriteChunk(liveGate, up, tooBig)) {
      liveUploadErrCode = tooBig ? 413 : 507;
      liveUploadErr = tooBig ? F("Arquivo grande demais") : F("Memoria cheia");
    }
    if (liveUploadErr.length()) {
      liveGate.stop();
      uploadFile.close();
      LittleFS.remove(F("/live.tmp"));
    }
  } else if (up.status == UPLOAD_FILE_END || up.status == UPLOAD_FILE_ABORTED) {
    bool ok = liveGate.active && up.status == UPLOAD_FILE_END && liveGate.bytes > 0;
    liveGate.stop();
    if (uploadFile) uploadFile.close();
    if (up.status == UPLOAD_FILE_ABORTED) {
      if (liveUploadAuthed) LittleFS.remove(F("/live.tmp"));
      liveUploadSeen = liveUploadAuthed = false;
      liveUploadErrCode = 0;
      liveUploadErr = "";
      return;
    }
    if (!ok) {
      if (liveUploadAuthed) LittleFS.remove(F("/live.tmp"));
      if (!liveUploadErr.length()) {
        liveUploadErrCode = 400;
        liveUploadErr = F("Envio incompleto");
      }
    }
  }
}

static uint32_t showFim;
static bool showVisto;

// ---------- painel na memória de arquivos ----------
// O painel (~19 KB comprimido) não ocupa a flash do programa: fica em /www/<hash>.gz, onde <hash> são os
// 24 primeiros hex do SHA-256 do arquivo, calculado aqui ao receber. O firmware só serve o arquivo com o
// PANEL_HASH desta versão (web.h); sem ele, manda o carregador, que baixa o painel do site (com SRI) e
// envia para /api/panel. Um arquivo qualquer enviado ali só ganha outro nome e nunca é servido; aceitar
// outros hashes deixa o painel instalar o da próxima versão antes de gravar o firmware novo.
static UploadGate panelGate;

static String panelResult;
static uint8_t panelErr;  // 1 = sem memória de arquivos, 2 = memória cheia / falha de escrita, 3 = envio inválido

static void handlePanelUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    if (uploadFile) uploadFile.close();
    panelGate.begin(false, 0);
    panelResult = "";
    panelErr = 0;
    if (!panelOk() || !uploadAuthed()) {
      server.client().stop();  // sem login: não lê o painel recusado
      return;
    }
    if (!fsOk) { panelErr = 1; return; }
    if (LittleFS.exists(F("/www"))) purgeOldPanels(nullptr);
    else LittleFS.mkdir(F("/www"));
    uploadFile = LittleFS.open(F("/www/_novo"), "w");
    if (!uploadFile) { panelErr = 2; return; }
    if (!uploadShaBegin()) {
      uploadFile.close();
      LittleFS.remove(F("/www/_novo"));
      panelErr = 2;
      return;
    }
    panelGate.begin(true, 65536);
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!panelGate.active) return;
    bool lim = false;
    if (!uploadWriteChunk(panelGate, up, lim)) {
      panelErr = lim ? 3 : 2;
      panelGate.stop();
      uploadShaFree();
      uploadFile.close();
      LittleFS.remove(F("/www/_novo"));
      return;
    }
    if (uploadSha) br_sha256_update(uploadSha, up.buf, up.currentSize);
  } else if (up.status == UPLOAD_FILE_END || up.status == UPLOAD_FILE_ABORTED) {
    bool wasActive = panelGate.active;
    bool ok = wasActive && up.status == UPLOAD_FILE_END && panelGate.bytes > 18 && uploadSha != nullptr;
    panelGate.stop();
    if (uploadFile) uploadFile.close();
    if (!ok) {
      uploadShaFree();
      if (wasActive) LittleFS.remove(F("/www/_novo"));
      if (up.status == UPLOAD_FILE_ABORTED) panelResult = "";
      if (!panelErr) panelErr = 3;
      return;
    }
    uint8_t d[32];
    br_sha256_out(uploadSha, d);
    uploadShaFree();
    char hex[25];
    for (int i = 0; i < 12; i++) snprintf(hex + i * 2, 3, "%02x", d[i]);
    String name = String(F("/www/")) + hex + F(".gz");
    LittleFS.remove(name);
    if (!LittleFS.rename(F("/www/_novo"), name)) {
      LittleFS.remove(F("/www/_novo"));
      panelErr = 2;
      return;
    }
    // guarda só o desta versão e o recém-chegado (o da próxima, durante uma atualização)
    purgeOldPanels(hex);
    panelResult = hex;
  }
}

