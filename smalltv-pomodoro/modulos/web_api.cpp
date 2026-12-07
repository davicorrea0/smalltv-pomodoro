// Rotas REST (/api/...), listagem/instalação de mostradores e servidor web principal.
#include "../app.h"
#include "../appdata.h"
#include "../sessoes.h"

static uint32_t showFim;
static bool showVisto;

static void handleHooksGet() {
  server.sendHeader("Cache-Control", F("no-store"));
  String j;
  j.reserve((hookWork.length() + hookBreak.length()) * 2 + 20);
  j = F("{\"w\":\"");
  jsonEscapeAppend(j, hookWork.c_str());
  j += F("\",\"b\":\"");
  jsonEscapeAppend(j, hookBreak.c_str());
  j += F("\"}");
  server.send(200, PSTR("application/json"), j);
}

static void handleHooksPost() {
  if (server.hasArg("test")) {
    diagWhere = 2;
    int code = hookFire(server.arg("test") == "b" ? hookBreak : hookWork);
    for (uint32_t t0 = millis(); code == HTTP_WAIT && millis() - t0 < DnsCache::WAIT + 500; delay(5))  // teste manual: espera o nome
      code = hookFire(server.arg("test") == "b" ? hookBreak : hookWork);
    server.send(200, "text/plain", String(code));
    return;
  }
  String work = hookClean(server.arg("w")), pause = hookClean(server.arg("b"));
  String rawWork = server.arg("w"), rawPause = server.arg("b");
  rawWork.trim(); rawPause.trim();
  if ((rawWork.length() && !work.length()) || (rawPause.length() && !pause.length())) {
    server.send_P(400, PSTR("text/plain"), PSTR("Use um endereco http:// valido (sem espacos ou controles)"));
    return;
  }
  if (work == hookWork && pause == hookBreak) { sendOk(); return; }
  hookWork = work;
  hookBreak = pause;
  String body = hookWork + "\n" + hookBreak + "\n";
  bool saved = fsWriteAtomic("/hooks.txt", body.c_str(), body.length());
  server.send_P(saved ? 200 : 500, PSTR("text/plain"), saved ? PSTR("ok") : PSTR("falhou"));
}

static void handleSessoesPost() {
  if (!fsOk) {
    server.send_P(500, PSTR("text/plain"), PSTR("memoria indisponivel"));
    return;
  }
  if (!server.hasArg("t")) {
    server.send_P(400, PSTR("text/plain"), PSTR("lista ausente"));
    return;
  }
  const String &texto = server.arg("t");
  SessoesErro erro = sessoesValidar(texto.c_str(), texto.length());
  if (erro != SESSOES_OK) {
    server.send_P(400, PSTR("text/plain"), sessoesErroTexto(erro));
    return;
  }
  LittleFS.remove(F("/sessoes.tmp"));
  File f = LittleFS.open(F("/sessoes.tmp"), "w");
  SessoesGrava contexto = {&f, (bool)f, 0};
  if (contexto.ok) sessoesLer(texto.c_str(), texto.length(), sessoesGravaLinha, &contexto);
  if (f) {
    f.flush();
    f.close();
  }
  // flush e close não informam falha (flash cheia): só troca o arquivo bom se o tmp releu com o tamanho certo
  if (contexto.ok) {
    File v = LittleFS.open(F("/sessoes.tmp"), "r");
    contexto.ok = v && v.size() == contexto.bytes;
    if (v) v.close();
  }
  bool salva = contexto.ok && LittleFS.rename(F("/sessoes.tmp"), F("/sessoes.txt"));
  if (!salva) {
    LittleFS.remove(F("/sessoes.tmp"));
    server.send_P(500, PSTR("text/plain"), PSTR("nao foi possivel salvar"));
    return;
  }
  fsInfoAt = 0;
  sendSessoes();
}

