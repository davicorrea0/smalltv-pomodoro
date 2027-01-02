// Atualização pela rede: conferência da assinatura, descompactação e modo de recuperação.
#include "../app.h"
#include <bearssl/bearssl_hash.h>
#include <bearssl/bearssl_rsa.h>
#include <StackThunk.h>
#include "../ota_key.h"
#include "../src/uzlib/uzlib.h"

static OtaCheck ota;

// Motivo da recusa no idioma do relógio (o tr() corta em 47 bytes). Vai para a tela do painel e do /update depois de "Update error: ".
static void addTr(String &o, PGM_P pt, PGM_P en, PGM_P es);  // web_portal.cpp
static void otaErrTr(PGM_P pt, PGM_P en, PGM_P es) { ota.err = String(); addTr(ota.err, pt, en, es); }
#define OTA_ERR(pt, en, es) otaErrTr(PSTR(pt), PSTR(en), PSTR(es))

static const uint32_t CRC_NIB[16] PROGMEM = {
  0x00000000, 0x04C11DB7, 0x09823B6E, 0x0D4326D9,
  0x130476DC, 0x17C56B6B, 0x1A864DB2, 0x1E475005,
  0x2608EDB8, 0x22C9F00F, 0x2F8AD6D6, 0x2B4BCB61,
  0x350C9B64, 0x31CD86D3, 0x3C8EA00A, 0x384FBDBD
};

static void otaConsume(const uint8_t *p, size_t n) {
  for (size_t i = 0; i < n && !ota.err.length(); i++, ota.got++) {
    uint32_t o = ota.got;
    uint8_t v = p[i];
    if ((o == 0 || o == 4096) && v != 0xE9) OTA_ERR("não é um firmware do ESP8266", "not an ESP8266 firmware", "no es un firmware del ESP8266");
    if (o >= 4112 && o < 4120) {
      ota.field[o - 4112] = v;
      v = 0;  // os campos de tamanho e CRC entram zerados na conta
      if (o == 4119) {
        memcpy(&ota.size, ota.field, 4);
        memcpy(&ota.want, ota.field + 4, 4);
        uint32_t room = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000;
        if (ota.size < 4120 || (!ota.gz && ota.size > room)) OTA_ERR("tamanho inválido ou sem espaço", "invalid size or no room", "tamaño inválido o sin espacio");  // .gz: conferido em otaVerifyGz
      }
    }
    if (ota.size && o >= ota.size) OTA_ERR("arquivo maior que o indicado", "file larger than declared", "archivo mayor que lo indicado");
    uint32_t c = ota.crc;
    c = (c << 4) ^ pgm_read_dword(&CRC_NIB[((c >> 28) ^ (v >> 4)) & 0xF]);
    c = (c << 4) ^ pgm_read_dword(&CRC_NIB[((c >> 28) ^ v) & 0xF]);
    ota.crc = c;
  }
}

// ---------- atualização comprimida (.bin.gz) ----------
// O .gz ocupa ~74% do firmware, então cabe mais firmware na área de 1 MB: a versão nova não precisa
// mais caber inteira ao lado da atual. O .gz é gravado no FIM da área e o gerenciador de boot (eboot)
// descompacta no reinício, por cima do firmware atual, setor por setor. Um .gz corrompido deixaria o
// relógio sem firmware; por isso, antes de liberar a troca, o relógio lê o .gz gravado, descompacta
// tudo e confere: CRC do .gz, cabeçalho, tamanho e CRC da imagem (otaConsume) e que a imagem
// descompactada não alcança o .gz que o eboot ainda vai ler. Se algo falhar, a troca é cancelada.
// Janela de 8 KB (compilar.sh comprime assim): um .gz com janela maior é recusado pelo uzlib.
static uint32_t gzAddr, gzEnd;

static uint8_t *gzBuf;

static int gzRead(struct uzlib_uncomp *m) {
  if (gzAddr >= gzEnd) return -1;
  uint32_t n = gzEnd - gzAddr < 512 ? gzEnd - gzAddr : 512;
  if (!ESP.flashRead(gzAddr, gzBuf, n)) return -1;
  gzAddr += n;
  m->source = gzBuf + 1;
  m->source_limit = gzBuf + n;
  return gzBuf[0];
}

