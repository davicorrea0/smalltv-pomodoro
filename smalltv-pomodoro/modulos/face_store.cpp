// Armazenamento e carga dos pacotes de mostrador (/faces/<id>.json).
#include "../app.h"

bool idOk(const char *id) {
  if (!id || !*id) return false;
  size_t len = 0;
  for (; id[len]; len++) {
    char c = id[len];
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_') || len >= 23) return false;
  }
  return len > 0;
}

bool idOk(const String &id) { return id.length() <= 23 && idOk(id.c_str()); }

uint16_t packLoadMs = 0;  // ms da última carga que deu certo (0 = nenhuma desde que ligou)

// Lê o arquivo e carrega no motor. Em erro, msg recebe o motivo.
bool loadPackFile(const char *path, String &msg) {
  File f = fsOk ? LittleFS.open(path, "r") : File();
  if (!f) {
    msg = F("arquivo nao encontrado");
    return false;
  }
  size_t n = f.size();
  if (n == 0 || n > 24576) {
    f.close();
    msg = F("pacote vazio ou maior que 24 KB");
    return false;
  }
  char err[96];
  diagBlkSample();  // minblk: o maior bloco antes de o pacote ocupar a RAM
  uint32_t t0 = millis();
  bool ok = facePackLoadFile(f, err, sizeof err);  // em passadas: o JSON não cabe inteiro na RAM
  if (ok) packLoadMs = min<uint32_t>(millis() - t0, 65535);  // diag.pack
  f.close();
  if (!ok) msg = err;
  uiInvalidate();
  return ok;
}

bool loadPack(const char *id) {
  if (!idOk(id)) return false;
  char path[40];
  snprintf_P(path, sizeof path, PSTR("/faces/%s.json"), id);
  String msg;
  return loadPackFile(path, msg);
}

bool loadPack(const String &id) { return loadPack(id.c_str()); }

static uint32_t packRetryAt;  // próxima tentativa de packEnsureLoaded() depois de faltar memória (só vale com packRetryWait)
static bool packRetryWait;  // sem isso, o 0 inicial parecia "no futuro" depois de 24,8 dias ligado e o pacote nunca recarregava

// Volta o motor ao pacote salvo nas configurações (ou o libera, se o ativo é um embutido). Pacote ausente ou inválido
// volta ao Matriz; se o que faltou foi memória agora, o mostrador fica e packEnsureLoaded() tenta de novo em 2 s (antes,
// uma falta de RAM passageira depois de instalar um pacote trocava o mostrador da pessoa pelo Matriz).
void restoreActivePack() {
  String msg;
  if (cfg.theme == THEME_PACK && idOk(cfg.facePkg)) {
    char path[40];
    snprintf_P(path, sizeof path, PSTR("/faces/%s.json"), cfg.facePkg);
    if (loadPackFile(path, msg)) return;
  }
  facePackUnload();
  if (cfg.theme == THEME_PACK && (msg.indexOf(F("sem memoria")) >= 0 || msg.indexOf(F("NoMemory")) >= 0)) {
    packRetryAt = millis() + 2000;
    packRetryWait = true;
    uiInvalidate();
    return;
  }
  if (cfg.theme == THEME_PACK) cfg.theme = THEME_MATRIX;
  uiInvalidate();
}

// Recarrega o pacote ativo que o álbum ou o OTA tiraram da RAM (só o relógio precisa dele). Diferente de
// restoreActivePack(), nunca mexe em cfg.theme: se faltar memória agora, tenta de novo em 2 s e a tela mostra
// "Pacote ausente" até lá. Pacote apagado de verdade já é tratado na hora da remoção (/api/facedelete).
void packEnsureLoaded() {
  if (cfg.theme != THEME_PACK || previewActive() || facePackLoaded()) return;
  if (packRetryWait && (int32_t)(millis() - packRetryAt) < 0) return;
  packRetryWait = false;
  if (!loadPack(cfg.facePkg)) { packRetryAt = millis() + 2000; packRetryWait = true; }
}

File packUpload;

String packUploadError;

static UploadGate packGate;

bool packFaceReady = false;

// Recebe "face" (o .json) e, opcional, "preview" (o .png) em arquivos temporários.
void handlePackUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    if (packUpload) packUpload.close();
    packGate.begin(false, 0);
    if (up.name == "face") { packUploadError = ""; packFaceReady = false; }
    if (!panelOk() || !uploadAuthed()) {
      packUploadError = F("Proibido");
      server.client().stop();  // sem login: não lê o pacote recusado (com login, a mensagem de erro chega ao painel)
      return;
    }
    if (up.name != "face" && up.name != "preview") { packUploadError = F("Campo invalido"); return; }
    if (packUploadError.length()) return;
    if (!fsOk) {
      packUploadError = F("Sistema de arquivos indisponivel");
      return;
    }
    if (!LittleFS.exists("/faces")) LittleFS.mkdir("/faces");
    if (up.name == "face") { LittleFS.remove("/faces/_novo.json"); LittleFS.remove("/faces/_novo.png"); }
    packUpload = LittleFS.open(up.name == "preview" ? "/faces/_novo.png" : "/faces/_novo.json", "w");
    if (!packUpload) { packUploadError = F("Falha ao criar arquivo"); return; }
    packGate.begin(true, up.name == "face" ? 24576 : 65536);
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!packGate.active) return;
    if (!packGate.take(up.currentSize)) packUploadError = F("Arquivo grande demais");
    else if (packUpload.write(up.buf, up.currentSize) != up.currentSize) packUploadError = F("Memoria cheia");
    if (packUploadError.length()) { packUpload.close(); packGate.stop(); }
  } else if (up.status == UPLOAD_FILE_END || up.status == UPLOAD_FILE_ABORTED) {
    if (packUpload) packUpload.close();
    if (up.status == UPLOAD_FILE_ABORTED) packUploadError = F("Envio interrompido");
    if (packGate.active && !packUploadError.length() && up.name == "face") packFaceReady = true;
    packGate.stop();
    if (packUploadError.length()) packFaceReady = false;
  }
}