static void handleFacePreview() {
  if (server.hasArg("pkg")) {  // prévia de pacote instalado (/faces/<id>.png, se veio junto)
    const String &id = server.arg("pkg");
    File f = fsOk && idOk(id) ? LittleFS.open("/faces/" + id + ".png", "r") : File();
    if (!f) { sendCode(404); return; }
    server.sendHeader("Cache-Control", F("max-age=300"));
    secHeaders();
    server.streamFile(f, F("image/png"));
    f.close();
    return;
  }
  int t = server.arg("t").toInt();
  if (t < 0 || t >= THEME_COUNT) { sendCode(404); return; }
  server.sendHeader("Location", String(F("https://davicorrea0.github.io/smalltv-pomodoro/img/faces/face-")) + t + ".png");
  sendCode(302);
}

static void handleVcom() {
  if (server.hasArg("v")) {
    int v = server.arg("v").toInt();
    vcomTest = v < 0 ? 0 : v > 0x3F ? 0x3F : v;
    applyVcom(vcomTest);
    if (!vcomTestUntil) vcomDraw = 2;
    else if (vcomDraw < 1) vcomDraw = 1;
    vcomTestUntil = millis() + 180000;
    if (!vcomTestUntil) vcomTestUntil = 1;
  }
  if (server.arg("save") == "1") {
    cfg.vcom = vcomTest;
    cfg.vcomChk = cfg.vcom ^ 0xDA;
    saveSettings();
  }
  if (server.arg("save") == "1" || server.arg("stop") == "1") vcomTestUntil = millis();  // o loop encerra
  server.send(200, PSTR("application/json"), String(F("{\"vcom\":")) + cfg.vcom + "}");
}

static void handleWarm() {
  int v = server.arg("v").toInt();
  warmPreview = v < 0 ? 0 : v > 100 ? 100 : v;
  warmPreviewUntil = server.arg("stop") == "1" || !warmPreview ? 0 : (millis() + 15000) | 1;
  bool conj = warmPreviewUntil && server.arg("c") == "1";  // tabela conjugada, só para comparar na tela
  if (conj != warmConj) warmSent = -1;
  warmConj = conj;
  updateBrightness(true);
  server.send(200, PSTR("application/json"), String(F("{\"warm\":")) + cfg.warm + "}");
}