static bool otaVerifyGz() {
  eboot_command cmd;
  if (eboot_command_read(&cmd) || cmd.action != ACTION_COPY_RAW) {
    OTA_ERR("troca não agendada", "the swap was not scheduled", "cambio no programado");
    return false;
  }
  uint32_t src = cmd.args[0];
  uint8_t *dict = (uint8_t *)malloc(8192), out[256];
  TINF_DATA *d = (TINF_DATA *)calloc(1, sizeof(TINF_DATA));  // ~1,2 KB de tabelas: fora da pilha
  gzBuf = (uint8_t *)malloc(512);
  if (dict && gzBuf && d) {
    gzAddr = src;
    gzEnd = src + cmd.args[2];
    uzlib_init();
    d->source_read_cb = gzRead;
    uzlib_uncompress_init(d, dict, 8192);
    int res = uzlib_gzip_parse_header(d);
    ota.got = ota.size = ota.want = 0;  // otaConsume confere agora a imagem descompactada
    ota.crc = 0xFFFFFFFF;
    while (res == TINF_OK && !ota.err.length()) {
      d->dest_start = d->dest = out;
      d->dest_limit = out + sizeof out;
      res = uzlib_uncompress_chksum(d);
      if (res == TINF_OK || res == TINF_DONE) otaConsume(out, d->dest - out);
      yield();
    }
    if (ota.err.length()) {}
    else if (res != TINF_DONE) OTA_ERR("arquivo comprimido corrompido", "corrupted compressed file", "archivo comprimido dañado");
    else if (ota.got < 4120 || ota.got != ota.size) OTA_ERR("arquivo incompleto", "incomplete file", "archivo incompleto");
    else if (ota.crc != ota.want) OTA_ERR("arquivo corrompido (CRC)", "corrupted file (CRC)", "archivo dañado (CRC)");
    else if (ota.size > src) OTA_ERR("firmware grande demais para descompactar", "firmware too large to unpack", "firmware demasiado grande para descomprimir");
    else {
      // O eboot não lê o tamanho do gzip: usa os 4 ÚLTIMOS bytes da área gravada como o tamanho da
      // imagem. Qualquer coisa depois do gzip (como os 260 bytes de assinatura da 1.20.0) vira o
      // tamanho, e o eboot grava só o começo por cima do setor 0 e apaga o próprio gerenciador de
      // boot: o relógio não liga mais. Só libera a troca se esse número for o da imagem conferida.
      uint8_t t[4];
      if (cmd.args[2] < 4 || !ESP.flashRead(src + cmd.args[2] - 4, t, 4)) OTA_ERR("fim do arquivo ilegível", "unreadable end of file", "final del archivo ilegible");
      else if ((uint32_t)(t[0] | t[1] << 8 | t[2] << 16 | (uint32_t)t[3] << 24) != ota.got)
        OTA_ERR("dados depois do gzip: envie o .bin.gz sem a assinatura colada, ou o .bin", "extra data after the gzip: send the .bin.gz without the signature appended, or the .bin", "datos después del gzip: envía el .bin.gz sin la firma añadida, o el .bin");
    }
  } else OTA_ERR("sem memória para conferir", "not enough memory to verify", "sin memoria para verificar");
  free(dict);
  free(gzBuf);
  free(d);
  if (ota.err.length()) eboot_command_clear();  // cancela a troca: o firmware atual continua
  return !ota.err.length();
}

// ---------- assinatura das atualizações ----------
// Pela rede, o relógio só troca de firmware se o arquivo vier com a assinatura do projeto: RSA-2048 sobre o
// SHA-256 do arquivo exatamente como enviado (.bin ou .bin.gz), em base64 no cabeçalho X-Firmware-Sig.
// A assinatura NÃO vai dentro do arquivo: na 1.20.0 ela ia no fim do .bin.gz e o eboot usou os 4 últimos
// bytes como tamanho da imagem, apagando o gerenciador de boot. Também não usa a assinatura do Updater do
// núcleo (que espera o mesmo sufixo). A conta é feita antes de Update.end(true): sem assinatura válida
// nada é agendado e o firmware atual continua. O modo de recuperação (físico: rede própria com a senha na
// tela) aceita firmware sem assinatura, para voltar ao original ou se a chave se perder.
// Só a conta RSA do BearSSL (i15, a menor), com a chave em bytes: as classes do núcleo (PublicKey,
// SigningVerifier) trazem junto o leitor de PEM e as curvas elípticas, ~30 KB a mais no firmware.
// A conta roda na pilha extra do núcleo (6,2 KB, alocada só durante a conferência).
extern "C" uint32_t thunk_br_rsa_i15_pkcs1_vrfy(const unsigned char *x, size_t xlen, const unsigned char *oid,
                                                size_t hlen, const br_rsa_public_key *pk, unsigned char *out);

make_stack_thunk(br_rsa_i15_pkcs1_vrfy);

// Compartilhado com o envio do painel (web_uploads.cpp): um envio por vez, ver uploadFile.
// Alocado apenas durante o envio OTA ou de painel (economiza 112 B de .bss permanente).
static br_sha256_context *uploadSha = nullptr;

static bool uploadShaBegin() {
  if (!uploadSha) uploadSha = (br_sha256_context *)malloc(sizeof(br_sha256_context));
  if (!uploadSha) return false;
  br_sha256_init(uploadSha);
  return true;
}

static void uploadShaFree() {
  free(uploadSha);
  uploadSha = nullptr;
}

// A assinatura (256 bytes) só existe durante o envio: alocada aqui e liberada no fim (ou ao abortar), em vez de
// ocupar a RAM fixa o tempo todo.
static uint8_t *otaSig = nullptr;

static bool otaSigGiven;

static void otaSigFree() {
  free(otaSig);
  otaSig = nullptr;
  otaSigGiven = false;
  uploadShaFree();
}

static void otaSigBegin() {
  otaSigFree();
  if (!uploadShaBegin()) {
    OTA_ERR("sem memória", "out of memory", "sin memoria");
    return;
  }
  const String &b64 = server.header(F("X-Firmware-Sig"));
  if (b64.length() < 340 || b64.length() > 348) return;  // 256 bytes = 344 caracteres
  char buf[264];
  base64_decodestate st;
  base64_init_decodestate(&st);
  if (base64_decode_block(b64.c_str(), b64.length(), buf, &st) != 256) return;
  otaSig = (uint8_t *)malloc(256);
  if (!otaSig) return;
  memcpy(otaSig, buf, 256);
  otaSigGiven = true;
}

static bool otaSigOk() {
  if (recoveryMode) return true;
  if (!otaSigGiven) {
    OTA_ERR("firmware sem assinatura: use o arquivo do site ou o modo de recuperação", "unsigned firmware: use the file from the site or recovery mode", "firmware sin firma: usa el archivo del sitio o el modo de recuperación");
    return false;
  }
  if (ESP.getMaxFreeBlockSize() < 7500) {  // a conta usa uma pilha extra de 6,2 KB
    OTA_ERR("sem memória para conferir a assinatura", "not enough memory to check the signature", "sin memoria para verificar la firma");
    return false;
  }
  uint8_t n[sizeof OTA_KEY_N], e[sizeof OTA_KEY_E], want[32], got[32];
  memcpy_P(n, OTA_KEY_N, sizeof n);  // o BearSSL lê a chave byte a byte: precisa estar na RAM
  memcpy_P(e, OTA_KEY_E, sizeof e);
  br_rsa_public_key key = {n, sizeof n, e, sizeof e};
  if (!uploadSha) {
    OTA_ERR("sem memória", "out of memory", "sin memoria");
    return false;
  }
  br_sha256_out(uploadSha, want);
  stack_thunk_add_ref();
  bool ok = thunk_br_rsa_i15_pkcs1_vrfy(otaSig, 256, BR_HASH_OID_SHA256, sizeof got, &key, got) &&
            !memcmp(got, want, sizeof got);
  stack_thunk_del_ref();
  if (!ok) OTA_ERR("assinatura inválida: o .sig não é deste arquivo", "invalid signature: the .sig is not for this file", "firma inválida: el .sig no es de este archivo");
  return ok;
}

// Desiste do envio. O Update.end() sem argumento NÃO é só "fechar": no núcleo 3.1.2, se todos os bytes pedidos já
// foram gravados (isFinished), ele agenda a troca no eboot mesmo sem a assinatura conferida (Content-Length igual ao
// tamanho do arquivo, ou o último pedaço que completa o envio logo antes de uma falha). Por isso o comando do eboot é
// sempre apagado depois, em toda falha, em todo aborto e no início de cada envio autorizado (um segundo arquivo no
// mesmo POST também passa por aqui e não pode herdar o comando do primeiro).
static void otaCancel() {
  Update.end();
  eboot_command_clear();
}