static void handleSettingsApply() {
  cfg.work = argRange("work", cfg.work, 1, 99);
  cfg.shortBreak = argRange("short", cfg.shortBreak, 1, 99);
  cfg.longBreak = argRange("long", cfg.longBreak, 1, 99);
  cfg.longEvery = argRange("every", cfg.longEvery, 1, 8);
  uint8_t cycles = argRange("cycles", cfg.cycles, 0, 99);
  if (cycles != cfg.cycles) sessionFoci = 0;
  cfg.cycles = cycles;
  cfg.brightness = argRange("bri", cfg.brightness, 5, 100);  // mínimo 5: com 0 a tela apagaria
  cfg.autoStart = argRange("auto", cfg.autoStart, 0, 1);
  cfg.hour12 = argRange("h12", cfg.hour12, 0, 1);
  if (server.hasArg("theme") && server.arg("theme").length()) {  // embutido: libera o motor de pacotes
    cfg.theme = argRange("theme", cfg.theme, 0, THEME_COUNT - 1);
    facePackUnload();
  }
  if (server.hasArg("pkg") && loadPack(server.arg("pkg"))) {
    cfg.theme = THEME_PACK;
    strlcpy(cfg.facePkg, server.arg("pkg").c_str(), sizeof cfg.facePkg);
  }
  uint8_t goal = argRange("goal", cfg.dailyGoal, 1, 30);
  if (goal != cfg.dailyGoal) {  // a sequência é contada com a meta atual
    cfg.dailyGoal = goal;
    statsCompute();
  }
  cfg.activity = argRange("act", cfg.activity, 0, ACT_COUNT - 1);
  uint8_t lang = argRange("lang", cfg.lang, 0, 5);
  if (lang != cfg.lang) uiSetLang(cfg.lang = lang);
  uint8_t bgr = argRange("bgr", cfg.bgr, 0, 1), inv = argRange("inv", cfg.invert, 0, 1),
          flip = argRange("flip", cfg.flip, 0, 1);
  bool panelChanged = bgr != cfg.bgr || inv != cfg.invert || flip != cfg.flip;
  cfg.bgr = bgr;
  cfg.invert = inv;
  cfg.flip = flip;
  cfg.mode = argRange("mode", cfg.mode, 0, 2);
  cfg.albumDelay = argRange("delay", cfg.albumDelay, 3, 255);
  cfg.nightOn = argRange("non", cfg.nightOn, 0, 1);
  cfg.nightStart = argRange("nstart", cfg.nightStart, 0, 23);
  cfg.nightEnd = argRange("nend", cfg.nightEnd, 0, 23);
  cfg.nightBri = argRange("nbri", cfg.nightBri, 0, 100);
  cfg.nightSun = argRange("nsun", cfg.nightSun, 0, 1);
  cfg.warm = argRange("warm", cfg.warm, 0, 100);
  cfg.lcdGreen = argRange("lcdg", cfg.lcdGreen, 0, 1);
  cfg.rotMin = argRange("rotmin", cfg.rotMin, 0, 240);
  cfg.alexa = argRange("alexa", cfg.alexa, 0, 1);
  alexaBegin();  // ligada agora: começa a responder à descoberta sem reiniciar
  if (server.hasArg("rot")) rotSet(server.arg("rot"));
  if (server.hasArg("rott")) rotTimesSet(server.arg("rott"));
  uint8_t won = argRange("won", cfg.weatherOn, 0, 1);
  uint8_t fahr = argRange("fahr", cfg.fahr, 0, 1), rain = argRange("rain", cfg.rainAlert, 0, 1);
  cfg.beta = argRange("beta", cfg.beta, 0, 1);
  if (fahr != cfg.fahr || rain != cfg.rainAlert) uiInvalidate();  // números e aviso mudam na tela
  cfg.fahr = fahr;
  cfg.rainAlert = rain;
  const String &color = server.arg("color");
  if (color.length() == 7 && color[0] == '#') {
    long v = strtol(color.c_str() + 1, nullptr, 16);
    cfg.colR = v >> 16;
    cfg.colG = v >> 8;
    cfg.colB = v;
  }
  // aspas ou barra quebrariam o JSON de /api/state e travariam o painel
  String tz = server.arg("tz");
  tz.trim();
  if (tz.length() > 0 && safeText(tz)) {
    strlcpy(cfg.tz, tz.c_str(), sizeof(cfg.tz));
    applyTimezone();
  }
  bool newPlace = false;
  // fora de ±90/±180 não é lugar; também impede estouro na conversão decimal do estado
  float lat = parseDec(server.arg("lat")), lon = parseDec(server.arg("lon"));
  if (server.hasArg("lat") && server.hasArg("lon") && safeText(server.arg("city")) && fabsf(lat) <= 90 && fabsf(lon) <= 180) {
    cfg.lat = lat;
    cfg.lon = lon;
    strlcpy(cfg.city, server.arg("city").c_str(), sizeof(cfg.city));
    newPlace = true;
  }
  if (newPlace || won != cfg.weatherOn) {
    cfg.weatherOn = won;
    wx.ok = false;
    wx.rainIn = 0;
    sunRise = sunSet = -1;
    wx.version++;
    wxBack.fails = 0;
    wxBack.now();  // busca o clima já
  }
  saveSettings();
  updateBrightness(true);
  if (panelChanged) applyPanel();
  // Brilho, horário noturno e opções que não aparecem na tela: sem apagar e redesenhar tudo, que piscaria
  // a cada movimento do controle (junto com a rampa do brilho)
  static const char *const QUIET[] = {"bri", "non", "nstart", "nend", "nbri", "nsun", "warm", "lcdg", "beta", "alexa", "rotmin", "cycles"};
  bool quiet = true;
  for (int i = 0; quiet && i < server.args(); i++) {
    bool q = false;
    for (const char *k : QUIET) q |= server.argName(i) == k;
    quiet = q || server.argName(i) == "plain";
  }
  if (!quiet) {
    uiInvalidate();  // redesenha com a cor/tema novos
    viewUntil = 0;   // reavalia relógio/álbum com o novo modo
  }
  sendState();
}