// Tela da atualização (ui.cpp): "Atualizando" com barra e porcentagem durante o envio, "Reiniciando" no fim e,
// se algo falhar depois do primeiro pedaço, "Não atualizou" por 10 s; aí o loop volta ao mostrador (ou ao QR da
// rede temporária). Só desenha: nada aqui muda a ordem de begin/write/end, a assinatura ou o comando do eboot.
static uint32_t otaFailUntil;  // tela de falha na frente até este millis() (0: nenhuma)

static void otaFailScreen() {
  if (otaFailUntil) return;
  uiUpdateFail();
  otaFailUntil = (millis() + 10000) | 1;
}

bool otaHold() {
  if (!otaFailUntil) return false;
  if ((int32_t)(millis() - otaFailUntil) < 0) return true;
  otaFailUntil = 0;
  setupQrShown = -1;  // recuperação e configuração: o QR volta
  uiInvalidate();
  return false;
}

void setupUpdate() {
  auto authOk = [] {
    if (!panelOk()) return false;
    if (recoveryMode) return true;
    return uploadAuthed();
  };
  server.on("/update", HTTP_GET, [] {
    if (!hostOk()) { deny(); return; }
    if (!recoveryMode && !authed()) return;
    secHeaders();
    server.sendHeader(F("Cache-Control"), F("no-store"));
    PageLang lang;
    String p = F("<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>SmallTV</title>"
                 "<style>body{font:16px system-ui;background:#111;color:#eee;max-width:420px;margin:auto;padding:20px}"
                 "a{color:#8fb4ff;text-decoration:none;font-size:14px}h2{margin-top:12px}"
                 "input,button{width:100%;box-sizing:border-box;padding:12px;margin:8px 0;border-radius:10px;border:1px solid #333;background:#1c1c1c;color:#eee;font:inherit}"
                 "button{background:#ff5a47;border:0;font-weight:700;cursor:pointer}button:disabled{opacity:.55}"
                 "progress{width:100%;accent-color:#ff5a47;margin:6px 0}#st{min-height:20px;font-size:14px;color:#ffb4a8}</style><a href=/>&larr; SmallTV</a><h2>");
    p += tr("Atualizar firmware", "Update firmware", "Actualizar firmware");
    p += F("</h2><form method=post enctype=multipart/form-data><input type=file name=firmware accept=.bin,.gz required>");
    if (!recoveryMode) {  // fora do modo de recuperação só entra firmware assinado: o .sig vem junto no site
      p += tr("Assinatura (.sig)", "Signature (.sig)", "Firma (.sig)");
      p += F("<input type=file name=sig accept=.sig required>");
    }
    p += F("<button id=go>");
    p += tr("Enviar", "Upload", "Enviar");
    // Só o firmware vai no corpo; a assinatura segue em base64 no cabeçalho X-Firmware-Sig.
    p += F("</button></form><progress id=p max=100 hidden></progress><p id=st></p><small>v" FW_VERSION "</small><script>const L='");
    p += tr("Carregando...", "Loading...", "Cargando...");
    p += F("',U='");
    p += tr("Atualizando...", "Updating...", "Actualizando...");
    p += F("';document.forms[0].onsubmit=async e=>{e.preventDefault();const f=e.target,b=document.getElementById('go'),p=document.getElementById('p'),st=document.getElementById('st'),h={'X-SmallTV':'1'},d=new FormData();"
           "b.disabled=true;p.hidden=false;p.removeAttribute('value');st.style.color='#bbb';st.textContent=L;"
           "d.append('firmware',f.firmware.files[0]);"
           "if(f.sig&&f.sig.files[0])h['X-Firmware-Sig']=btoa(String.fromCharCode(...new Uint8Array(await f.sig.files[0].arrayBuffer())));"
           "try{const x=await new Promise((res,rej)=>{const q=new XMLHttpRequest();q.open('POST','/update');Object.entries(h).forEach(([k,v])=>q.setRequestHeader(k,v));"
           "q.upload.onprogress=v=>{if(v.lengthComputable){const n=Math.min(99,Math.round(v.loaded*100/v.total));p.value=n;st.textContent=U+' '+n+'%'}};"
           "q.onload=()=>res(q);q.onerror=()=>rej('network');q.send(d)});"
           "if(x.status>=200&&x.status<300){p.value=100;st.style.color='#3ecf7a';st.textContent='Update Success! Rebooting...';setTimeout(()=>location='/',20000)}"
           "else{b.disabled=false;p.hidden=true;st.style.color='#ffb4a8';st.textContent=x.responseText||'Update error'}}"
           "catch(e){b.disabled=false;p.hidden=true;st.style.color='#ffb4a8';st.textContent=String(e)}};</script>");
    server.send(200, "text/html", p);
  });
  server.on("/update", HTTP_POST, [authOk] {
      if (!authOk() || !ota.authOk) return askLogin();
      if (!ota.err.length() && !ota.finished) OTA_ERR("envio incompleto", "incomplete upload", "envío incompleto");
      if (ota.err.length()) {
        if (ota.begun) otaFailScreen();
        server.send(400, "text/plain", "Update error: " + ota.err);
        return;
      }
      uiUpdateDone();
      server.send(200, "text/html", F("<meta http-equiv=refresh content='20;URL=/'>Update Success! Rebooting..."));
      delay(200);
      safeRestart();
    }, [authOk] {
      HTTPUpload &up = server.upload();
      if (up.status == UPLOAD_FILE_START) {
        ota = {0, 0, 0, 0xFFFFFFFF, {0}, String(), authOk(), false, false, false};
        otaSigBegin();
        if (!ota.authOk) {
          OTA_ERR("senha", "password", "contraseña");
          server.client().stop();  // não lê firmware sem autorização
        }
        else {
          eboot_command_clear();  // nenhum comando de um envio anterior (ou de outra parte do mesmo POST) vale para este
          settingsFlush(true);
          diagBlkSample();  // minblk: o maior bloco antes de o OTA soltar o álbum e o pacote
          uiOffscreenRelease();
          if (inAlbum) stopAlbum();  // libera RAM e o LittleFS durante a gravação
          netListenStop();
          facePackUnload();  // dicionário de 8 KB do .gz e RSA (7,5 KB contíguos) precisam do heap; o relógio recarrega o pacote se o OTA falhar
        }
      } else if (up.status == UPLOAD_FILE_WRITE && !ota.err.length()) {
        if (!ota.begun) {  // primeiro pedaço: .gz vai para o fim da área (tamanho do envio); .bin, para o espaço livre
          ota.begun = true;
          wakeScreen(120000);
          tftWake();
          otaFailUntil = 0;
          uiUpdateBegin();
          ota.gz = up.currentSize > 1 && up.buf[0] == 0x1F && up.buf[1] == 0x8B;
          uint32_t room = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000, size = room;
          if (ota.gz) {  // negativo (Content-Length: -1) virava ~4 GB e o Updater arredondava para 0: gravaria por cima do LittleFS
            const String &h = server.header("Content-Length");  // sem o cabeçalho, o toInt() leria os bytes do pedido anterior
            long cl = h.length() ? h.toInt() : 0;
            size = cl > 0 && (uint32_t)cl <= room ? (uint32_t)cl : 0;
          }
          if (!size || !Update.begin(size, U_FLASH)) { if (size) ota.err = Update.getErrorString(); else OTA_ERR("tamanho desconhecido", "unknown size", "tamaño desconocido"); }
        }
        if (!ota.gz) otaConsume(up.buf, up.currentSize);
        if (uploadSha) br_sha256_update(uploadSha, up.buf, up.currentSize);
        if (!ota.err.length() && Update.write(up.buf, up.currentSize) != up.currentSize) ota.err = Update.getErrorString();
        if (ota.err.length()) otaCancel();  // desiste: o firmware atual continua
        else if (up.contentLength > 0)  // o pedido inteiro (multipart): termina umas centenas de bytes antes de 100 %
          uiUpdateProgress((uint64_t)(up.totalSize + up.currentSize) * 100 / up.contentLength);
      } else if (up.status == UPLOAD_FILE_END && !ota.err.length()) {
        if (!ota.begun) OTA_ERR("arquivo vazio", "empty file", "archivo vacío");
        else if (ota.gz) {
          if (!otaSigOk()) otaCancel();  // assinatura antes de agendar a troca: sem ela nada muda
          else if (!Update.end(true)) ota.err = Update.getErrorString();
          else otaVerifyGz();
        } else if (ota.got < 4120 || ota.got != ota.size) OTA_ERR("arquivo incompleto", "incomplete file", "archivo incompleto");
        else if (ota.crc != ota.want) OTA_ERR("arquivo corrompido (CRC)", "corrupted file (CRC)", "archivo dañado (CRC)");
        else otaSigOk();
        if (ota.gz) {}
        else if (ota.err.length()) otaCancel();
        else if (!Update.end(true)) ota.err = Update.getErrorString();
        ota.finished = !ota.err.length();
      } else if (up.status == UPLOAD_FILE_ABORTED) {
        if (ota.authOk) otaCancel();  // também depois do fim do arquivo: sem resposta nem reinício, a troca não pode ficar agendada
        OTA_ERR("envio interrompido", "upload interrupted", "envío interrumpido");
      }
      if (up.status == UPLOAD_FILE_END || up.status == UPLOAD_FILE_ABORTED) {
        otaSigFree();
      }
      if (ota.begun && ota.err.length()) otaFailScreen();
      yield();
    });
}