static void handleFsDelete() {
  String f = server.arg("f");
  if (!fsOk || !f.startsWith("/") || f.length() < 2 || f.length() > 96 || f.indexOf("..") >= 0 || f.indexOf("//") >= 0 ||
      f.indexOf("/.") >= 0 ||  // o littlefs ignora o componente ".": "/./stats.bin" é o stats.bin e passava pelo fsKeep
      f.endsWith("/") || fsKeep(f) || !LittleFS.exists(f)) {
    server.send_P(400, PSTR("text/plain"), PSTR("Nao foi possivel apagar"));
    return;
  }
  if (curFile == f || curFile.startsWith(f + "/")) {  // o arquivo na tela, ou a pasta dele
    stopAlbum();
    viewUntil = 0;
  }
  File h = LittleFS.open(f, "r");
  bool dir = h && h.isDirectory();
  if (h) h.close();
  bool ok = dir ? fsRemoveAll(f, 0) : LittleFS.remove(f);
  fsInfoAt = 0;  // o uso da memória mudou
  rebuildAlbum();
  server.send_P(ok ? 200 : 500, PSTR("text/plain"), ok ? PSTR("ok") : PSTR("Nao foi possivel apagar"));
}

static void handleMediaFile() {
  const String &f = server.arg("f");
  File file;
  if (fsOk && mediaPath(f)) file = LittleFS.open(f, "r");
  if (!file) {
    server.send_P(404, PSTR("text/plain"), PSTR("nao encontrado"));
    return;
  }
  server.sendHeader("Cache-Control", F("max-age=86400"));
  secHeaders();
  server.streamFile(file, isGif(f) ? F("image/gif") : F("image/jpeg"));
  file.close();
}