// Só redesenha ao mudar de etapa: o QR fica estável para a câmera, sem animação nem piscada.
int8_t setupQrShown = -1;

void setupQrScreen(bool recovery) {
  bool connected = WiFi.softAPgetStationNum() > 0;
  if (setupQrShown == (int8_t)connected) return;
  setupQrShown = connected;
  lcdViewActive = false;  // QR exige gama neutro; não reaplica a cor quente entre as duas etapas
  // QR em preto/branco, mesmo se o tema salvo for um LCD verde ou estiver com cor quente à noite.
  // Os laços de configuração/recuperação não reaplicam o gama; o reinício retoma os ajustes salvos.
  if (tftReady && warmSent != 0) {
    warmApplyState([](uint8_t c, uint8_t *d, uint8_t n) { tft.sendCommand(c, d, n); }, 0);
    warmSent = 0;
  }
  String ip = WiFi.softAPIP().toString();
  uiWifiSetup(recovery ? RECOVERY_AP : AP_NAME, cfg.apPass, ip.c_str(), connected, recovery);
}

void startRecovery() {
  newFormToken();
  updateBrightness(true);  // a recuperação precisa aparecer mesmo com o brilho noturno em 0
  WiFi.mode(WIFI_AP);
  WiFi.softAP(RECOVERY_AP, cfg.apPass);
  setupQrShown = -1;
  setupQrScreen(true);
  server.on("/", HTTP_GET, [] {
    if (!hostOk()) { deny(); return; }
    secHeaders();
    server.sendHeader(F("Cache-Control"), F("no-store"));
    PageLang lang;  // idioma do navegador enquanto os ajustes são os de fábrica (ver pageLang)
    String p = F("<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>SmallTV</title>"
                 "<style>body{font:16px system-ui;background:#111;color:#eee;max-width:420px;margin:auto;padding:20px}"
                 "button,a{display:block;width:100%;box-sizing:border-box;text-align:center;padding:12px;margin:8px 0;border-radius:10px;"
                 "border:1px solid #333;background:#1c1c1c;color:#eee;font:inherit;text-decoration:none}.p{background:#ff5a47;color:#111;border:0;font-weight:700}.k{padding:12px;border-radius:10px;background:#16351f;color:#b9f5cb}.d{border-color:#a33;color:#ffb4a8}</style><h2>");
    p += tr("Modo de recuperação", "Recovery mode", "Modo de recuperación");
    p += F("</h2><p>v" FW_VERSION " &middot; ");
    p += WiFi.status() == WL_CONNECTED ? ipString() : String(F("192.168.4.1"));
    p += F("</p>");
    const String ok = server.arg("ok");  // o que acabou de ser feito (o POST volta para cá)
    if (ok == "1" || ok == "2") {
      p += F("<p class=k>");
      if (ok == "1") addTr(p, PSTR("Ajustes de fábrica aplicados. Reinicie para usar."), PSTR("Default settings applied. Restart to use them."), PSTR("Ajustes de fábrica aplicados. Reinicia para usarlos."));
      else addTr(p, PSTR("Wi-Fi esquecido. Reinicie para escolher outra rede."), PSTR("Wi-Fi forgotten. Restart to pick another network."), PSTR("Wi-Fi olvidado. Reinicia para elegir otra red."));
      p += F("</p>");
    }
    p += F("<a class=p href=/update>");
    p += tr("Atualizar firmware", "Update firmware", "Actualizar firmware");
    p += F("</a><a href=/api/stats download=historico.json>");
    p += tr("Baixar histórico de focos", "Download focus history", "Descargar historial");
    p += F("</a><form method=post action=/rec/factory onsubmit=\"return confirm(this.dataset.q)\" data-q=\"");
    addTr(p, PSTR("Voltar aos ajustes de fábrica? As fotos, o histórico e o Wi-Fi ficam."), PSTR("Reset settings to defaults? Photos, history and Wi-Fi are kept."), PSTR("¿Restablecer los ajustes? Las fotos, el historial y el Wi-Fi se conservan."));
    p += F("\">");
    p += formTokenField(); p += F("<button>");
    p += tr("Voltar aos ajustes de fábrica", "Reset settings to defaults", "Restablecer ajustes");
    p += F("</button></form><form method=post action=/rec/wifi onsubmit=\"return confirm(this.dataset.q)\" data-q=\"");
    addTr(p, PSTR("Esquecer todas as redes Wi-Fi salvas?"), PSTR("Forget all saved Wi-Fi networks?"), PSTR("¿Olvidar todas las redes Wi-Fi guardadas?"));
    p += F("\">");
    p += formTokenField(); p += F("<button>");
    p += tr("Esquecer o Wi-Fi", "Forget Wi-Fi", "Olvidar el Wi-Fi");
    p += F("</button></form><form method=post action=/rec/restart>");
    p += formTokenField(); p += F("<button class=p>");
    p += tr("Reiniciar normalmente", "Restart normally", "Reiniciar normalmente");
    p += F("</button></form><form method=post action=/rec/wipe onsubmit=\"return confirm(this.dataset.q)\" data-q=\"");
    p += tr("Apagar fotos, histórico, ajustes e Wi-Fi?", "Erase photos, history, settings and Wi-Fi?", "¿Borrar fotos, historial, ajustes y Wi-Fi?");
    p += F("\">");
    p += formTokenField(); p += F("<button class=d>");
    p += tr("Apagar todos os dados pessoais", "Erase all personal data", "Borrar todos los datos personales");
    p += F("</button></form>");
    server.send(200, "text/html", p);
  });
  auto done = [](const __FlashStringHelper *to) {
    server.sendHeader("Location", to);
    server.send(303, "text/plain", "ok");
  };
  server.on("/rec/factory", HTTP_POST, [done] {
    if (!hostOk() || !formOk()) { deny(); return; }
    uint8_t lang = cfg.lang;
    defaultSettings();
    cfg.lang = lang == LANG_PACK ? 1 : lang;  // o pacote de idioma pode ser a causa das quedas: volta ao inglês
    saveSettings();
    done(F("/?ok=1"));
  });
  server.on("/rec/wifi", HTTP_POST, [done] {
    if (!hostOk() || !formOk()) { deny(); return; }
    WiFi.persistent(true);
    WiFi.disconnect(true);
    prevWifiClear();
    done(F("/?ok=2"));
  });
  server.on("/rec/restart", HTTP_POST, [] {
    if (!hostOk() || !formOk()) { deny(); return; }
    server.send(200, "text/plain", "ok");
    delay(300);
    safeRestart();
  });
  // antes de doar ou vender o relógio: a flash não é criptografada, então apaga de fato
  // (arquivos, ajustes com senhas, rede salva) e volta como saído da caixa
  server.on("/rec/wipe", HTTP_POST, [] {
    if (!hostOk() || !formOk()) { deny(); return; }
    server.send(200, "text/plain", "ok");
    delay(300);
    langPackClose();
    LittleFS.end();
    bool fmtOk = LittleFS.format();
    for (int i = 0; i < EE_SIZE; i++) EEPROM.write(i, 0);  // inclui a rede anterior (PrevWifi)
    if (fsLayout2() && fmtOk) {  // memória já formatada: sem a marca o próximo início formataria de novo e ofereceria um backup que não existe
      fsMark = {FS_MAGIC, 0};
      EEPROM.put(FS_OFF, fsMark);
    }
    EEPROM.commit();
    WiFi.persistent(true);
    WiFi.disconnect(true);
    ESP.eraseConfig();
    sessionRtcClear();  // redefinição: o Pomodoro não volta depois do reinício
    delay(300);
    ESP.restart();
  });
  server.on("/api/stats", HTTP_GET, sendStats);
  server.collectHeaders("X-SmallTV", "Authorization", "Content-Length", "X-Firmware-Sig", "Accept-Language");
  setupUpdate();
  server.begin();
}