void setupWeb() {
  server.collectHeaders("X-SmallTV", "Content-Length", "Authorization", "Origin", "X-Firmware-Sig");
  // painel: o desta versão na memória de arquivos ou, sem ele, o carregador que o instala
  server.on("/", HTTP_GET, sendPanel);
  server.on(F("/api/panel"), HTTP_POST, [] {
    if (!guard()) return;
    if (!panelResult.length()) server.send_P(400, PSTR("text/plain"), PSTR("Painel invalido"));
    else server.send(200, "text/plain", panelResult.equals(F(PANEL_HASH)) ? "ok" : String(F("guardado ")) + panelResult);
  }, handlePanelUpload);
  server.on(F("/api/state"), HTTP_GET, sendState);
  server.on(F("/api/stats"), HTTP_GET, sendStats);
  server.on(F("/api/crash"), HTTP_POST, [] {  // "Limpar" do painel
    if (!guard()) return;
    if (crashRec.magic) {
      crashRec.magic = 0;
      EEPROM.put(CRASH_OFF, crashRec);
      EEPROM.commit();
    }
    sendOk();
  });
  // avisos de fim de fase: GET lê, POST (w, b) grava, POST test=w|b chama o endereço e devolve o código
  server.on(F("/api/hooks"), HTTP_GET, [] {
    if (!guard()) return;  // os links levam o código da conta do serviço
    handleHooksGet();
  });
  server.on(F("/api/hooks"), HTTP_POST, [] {
    if (!guard()) return;
    handleHooksPost();
  });
  // Sessões criadas no painel: o arquivo é a fonte compartilhada por todos os navegadores.
  server.on(F("/api/sessoes"), HTTP_GET, [] {
    if (!readOk()) return;
    sendSessoes();
  });
  server.on(F("/api/sessoes"), HTTP_POST, [] {
    if (!guard()) return;
    handleSessoesPost();
  });
  server.on(F("/api/statsimport"), HTTP_POST, handleStatsImport);
  // lista dos mostradores para a galeria do painel (vem de faces_list.h)
  server.on(F("/api/faces"), HTTP_GET, [] {
    if (!readOk()) return;
    String j;
    j.reserve(704);
    jsonBegin();
    j = '[';
    for (uint8_t t = 0; t < THEME_COUNT; t++) {
      if (t) j += ',';
      j += F("{\"n\":\"");
      char nb[40], db[72];  // nome e descrição estão na flash
      strncpy_P(nb, uiFaceName(t), sizeof nb - 1), nb[sizeof nb - 1] = 0;
      strncpy_P(db, uiFaceDesc(t), sizeof db - 1), db[sizeof db - 1] = 0;
      jsonEscapeAppend(j, nb);
      j += F("\",\"d\":\"");
      jsonEscapeAppend(j, db);
      j += F("\"}");
      if (j.length() > 640) jsonFlush(j);
    }
    // pacotes instalados: nome/descrição/autor (e os campos de fora, na 4ª linha) vêm do <id>.txt gravado na instalação
    if (fsOk) {
      String pend;  // .txt antigos: a 4ª linha é gravada depois do laço, não durante a leitura do diretório
      Dir d = LittleFS.openDir("/faces");
      while (d.next()) {
        String fn = d.fileName();
        if (!fn.endsWith(".json") || fn.startsWith("_")) continue;
        String id = fn.substring(0, fn.length() - 5), name = id, desc, author, campos;
        File t = LittleFS.open("/faces/" + id + ".txt", "r");
        if (t) {
          t.setTimeout(0);  // em File o fim é definitivo: sem isso, linha sem '\n' no fim esperava 1 s do Stream
          name = t.readStringUntil('\n');
          desc = t.readStringUntil('\n');
          author = t.readStringUntil('\n');
          bool velho = !t.available();  // .txt de antes da 4ª linha (instalado com um firmware anterior)
          campos = velho ? String() : t.readStringUntil('\n');
          t.close();
          if (velho) {
            campos = facesFieldsScan(id);
            pend += id + '\t' + campos + '\n';
          }
        }
        j += F(",{\"n\":\"");
        jsonEscapeAppend(j, name.c_str());
        j += F("\",\"d\":\"");
        jsonEscapeAppend(j, desc.c_str());
        j += F("\",\"a\":\"");
        jsonEscapeAppend(j, author.c_str());
        j += F("\",\"pkg\":\"");
        j += id;
        for (char c : campos)  // só [a-z0-9_,]: qualquer outra coisa no arquivo e a lista não vale
          if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == ',')) { campos = ""; break; }
        if (campos.length()) {  // miniapp: os campos de fora que ele lê
          j += F("\",\"x\":\"");
          j += campos;
        }
        j += F("\"}");
        if (j.length() > 640) jsonFlush(j);
      }
      if (pend.length()) facesFieldsSave(pend);
    }
    j += "]";
    jsonEnd(j);
  });
  // prévia PNG de um mostrador para a galeria do painel. As dos embutidos ficam no site (geradas pelo
  // simulador, sem ocupar a flash do relógio); as dos pacotes instalados, no LittleFS.
  server.on("/face", HTTP_GET, [] {
    if (!readOk()) return;
    handleFacePreview();
  });
  // anti-fantasma: v=0..63 aplica e mostra a estampa (3 min); save=1 guarda; stop=1 volta ao salvo
  server.on(F("/api/vcom"), HTTP_POST, [] {
    if (!guard()) return;
    handleVcom();
  });
  // cor quente à noite: v=0..100 mostra a aparência noturna por 15 s (sem salvar); v=0 ou stop=1 encerra
  server.on(F("/api/warm"), HTTP_POST, [] {
    if (!guard()) return;
    handleWarm();
  });
  server.on(F("/api/cmd"), HTTP_POST, [] {
    if (!guard()) return;
    if (server.arg("c") == "preview") {
      int t = server.arg("t").toInt();
      bool ok = t >= 0 && t < THEME_COUNT;
      if (server.hasArg("pkg")) {  // prévia de pacote: carrega no motor até a prévia acabar
        ok = loadPack(server.arg("pkg"));
        t = THEME_PACK;
      }
      if (ok) {
        previewTheme = t;
        previewUntil = millis() + 15000;
        viewUntil = millis() + 15000;  // o álbum não interrompe a prévia
      }
    }
    command(server.arg("c"));
    sendState();
  });
  // Dados e troca temporária de tela vindos de fora (Home Assistant, scripts). Contrato: appdata.h e
  // docs/HOME-ASSISTANT.md. Só com a chave de escrita (/apps.key, criada no painel), nunca com a senha do painel.
  server.on(F("/api/apps/data"), HTTP_POST, [] {
    if (!appsWriteAuth()) return;
    const String &b = server.arg("plain");
    if (b.length() > APPDATA_BODY_MAX) { server.send_P(413, PSTR("text/plain"), PSTR("corpo grande demais")); return; }
    const char *err = appDataPut(b.c_str(), b.length(), millis());
    if (err) server.send_P(400, PSTR("text/plain"), err);
    else server.send_P(200, PSTR("application/json"), PSTR("{\"ok\":true}"));
  });
  // Mostra agora um pacote instalado usando a mesma prévia que o painel; não grava configuração nem acorda a tela.
  server.on(F("/api/apps/show"), HTTP_POST, [] {
    if (!appsWriteAuth()) return;
    const String &b = server.arg("plain");
    if (b.length() > APPSHOW_BODY_MAX) { server.send_P(413, PSTR("text/plain"), PSTR("corpo grande demais")); return; }
    char pkg[24];
    uint8_t secs;
    const char *err = appShowParse(b.c_str(), b.length(), pkg, sizeof pkg, &secs);
    if (err) { server.send_P(400, PSTR("text/plain"), err); return; }
    // tela livre (o show interrompe o álbum) e, em tempo decorrido sem sinal (a volta do millis() não pode deixar a recusa presa), fora dos 60 s depois do último show
    if (!telaLivre(true) || (showVisto && (uint32_t)(millis() - showFim) < 60000UL)) {
      server.send_P(409, PSTR("text/plain"), PSTR("ocupado"));
      return;
    }
    String path = String(F("/faces/")) + pkg + F(".json");
    if (!fsOk || !LittleFS.exists(path)) {
      server.send_P(404, PSTR("text/plain"), PSTR("pacote nao instalado"));
      return;
    }
    if (inAlbum) stopAlbum();  // o GIF em andamento segura ~24 KB: sem isso a carga falharia justo com o álbum tocando
    if (!loadPack(pkg)) {
      restoreActivePack();
      server.send_P(503, PSTR("text/plain"), PSTR("sem memoria"));
      return;
    }
    previewTheme = THEME_PACK;
    previewUntil = millis() + (uint32_t)secs * 1000UL;
    if (!previewUntil) previewUntil = 1;
    viewUntil = previewUntil;
    showFim = previewUntil;
    showVisto = true;
    alignas(4) char reply[24];
    snprintf_P(reply, sizeof reply, PSTR("{\"ok\":true,\"s\":%u}"), (unsigned)secs);
    server.send_P(200, PSTR("application/json"), reply, strlen(reply));
  });
  // valores guardados agora (painel e depuração): {"on":1,"f":[["temp","22",840],...]}, o último número em segundos
  server.on(F("/api/apps/data"), HTTP_GET, [] {
    if (!readOk()) return;
    char key[33];
    String j = F("{\"on\":");
    j += appsKeyLoad(key) ? '1' : '0';
    memset(key, 0, sizeof key);
    j += F(",\"f\":[");
    const char *k, *v;
    uint32_t left, now = millis();
    for (int i = 0; appDataAt(i, now, &k, &v, &left); i++) {
      j += i ? F(",[\"") : F("[\"");
      j += k;
      j += F("\",\"");
      jsonEscapeAppend(j, v);
      j += F("\",");
      j += left;
      j += ']';
    }
    j += F("]}");
    server.send(200, F("application/json"), j);
  });
  // chave de escrita: c=show devolve a atual, c=new cria ou troca, c=off apaga (desliga a rota). Fica só em /apps.key,
  // fora da EEPROM e do backup do painel. POST com guard() também para mostrar: a chave não sai num GET.
  server.on(F("/api/appskey"), HTTP_POST, [] {
    if (!guard()) return;
    const String c = server.arg("c");
    bool ok = fsOk;
    if (ok && c == "new") {
      char k[33];
      snprintf_P(k, sizeof k, PSTR("%08x%08x%08x%08x"), ESP.random(), ESP.random(), ESP.random(), ESP.random());
      ok = fsWriteAtomic("/apps.key", k, 32);
      memset(k, 0, sizeof k);
      appsKeyInvalidate();
    } else if (ok && c == "off") {
      LittleFS.remove(F("/apps.key"));
      appsKeyInvalidate();
      appDataClear();
    }
    char key[33];
    String j = F("{\"key\":\"");
    if (appsKeyLoad(key)) j += key;
    memset(key, 0, sizeof key);
    j += F("\"}");
    server.send(ok ? 200 : 500, F("application/json"), j);
  });
  server.on(F("/api/settings"), HTTP_POST, [] {
    if (!guard()) return;
    handleSettingsApply();
  });
  server.on(F("/api/files"), HTTP_GET, sendFiles);
  // instala um pacote de mostrador: valida no motor, usa o "id" do JSON como nome do arquivo
  server.on(F("/api/faceinstall"), HTTP_POST, [] {
    const bool ready = packFaceReady;
    packFaceReady = false;
    if (!guard()) return;
    String msg;
    bool ok = ready && !packUploadError.length() && loadPackFile("/faces/_novo.json", msg), renamed = false;
    String id = ok ? facePackId() : "", name = ok ? facePackName() : "";
    if (ok && id[0] == '_') {  // "_novo" e afins são os temporários do envio
      ok = false;
      msg = F("id invalido");
    }
    if (ok) {
      // sem remove antes: o rename do LittleFS (lfs_rename) troca o destino num commit só; apagar antes abria uma janela
      // em que a queda de energia deixava o mostrador sem nenhuma das duas versões
      renamed = LittleFS.rename("/faces/_novo.json", "/faces/" + id + ".json");
      if (renamed) {
        LittleFS.remove("/faces/" + id + ".png");
        if (LittleFS.exists("/faces/_novo.png")) LittleFS.rename("/faces/_novo.png", "/faces/" + id + ".png");
        File t = LittleFS.open("/faces/" + id + ".txt", "w");  // metadados para a lista do painel
        if (t) {
          char campos[100];  // 4ª linha: os campos de fora que ele lê (miniapp); firmware antigo lê só as 3 primeiras
          facePackFields(campos, sizeof campos);
          t.printf_P(PSTR("%s\n%s\n%s\n%s\n"), facePackName(), facePackDesc(), facePackAuthor(), campos);
          t.close();
        }
      }
    }
    if (!renamed) {
      LittleFS.remove("/faces/_novo.json");
      LittleFS.remove("/faces/_novo.png");
    }
    // o teste carregou o pacote novo no motor; volta ao que estava ativo. Se o novo É o ativo e já está no disco, ele
    // fica: recarregar o mesmo arquivo custava outra carga (~0,3 s) e, sem memória nesse instante, trocava o mostrador
    if (!(renamed && cfg.theme == THEME_PACK && id == cfg.facePkg)) restoreActivePack();
    if (!ok) {
      server.send(400, "text/plain", packUploadError.length() ? packUploadError : String(F("Pacote invalido: ")) + msg);
      return;
    }
    if (!renamed) {
      server.send_P(500, PSTR("text/plain"), PSTR("Falha ao salvar pacote"));
      return;
    }
    String reply;
    reply.reserve(id.length() + name.length() * 2 + 32);
    reply = F("{\"ok\":1,\"id\":\"");
    reply += id;
    reply += F("\",\"name\":\"");
    jsonEscapeAppend(reply, name.c_str());
    reply += F("\"}");
    server.send(200, PSTR("application/json"), reply);
  }, handlePackUpload);
  server.on(F("/api/facedelete"), HTTP_POST, [] {
    if (!guard()) return;
    const String &id = server.arg("pkg");
    if (!fsOk || !idOk(id) || !LittleFS.remove("/faces/" + id + ".json")) {
      server.send_P(400, PSTR("text/plain"), PSTR("Pacote nao encontrado"));
      return;
    }
    LittleFS.remove("/faces/" + id + ".png");
    LittleFS.remove("/faces/" + id + ".txt");
    if (cfg.theme == THEME_PACK && id == cfg.facePkg) {  // era o ativo: volta ao primeiro embutido
      cfg.theme = THEME_MATRIX;
      cfg.facePkg[0] = 0;
      saveSettings();
      facePackUnload();
      uiInvalidate();
    }
    sendOk();
  });
  server.on(F("/api/upload"), HTTP_POST, [] {
    if (!guard()) return;
    if (uploadError.length()) server.send(400, "text/plain", uploadError);
    else sendOk();
  }, handleUpload);
  server.on(F("/api/delete"), HTTP_POST, [] {
    if (!guard()) return;
    const String &f = server.arg("f");
    if (curFile == f) {
      stopAlbum();
      viewUntil = 0;
    }
    if (!fsOk || !mediaPath(f) || !LittleFS.remove(f)) {
      server.send_P(400, PSTR("text/plain"), PSTR("Nao foi possivel apagar"));
      return;
    }
    rebuildAlbum();
    sendOk();
  });
  server.on(F("/api/storage"), HTTP_GET, sendStorage);
  // apaga qualquer arquivo ou pasta da memória, menos o que o relógio precisa (fsKeep)
  server.on(F("/api/fsdelete"), HTTP_POST, [] {
    if (!guard()) return;
    handleFsDelete();
  });
  server.on(F("/api/show"), HTTP_POST, [] {
    if (!guard()) return;
    const String &f = server.arg("f");
    if (phase != IDLE) {
      server.send_P(409, PSTR("text/plain"), PSTR("Pomodoro em andamento"));
      return;
    }
    if (!fsOk || !mediaPath(f) || !showAlbumItem(f)) {
      server.send_P(400, PSTR("text/plain"), PSTR("Arquivo invalido"));
      return;
    }
    viewUntil = millis() + cfg.albumDelay * 1000UL;
    sendOk();
  });
  server.on(F("/api/migdone"), HTTP_POST, [] {  // o painel restaurou (ou dispensou) o backup da migração
    if (!guard()) return;
    if (fsMark.magic == FS_MAGIC && fsMark.pend) {
      fsMark.pend = 0;
      EEPROM.put(FS_OFF, fsMark);
      EEPROM.commit();
    }
    sendOk();
  });
  server.on(F("/api/format"), HTTP_POST, [] {
    if (!guard()) return;
    stopAlbum();
    LittleFS.end();
    fsOk = LittleFS.format() && LittleFS.begin();
    if (fsOk) LittleFS.mkdir("/image");
    rebuildAlbum();
    server.send_P(fsOk ? 200 : 500, PSTR("text/plain"), fsOk ? PSTR("ok") : PSTR("falhou"));
    delay(300);
    safeRestart();  // limpa na RAM o que apontava para arquivos apagados (pacote, miniapps, rodízio, avisos)
  });
  // Arquivos de mídia para as miniaturas do painel
  server.on("/fs", HTTP_GET, [] {
    if (!readOk()) return;
    handleMediaFile();
  });
  // Troca a senha do /update. Se já houver senha, exige a atual.
  server.on(F("/api/otapass"), HTTP_POST, [] {
    if (!guard()) return;
    const String &old = server.arg("old");
    if (cfg.otaPass[0] && !constTimeEq(old.c_str(), old.length(), cfg.otaPass, strlen(cfg.otaPass))) {
      authThrottle.fail(requestIp(), millis());
      server.send_P(403, PSTR("text/plain"), PSTR("Senha atual incorreta"));
      return;
    }
    const String &p = server.arg("new");
    if (p.length() >= sizeof(cfg.otaPass)) {
      server.send_P(400, PSTR("text/plain"), PSTR("Senha muito longa (max 23)"));
      return;
    }
    strlcpy(cfg.otaPass, p.c_str(), sizeof(cfg.otaPass));
    authBasicInvalidate();
    saveSettings();
    server.send_P(200, PSTR("text/plain"), p.length() ? PSTR("Senha definida (usuario: admin)") : PSTR("Senha removida"));
  });
  server.on(F("/api/wifireset"), HTTP_POST, [] {
    if (!guard()) return;
    sendOk();
    delay(300);
    WiFi.persistent(true);
    WiFi.disconnect(true);  // com persistent, apaga a rede salva
    safeRestart();
  });
  setupUpdate();
  server.on(F("/description.xml"), HTTP_GET, sendHueDescription);  // Alexa (ponte Hue)
  server.onNotFound(alexaApi);                                   // /api/<usuário>/lights...
  server.begin();
}
