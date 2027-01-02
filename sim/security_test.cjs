// Compile the actual upload handlers with an in-memory filesystem/server double.
const fs=require('fs'),path=require('path');
const source=require('./fonte.cjs');
function fn(name){const a=source.indexOf(`void ${name}() {`),b=source.indexOf('\n}',a);if(a<0||b<0)throw Error(name);return source.slice(a,b+2);}
function fnFrom(text,name){const a=text.indexOf(`void ${name}() {`),b=text.indexOf('\n}',a);if(a<0||b<0)throw Error(name);return text.slice(a,b+2);}
// 1.26.1: /api/fsdelete não pode ser driblado por "/./" e o rodízio sem vírgula não passa do limite
if(!source.includes('f.indexOf("/.") >= 0'))throw Error('/api/fsdelete: recusar "/." (o littlefs ignora o componente "." e o fsKeep comparava o texto)');
if(!source.includes('int cut = s.lastIndexOf(',', 300);')||!source.includes('s = cut > 0 ? s.substring(0, cut) : String();'))throw Error('rotSet: sem vírgula, substring(0, -1) não corta nada');
{const i=source.indexOf('bool fsKeep(const String &p) {');if(i<0||!source.slice(i,source.indexOf('\n}',i)).includes('"/apps.key"'))throw Error('fsKeep deve proteger /apps.key');}
{const i=source.indexOf('server.on(F("/api/format"), HTTP_POST'),b=source.slice(i,source.indexOf('\n  });',i));if(i<0||!b.includes('if (!guard()) return;')||b.indexOf('server.send_P(')<0||b.indexOf('safeRestart();')<b.indexOf('server.send_P('))throw Error('/api/format deve responder e chamar safeRestart()');}
for(const name of ['handleUpload','handlePackUpload','handlePanelUpload'])
 if(!fn(name).includes('uploadAuthed()'))throw Error(`${name} bypasses upload throttle`);
{ // toda POST do painel começa com guard(); exceções fechadas: handler com nome, chave própria ou upload
 const web=fn('setupWeb'),sem=['/api/statsimport','/api/apps/data','/api/apps/show','/api/notify','/api/apps/image','/api/faceinstall'],re=/server\.on\(F\("([^"]+)"\), HTTP_POST, \[\] \{[^\n]*\n\s*([^\n]*)/g;
 for(const m of web.matchAll(re))if(!sem.includes(m[1])&&m[2]!=='if (!guard()) return;')throw Error(`${m[1]}: POST must start with if (!guard()) return;`);
 for(const r of sem)if(!web.includes(`server.on(F("${r}"), HTTP_POST`))throw Error(`${r}: exception list is stale`);
 for(const r of ['/api/settings','/api/format','/api/otapass'])  // risco alto: registradas uma vez, só POST
  if(web.split(`server.on(F("${r}")`).length!==2||!web.includes(`server.on(F("${r}"), HTTP_POST, [] {`))throw Error(`${r} must be registered once, POST only`);
 const blk=r=>{const i=web.indexOf(`server.on(F("${r}")`);return web.slice(i,web.indexOf('\n  });',i));};
 const ota=blk('/api/otapass'),cp=ota.indexOf('strlcpy(cfg.otaPass');
 const antes=t=>{const k=ota.indexOf(t);return k>=0&&k<cp;};
 if(cp<0||!antes('server.arg("old")')||!antes('sizeof(cfg.otaPass)'))throw Error('/api/otapass must check the old password and the length before strlcpy');
 if(ota.split('\n').some(l=>l.includes('send')&&/otaPass|c_str\(\)/.test(l)))throw Error('/api/otapass must never send the password back');
 if(/otaPass|apPass/.test(blk('/api/settings')))throw Error('/api/settings must not touch the passwords');
}
{ // escritas de miniapps: chave dedicada (nunca a senha do painel), Host e X-SmallTV, espera por IP na chave errada
 const handler=route=>{const i=source.indexOf(`server.on(F("${route}"), HTTP_POST`);if(i<0)throw Error(route+' POST expected');return source.slice(i,source.indexOf('\n  });',i));};
 const data=handler('/api/apps/data'),show=handler('/api/apps/show'),notify=handler('/api/notify');
 const ai=source.indexOf('static bool appsWriteAuth() {'),auth=source.slice(ai,source.indexOf('\n}',ai)+2);
 if(ai<0)throw Error('appsWriteAuth expected');
 const po=auth.indexOf('panelOk()'),bl=auth.indexOf('appsThrottle.blocked('),ld=auth.indexOf('appsKeyLoad(key)'),ck=auth.indexOf('appsBearerOk('),fl=auth.indexOf('appsThrottle.fail('),ok=auth.indexOf('appsThrottle.success(');
 if(!(po>=0&&po<bl&&bl<ld&&ld<ck&&ck<fl&&fl<ok))throw Error('appsWriteAuth: panelOk, contador proprio, chave, falha e sucesso em ordem');
 if(!source.includes('static AuthThrottle appsThrottle;')||auth.includes('authThrottle.')||!/[}]\s*appsThrottle[.]success\(ip\);\s*return true;/.test(auth))
  throw Error('appsWriteAuth deve usar contador proprio e zerar somente com a chave certa');
 if(!auth.includes('deny()')||!auth.includes('send_P(403')||auth.includes('guard()')||auth.includes('authed()')||auth.includes('passOk'))
  throw Error('appsWriteAuth must deny a bad panel request, return 403 without key and never accept the panel password');
 for(const [route,blk,work] of [['/api/apps/data',data,'appDataPut('],['/api/apps/show',show,'appShowParse('],['/api/notify',notify,'notifyParse(']]){
  const au=blk.indexOf('appsWriteAuth()'),body=blk.indexOf('server.arg("plain")'),job=blk.indexOf(work);
  if(!(au>=0&&au<body&&body<job))throw Error(route+': appsWriteAuth must run before reading/parsing the body');
  if(blk.includes('guard()')||blk.includes('authed()')||blk.includes('passOk'))throw Error(route+' must not accept the panel password');
 }
 if(!data.includes('APPDATA_BODY_MAX')||data.indexOf('APPDATA_BODY_MAX')>data.indexOf('appDataPut('))throw Error('/api/apps/data: body limit before appDataPut');
 if(!show.includes('APPSHOW_BODY_MAX')||show.indexOf('APPSHOW_BODY_MAX')>show.indexOf('appShowParse('))throw Error('/api/apps/show: body limit before parser');
 const p=show.indexOf('appShowParse('),busy=show.indexOf('send_P(409'),missing=show.indexOf('send_P(404'),load=show.indexOf('loadPack('),nomem=show.indexOf('send_P(503');
 if(!(p>=0&&p<busy&&busy<missing&&missing<load&&load<nomem))throw Error('/api/apps/show: parser, 409, 404, load and 503 in order');
 if(!show.includes('telaLivre(true)')||!show.includes('showVisto && (uint32_t)(millis() - showFim) < 60000UL'))throw Error('/api/apps/show: free screen and unsigned 60 s window expected');
 if(!show.includes('send_P(200')||!show.includes('PSTR("{\\"ok\\":true,\\"s\\":%u}")'))throw Error('/api/apps/show: PROGMEM JSON response expected');
 if(show.includes('command(')||show.includes('wakeScreen('))throw Error('/api/apps/show must not call command or wakeScreen');
 if(!notify.includes('NOTIFY_BODY_MAX')||notify.indexOf('NOTIFY_BODY_MAX')>notify.indexOf('notifyParse('))throw Error('/api/notify: body limit before parser');
 const np=notify.indexOf('notifyParse('),nb=notify.indexOf('send_P(409'),nr=notify.indexOf('notifyRateLimited('),ns=notify.indexOf('notifyStart(');
 if(!(np>=0&&np<nb&&nb<nr&&nr<ns))throw Error('/api/notify: parser, busy, rate limit and start in order');
 if(!notify.includes('telaLivre(true, pause != 0)')||!notify.includes('send_P(429')||!notify.includes('PSTR("devagar")'))throw Error('/api/notify: screen guard and 3 s rate limit expected');
 if(!notify.includes('PSTR("{\\"ok\\":true,\\"s\\":%u}")')||notify.includes('wakeScreen(')||notify.includes('command('))throw Error('/api/notify: response or no-wake contract broken');
 const ndi=source.indexOf('server.on(F("/api/notify"), HTTP_DELETE');
 if(ndi<0)throw Error('/api/notify DELETE expected');
 const notifyDel=source.slice(ndi,source.indexOf('\n  });',ndi));
 const dau=notifyDel.indexOf('appsWriteAuth()'),dclr=notifyDel.indexOf('notifyClear()');
 if(!(dau>=0&&dau<dclr)||notifyDel.includes('guard()')||notifyDel.includes('authed()')||notifyDel.includes('passOk')||notifyDel.includes('wakeScreen('))
  throw Error('/api/notify DELETE must require appsWriteAuth before notifyClear and not accept panel password');
 if(!notifyDel.includes('send_P(200')||!notifyDel.includes('PSTR("{\\"ok\\":true}")'))throw Error('/api/notify DELETE: PROGMEM JSON response expected');
 const mi=source.indexOf('static UiState makeState()'),me=source.indexOf('\n}\n',mi),di=source.indexOf('static void diagJson('),de=source.indexOf('static void sendState()',di);
 if(mi<0||me<0||di<0||de<0)throw Error('/api/notify: state/diagnostic functions expected');
 if(/notifyText|notifyMessage/.test(source.slice(mi,me+3)+source.slice(di,de)))throw Error('/api/notify: text must stay out of makeState and diagnostics');
 const ti=source.indexOf('static char notifyText[49]'),te=source.indexOf('const char *notifyMessage()',ti),state=source.slice(ti,te);
 if(ti<0||te<0||!state.includes('memset(notifyText')||/LittleFS|EEPROM|Serial|diagJson|sendState/.test(state))throw Error('/api/notify: text must be cleared and stay RAM-only');
 const g=source.indexOf('server.on(F("/api/apps/data"), HTTP_GET'),gb=source.slice(g,source.indexOf('\n  });',g));
 if(g<0||!gb.includes('if (!readOk()) return;')||gb.includes('j += key'))throw Error('/api/apps/data GET must be authed and never print the key');
 const k=source.indexOf('server.on(F("/api/appskey"), HTTP_POST'),kb=source.slice(k,source.indexOf('\n  });',k));
 if(k<0||!kb.includes('if (!guard()) return;'))throw Error('/api/appskey must be a guarded POST');
 if(source.includes('server.on(F("/api/appskey"), HTTP_GET'))throw Error('the key must not leave in a GET');
 const st=fn('sendState');if(st.includes('apps.key')||st.includes('appsKeyLoad'))throw Error('the key must stay out of /api/state (backup)');
 const ii=source.indexOf('server.on(F("/api/apps/image"), HTTP_POST'),img=source.slice(ii,source.indexOf(', handleLiveImageUpload);',ii)),up=fn('handleLiveImageUpload');
 if(ii<0||!up.includes('appsUploadAuth()')||!up.includes('/live.tmp')||!up.includes('liveGate.begin(true, 65536)')||up.includes('guard(')||up.includes('authed(')||up.includes('passOk')||up.includes('uploadAuthed('))
  throw Error('/api/apps/image upload must use appsUploadAuth(), /live.tmp capped at 65536 B and never accept panel password');
 const mv=img.indexOf('liveUploadSeen'),vj=img.indexOf('validJpg(F("/live.tmp"))'),rn=img.indexOf('LittleFS.rename(F("/live.tmp"), F("/live.jpg"))'),lv=img.indexOf('liveImageSet()');
 if(!(mv>=0&&img.includes('appsWriteAuth()')&&vj>0&&rn>vj&&lv>rn)||img.includes('guard(')||img.includes('authed(')||img.includes('passOk'))
  throw Error('/api/apps/image must validate auth, validJpg(/live.tmp), atomic rename and liveImageSet in order');
 if(!kb.includes('liveImageClear();'))throw Error('/api/appskey off must clear /live.jpg');
 if(!source.slice(source.indexOf('bool fsWriterBusy('),source.indexOf('\n}',source.indexOf('bool fsWriterBusy('))).includes('uploadFile')||!up.includes('uploadFile = LittleFS.open(F("/live.tmp"), "w")'))
  throw Error('a capa grava no arquivo de envio único (uploadFile), que fsWriterBusy confere');
}
{ // /api/crash (Limpar da última queda) é ação: POST com guard(), e a gravação só acontece em reinício anormal
 const i=source.indexOf('server.on(F("/api/crash"), HTTP_POST'),blk=source.slice(i,source.indexOf('});',i));
 if(i<0||!blk.includes('if (!guard()) return;'))throw Error('/api/crash must be a guarded POST');
 const cl=fn('crashLoad');
 // EEPROM (desgaste da flash) só depois de reset anormal: todo EEPROM.put/commit do crashLoad fica dentro do if da razão do reset
 // a razão vem do crashReason (crash_x.h, testado em sim/crash_x_test.cpp): 0 em reinício normal, só 1-3 e o abort marcado contam
 const ifa=cl.indexOf('if (why)'),ob=cl.indexOf('{',ifa);let dp=0,ib=ob;for(;ib<cl.length;ib++){if(cl[ib]==='{')dp++;else if(cl[ib]==='}'&&--dp===0)break;}
 if(ifa<0||!/uint8_t why = r \? crashReason\(r->reason, x\) : 0;/.test(cl.slice(0,ifa)))throw Error('crashLoad must only write after an abnormal reset');
 for(const m of cl.matchAll(/EEPROM\.(put|commit)/g))if(m.index<ob||m.index>ib)throw Error('crashLoad must only write after an abnormal reset');
 if(!cl.slice(ob,ib).includes('EEPROM.put')||!cl.slice(ob,ib).includes('EEPROM.commit'))throw Error('crashLoad must only write after an abnormal reset');
 // memória RTC 32-33 (crash.up): nunca com comando do eboot pendente (a 1.23.2 quebrou a atualização assim) e fora dos blocos 0-31
 for(const f of ['crashLoad','crashUpTick']){const a0=source.indexOf('void '+f+'('),b=source.slice(a0,source.indexOf('\n}',a0)+2),w=b.indexOf('rtcUserMemoryWrite');
  if(a0<0||w<0||b.indexOf('ebootPending()')<0||b.indexOf('ebootPending()')>w)throw Error(f+': RTC write must be guarded by ebootPending()');
  if(!/rtcUserMemoryWrite\(RTC_CRASH_BLOCK,/.test(b))throw Error(f+': RTC write must use RTC_CRASH_BLOCK');}
 if(!/RTC_CRASH_BLOCK = (3[2-9]|[4-9]\d)\b/.test(source))throw Error('RTC_CRASH_BLOCK must be >= 32 (0-31 belong to eboot)');
}
const recovery=fn('startRecovery');
if(!recovery.includes('WiFi.mode(WIFI_AP);')||recovery.includes('WiFi.begin()'))throw Error('recovery must be AP-only');
{ // recuperação: /api/stats baixa o histórico sem senha (com Host); fora dela continua com readOk()
 const st=fn('sendStats'),web=fn('setupWeb');
 if(!recovery.includes('server.on("/api/stats", HTTP_GET, sendStats);'))throw Error('recovery must expose /api/stats');
 if(!web.includes('server.on(F("/api/stats"), HTTP_GET, sendStats);'))throw Error('setupWeb must expose /api/stats');
 {const i=source.indexOf('server.on(F("/api/wifiscan"), HTTP_GET'),b=source.slice(i,source.indexOf('\n  });',i)),g=b.indexOf('if (server.hasArg("go") && !panelOk()) { deny(); return; }');
  if(i<0||g<0||g>b.indexOf('WiFi.scanNetworks('))throw Error('/api/wifiscan?go=1 must require X-SmallTV before scanning');}
 {const st=source.indexOf('netListenStop();',source.indexOf('up.status == UPLOAD_FILE_START',source.indexOf('otaSigBegin();')-400)),no=source.indexOf('if (!ota.authOk) {'),wr=source.indexOf('if (!ota.begun) {');
  if(!(no>0&&no<st&&st<wr))throw Error('OTA: close the .local and Alexa listeners at the authorized START');
  const f=fn('netListenStop'),l=fn('mdnsLoop');
  if(!/mdnsUdp\.stop\(\)/.test(f)||!/hueUdp\.stop\(\)/.test(f)||!/mdnsUp = alexaUp = false/.test(f))throw Error('netListenStop must close both listeners and mark them down');
  if(l.indexOf('alexaBegin();')<l.indexOf('mdnsJoin()'))throw Error('mdnsLoop must reopen both listeners after a failed OTA');}
 const rec=st.indexOf('if (recoveryMode)'),hk=st.indexOf('if (!hostOk()) { deny(); return; }'),ro=st.indexOf('else if (!readOk()) return;'),bg=st.indexOf('jsonBegin();');
 if(!(rec>=0&&hk>rec&&ro>hk&&bg>ro))throw Error('sendStats: sem senha (com Host) na recuperacao; fora dela com readOk()');
 if(/authed\(|readOk\(/.test(st.slice(rec,ro)))throw Error('sendStats: recuperacao nao pode exigir senha');
}
{ // migração 4M3M→4M2M (storage_stats.cpp): nunca formatar 0x100000 se o LittleFS antigo não montar
 const fm=fn('fsMount');
 const oldDecl=fm.indexOf('FS old('),oldBeg=fm.indexOf('old.begin()',oldDecl);
 if(oldDecl<0||oldBeg<0)throw Error('fsMount: FS old() e old.begin() esperados');
 const entre=fm.slice(oldDecl,oldBeg);
 if(!entre.includes('ocfg.setAutoFormat(false);')||!entre.includes('old.setConfig(ocfg);'))
  throw Error('fsMount must disable autoFormat on FS old before old.begin()');
}
{ // portal de Wi-Fi (1.24.13): a estação para sem apagar a rede salva, a varredura não bloqueia e a rede nova volta com o padrão
 const portal=fn('startPortal'),save=portal.slice(portal.indexOf('"/save"'),portal.indexOf('onNotFound'));
 const stop=portal.indexOf('WiFi.disconnect(false, false);');
 if(stop<0||stop>portal.indexOf('WiFi.softAP('))throw Error('startPortal must stop the station (disconnect(false, false)) before softAP');
 if(/WiFi[.]disconnect[(](true|false)[)]/.test(portal)||portal.includes('eraseConfig'))throw Error('disconnect(wifioff) erases the saved network in core 3.1.2; use disconnect(false, false)');
 if(!portal.includes('WiFi.setAutoReconnect(false);'))throw Error('startPortal must stop the station reconnect');
 if(/scanNetworks[(][)]/.test(portal)||!portal.includes('scanNetworks(true)'))throw Error('portal scan must be async (a sync scan blocks the server ~3 s)');
 const ar=save.indexOf('WiFi.setAutoReconnect(true);'),bg=save.indexOf('WiFi.begin(');
 if(ar<0||bg<0||ar>bg||save.indexOf('WiFi.persistent(true);')>bg)throw Error('/save must restore auto-reconnect and persistence before WiFi.begin');
 if(!save.includes('if (!formOk()) { deny(); return; }')||!save.includes('safeRestart();'))throw Error('/save must check the form token and restart');
 if(!portal.includes('server.collectHeaders("Accept-Language")')||portal.includes('<datalist'))throw Error('portal: Accept-Language header and visible list required (no datalist)');
}
// 1.26.1: a virada do dia não depende do mostrador (renderClock só roda com o relógio na tela)
const adv=source.slice(source.indexOf('static void advance(bool completed) {'),source.indexOf('void tickPomodoro() {'));
if(adv.indexOf('dayRolloverTick();')<0||adv.indexOf('dayRolloverTick();')>adv.indexOf('cfg.todayCount++'))throw Error('advance: dayRolloverTick() antes de contar o foco');
const lp=source.slice(source.indexOf('now - lastBriCheck > 5000'),source.indexOf('briFade();',source.indexOf('now - lastBriCheck > 5000')));
if(!lp.includes('dayRolloverTick();'))throw Error('loop: dayRolloverTick() no bloco de 5 s');
// eboot uses the staged file's last 4 bytes as the image size: trailing data (the 1.20.0 signature) erased the bootloader
const gzv=source.slice(source.indexOf('bool otaVerifyGz() {'),source.indexOf('\n}',source.indexOf('bool otaVerifyGz() {')));
if(!gzv.includes('cmd.args[2] - 4')||!gzv.includes('!= ota.got'))throw Error('otaVerifyGz must check the eboot size trailer');
const update=fn('setupUpdate');
if(!update.includes('!recoveryMode && !authed()'))throw Error('update page bypasses throttle');
// Signed OTA (1.20.1): the signature travels apart from the file and is checked before Update.end(true)
// schedules the swap, on both the .bin and the .bin.gz paths. Never the core's appended-signature scheme.
if(/installSignature|UpdaterHashClass/.test(source))throw Error('do not use the core appended signature (it bricked 1.20.0)');
const end=update.slice(update.indexOf('UPLOAD_FILE_END'),update.indexOf('UPLOAD_FILE_ABORTED'));
const ends=[...end.matchAll(/Update\.end\(true\)/g)].map(m=>m.index);
if(ends.length!==2)throw Error('expected two Update.end(true) in the upload end');
const gzEnd=end.slice(end.indexOf('if (ota.gz) {'),ends[0]);
if(!gzEnd.includes('if (!otaSigOk()) otaCancel();'))throw Error('.bin.gz swap scheduled without the signature check');
const binEnd=end.slice(end.indexOf('arquivo corrompido (CRC)'),ends[1]);
if(!binEnd.includes('else otaSigOk();')||!binEnd.includes('if (ota.err.length()) otaCancel();'))throw Error('.bin swap scheduled without the signature check');
// 1.26.1: Update.end() sem argumento agenda o eboot quando o envio já está completo (isFinished), mesmo sem a assinatura.
// Toda desistência passa por otaCancel (Update.end + eboot_command_clear), o início de um envio autorizado apaga o comando
// de antes e Content-Length negativo ou maior que a área não chega ao Update.begin.
if(/Update\.end\(\);/.test(update))throw Error('upload: Update.end() solto deixa o eboot agendado; use otaCancel()');
const cancel=source.slice(source.indexOf('static void otaCancel() {'),source.indexOf('\n}',source.indexOf('static void otaCancel() {')));
if(!/Update\.end\(\);\s*eboot_command_clear\(\);/.test(cancel))throw Error('otaCancel must clear the eboot command after Update.end()');
const start=update.slice(update.indexOf('UPLOAD_FILE_START'),update.indexOf('UPLOAD_FILE_WRITE'));
if(!/else \{[^]*eboot_command_clear\(\);/.test(start))throw Error('upload start (authorized) must clear a pending eboot command');
const abort=update.slice(update.indexOf('UPLOAD_FILE_ABORTED'));
if(!abort.includes('otaCancel();'))throw Error('aborted upload must cancel the staged swap');
if(!update.includes('long cl = h.length() ? h.toInt() : 0;')||!update.includes('const String &h = server.header("Content-Length");')||!update.includes('cl > 0 && (uint32_t)cl <= room'))throw Error('Content-Length must be checked as signed and bounded before Update.begin');
const sigOk=source.slice(source.indexOf('static bool otaSigOk() {'),source.indexOf('\n}',source.indexOf('static bool otaSigOk() {')));
if(!sigOk.includes('if (recoveryMode) return true;')||!sigOk.includes('stack_thunk_add_ref();')||!sigOk.includes('getMaxFreeBlockSize()'))
 throw Error('otaSigOk: recovery escape, thunk stack and heap check are required');
if(!update.includes('br_sha256_update(&uploadSha, up.buf, up.currentSize);')||!update.includes('otaSigBegin();'))throw Error('upload must hash every byte');
// 1.26.1: prazos em millis() guardados com 0 inicial parecem "no futuro" depois de 24,8 dias ligado (conta com sinal)
const alb=fs.readFileSync(path.join(__dirname,'../smalltv-pomodoro/modulos/album.cpp'),'utf8');
const albumLimits=(alb.match(/static constexpr size_t ALBUM_MAX_UPLOAD = \d+;/)||[])[0]+'\n'+(alb.match(/static constexpr size_t ALBUM_MAX_LISTA = \d+;/)||[])[0];
if(albumLimits.includes('undefined'))throw Error('limites do album esperados em album.cpp');
if(alb.split(String.fromCharCode(10)).some(l=>l.trim().startsWith('nextFrameAt = 0;')))throw Error('album: nextFrameAt = 0 deixa o GIF parado depois de 24,8 dias ligado (use millis())');
if(!alb.includes('packRetryWait')||alb.includes('if ((int32_t)(millis() - packRetryAt) < 0) return;'))throw Error('album: packRetryAt precisa de packRetryWait (0 inicial parece futuro)');
if(/rotNext/.test(alb)||!alb.includes('rotArmed && (uint32_t)(millis() - rotAt)'))throw Error('album: o rodízio usa tempo decorrido (rotAt), não prazo em millis()');
// 1.27: a espera do rodízio é calculada a cada volta (rotEspera), nunca guardada: mudar o 'Trocar de mostrador' vale na hora
if(/rotWait/.test(alb)||!alb.includes('(uint32_t)(millis() - rotAt) < rotEspera()'))throw Error('album: a espera do rodízio não pode ficar guardada (rotEspera a cada volta)');
// 1.27: Alexa durante uma prévia ou um 'mostrar agora' devolve o pacote salvo ao motor (o fim da prévia só limpa se previewUntil ainda for diferente de 0)
const nsv=fs.readFileSync(path.join(__dirname,'../smalltv-pomodoro/modulos/net_services.cpp'),'utf8');
if(!nsv.includes('if (previewUntil && previewTheme == THEME_PACK) restoreActivePack();')||!nsv.includes('restoreActivePack();'+String.fromCharCode(10)+'  previewUntil = 0;'))throw Error('net_services: o comando da Alexa zera a prévia sem restaurar o pacote salvo');
// collectHeaders replaces the list: the normal server (setupWeb) and recovery (startRecovery) each set theirs once
for(const [name,hs] of [['setupWeb',['Origin','Sec-Fetch-Site','X-Firmware-Sig','Authorization','X-SmallTV']],['startRecovery',['Authorization','X-SmallTV','Accept-Language']]]){
 const ch=[...fn(name).matchAll(/server\.collectHeaders\(([^)]*)\)/g)];
 if(ch.length!==1||!hs.every(h=>ch[0][1].includes('"'+h+'"')))throw Error(name+': collectHeaders must be called once with '+hs);
}
{ // signer and verifier agree on the published key; a changed byte or another key fails
 const crypto=require('crypto'),{sign,verify,rawKey}=require('../scripts/assinar.cjs');
 const kh=fs.readFileSync(path.join(__dirname,'../smalltv-pomodoro/ota_key.h'),'utf8');
 const bytes=name=>Buffer.from(kh.match(new RegExp(name+'\\[\\d+\\] PROGMEM = \\{([^}]*)\\}'))[1].match(/0x[0-9a-f]{2}/g).map(Number));
 const raw=rawKey();
 if(!bytes('OTA_KEY_N').equals(raw.n)||!bytes('OTA_KEY_E').equals(raw.e)||raw.n.length!==256)
  throw Error('ota_key.h differs from ota-public.pem (node scripts/assinar.cjs header)');
 const k=crypto.generateKeyPairSync('rsa',{modulusLength:2048}),data=crypto.randomBytes(5000),sig=sign(data,k.privateKey);
 if(!verify(data,sig,k.publicKey)||sig.length!==256||sig.toString('base64').length!==344)throw Error('sign/verify');
 const bad=Buffer.from(data);bad[100]^=1;
 if(verify(bad,sig,k.publicKey)||verify(data,sig))throw Error('tampered file or foreign key accepted');
}
{ // scripts/conferir-gz.cjs: a .bin.gz is checked the way the eboot consumes it
 const crypto=require('crypto'),zlib=require('zlib'),{conferir}=require('../scripts/conferir-gz.cjs');
 const rnd=crypto.randomBytes(20000),bin=Buffer.concat([Buffer.from([0xe9,3,2,0]),rnd,Buffer.alloc(100),rnd]); // repeats 20 KB apart: needs a window > 8 KB
 const gz=zlib.gzipSync(bin,{level:9,windowBits:13,memLevel:9}),bad=(b,g)=>conferir(b,g).length>0;
 if(bad(bin,gz))throw Error('conferir-gz rejects a good .bin.gz: '+conferir(bin,gz));
 if(!bad(bin,Buffer.concat([gz,crypto.randomBytes(260)])))throw Error('conferir-gz accepts the 1.20.0 signed .gz (260 bytes after the gzip)');
 if(!bad(bin,Buffer.concat([gz,Buffer.alloc(4)])))throw Error('conferir-gz accepts trailing bytes');
 if(!bad(bin,zlib.gzipSync(bin,{level:9,windowBits:15})))throw Error('conferir-gz accepts a 32 KB window');
 const other=Buffer.from(bin);other[500]^=1;
 if(!bad(other,gz))throw Error('conferir-gz accepts a .gz that differs from the .bin');
 const nomagic=Buffer.from(bin);nomagic[0]=0;
 if(!bad(nomagic,zlib.gzipSync(nomagic,{level:9,windowBits:13})))throw Error('conferir-gz accepts a .bin without magic 0xE9');
}
{ // chamadas HTTP de saída: nome por DNS assíncrono, prazos curtos e espera crescente; o laço nunca espera um nome
 const hs=source.indexOf('int httpGet(WiFiClient'),hg=source.slice(hs,source.indexOf('\n}',hs));
 if(!hg.includes('dnsResolve(host.c_str(), ip)')||!hg.includes('c.connect(IPAddress(ip), port)')||/c[.]connect[(](host|url)/.test(hg))throw Error('httpGet must connect by cached IP, never by name (blocking DNS)');
 if(!hg.includes('c.setTimeout(HTTP_CONNECT_MS)')||!/HTTP_CONNECT_MS = 1[0-9]{3};/.test(source))throw Error('connect timeout must be short (<= 1.9 s)');
 if(!source.includes('dns_gethostbyname(host, &a, dnsFound, nullptr)'))throw Error('lwIP async dns_gethostbyname with callback expected');
 const wl=fn('weatherLoop'),hl=fn('hookLoop');
 if(!wl.includes('wxBack.fail(millis())')||!wl.includes('wxBack.ok(millis(), 15UL * 60000UL)')||!wl.includes('if (d == 0) return;'))throw Error('weatherLoop: backoff and non-blocking dns wait required');
 if(!hl.includes('hookBack.fail(millis())')||!hl.includes('hookBack.ok(millis(), 0)')||!hl.includes('code == HTTP_WAIT'))throw Error('hookLoop: backoff and dns wait required');
 const tp=fn('tickPomodoro');if(tp.includes('hookFire')||tp.includes('httpGet')||tp.includes('hookLoop'))throw Error('tickPomodoro must not call HTTP');
 if(!source.includes('stallAt\\"')||!source.includes('diagStallAt = diagWhere'))throw Error('diag must report the longest loop stall and where');
}
{ // endurecimento de autenticacao, Alexa/DNS rebinding, SSRF, XSS em /update, recovery e /apps.key
 const po=source.slice(source.indexOf('static bool passOk() {'),source.indexOf('\n}',source.indexOf('static bool passOk() {'))) ;
 if(!po.includes('constTimeEq('))throw Error('passOk must compare Authorization in constant time');
 const ab=source.slice(source.indexOf('static bool authBlocked('),source.indexOf('\n}',source.indexOf('static bool authBlocked(')));
 const ac=source.slice(source.indexOf('static bool authCheck('),source.indexOf('\n}',source.indexOf('static bool authCheck(')));
 if(!ab.includes('authThrottle.blocked(')||!ac.includes('authThrottle.success(')||!ac.includes('authThrottle.fail(')||ab.includes('appsThrottle.')||ac.includes('appsThrottle.'))
  throw Error('authCheck deve continuar no contador da senha');
 const op=source.slice(source.indexOf('server.on(F("/api/otapass")'),source.indexOf('server.on(F("/api/wifireset")'));
 if(!op.includes('constTimeEq(')||!op.includes('authThrottle.fail(')||op.includes('appsThrottle.'))throw Error('/api/otapass must compare old password in constant time and throttle failures');
 const hd=fn('sendHueDescription'),ax=fn('alexaApi');
 if(!hd.includes('if (!hostOk()) { deny(); return; }'))throw Error('sendHueDescription must enforce hostOk()');
 if(!ax.includes('if (!hostOk()) { deny(); return; }')||!ax.includes('!req.startsWith(F("/api"))'))throw Error('alexaApi must enforce hostOk() and /api prefix');
 if(!ax.includes('server.hasHeader("Sec-Fetch-Site")')||!ax.includes('m == HTTP_PUT || m == HTTP_POST')||!ax.includes('if (isWrite && req.indexOf("state") > 0'))
  throw Error('alexaApi must block Sec-Fetch-Site and forbid GET ?plain= mutations');
 const fk=source.slice(source.indexOf('bool fsKeep('),source.indexOf('\n}',source.indexOf('bool fsKeep(')));
 if(!fk.includes('"/apps.key"'))throw Error('fsKeep must protect /apps.key');
 const hs=source.indexOf('int httpGet(WiFiClient'),hg=source.slice(hs,source.indexOf('\n}',hs));
 if(!hg.includes('addr == WiFi.localIP()')||!hg.includes('addr[0] == 127'))throw Error('httpGet must block loopback, link-local, multicast and self IP');
 if(update.includes('innerHTML'))throw Error('setupUpdate must not assign response text with innerHTML');
 if(!recovery.includes('secHeaders();')||!recovery.includes('no-store')||!recovery.includes('!hostOk() || !formOk()'))
  throw Error('startRecovery must enforce hostOk, secHeaders and Cache-Control: no-store');
}
const out=process.argv[2];if(!out)throw Error('output.cpp required');
const header=path.relative(path.dirname(path.resolve(out)),path.resolve(__dirname,'../smalltv-pomodoro/security.h')).replaceAll('\\','/');
fs.writeFileSync(out,`#include "${header}"
#include <string>
#include <cassert>
#include <cstdio>
#include <cctype>
#include <limits>
#include <vector>
#include <map>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#define F(s) (s)
#define PSTR(s) (s)
struct String:std::string {
 using std::string::string;using std::string::operator=;
 String(const std::string&s):std::string(s){}
 bool endsWith(const char*p)const{size_t n=strlen(p);return size()>=n&&compare(size()-n,n,p)==0;}
 void toLowerCase(){for(char &c:*this)c=tolower((unsigned char)c);}
 String substring(size_t a,size_t b=std::string::npos)const{return substr(a,b==std::string::npos?b:b-a);}
 int indexOf(const char*p)const{size_t i=find(p);return i==npos?-1:(int)i;}
 void replace(const char*a,const char*b){for(size_t i;(i=find(a))!=npos;)std::string::replace(i,strlen(a),b);}
};
enum{UPLOAD_FILE_START,UPLOAD_FILE_WRITE,UPLOAD_FILE_END,UPLOAD_FILE_ABORTED};
struct HTTPUpload{int status;String name="face",filename="photo.jpg";size_t currentSize=1;uint8_t buf[1]={0};}event;
struct{struct{void stop(){}}cli;HTTPUpload&upload(){return event;}auto&client(){return cli;}}server;  // client().stop(): recusa sem login
static bool allowed=true,password=true,fsOk=true;
static int opens,writes,deletes;static size_t written;
bool panelOk(){return allowed;}bool passOk(){return password;}bool uploadAuthed(){return passOk();}
struct FSInfo{size_t totalBytes=4000000,usedBytes=0;};
struct File{bool live=false;operator bool()const{return live;}void close(){live=false;}
 size_t write(const uint8_t*,size_t n){assert(live);writes++;written+=n;return n;}};
static std::vector<String> fsFiles;static std::vector<String> fsDirs={"/image","/gif"};
struct Dir{String dir,current;size_t at=0;bool next(){while(at<fsFiles.size()){String p=fsFiles[at++],prefix=dir+"/";if(p.compare(0,prefix.size(),prefix))continue;String n=p.substr(prefix.size());if(n.find('/')!=String::npos)continue;current=n;return true;}return false;}bool isDirectory()const{return false;}String fileName()const{return current;}};
struct{bool exists(const String&p){return std::find(fsFiles.begin(),fsFiles.end(),p)!=fsFiles.end()||std::find(fsDirs.begin(),fsDirs.end(),p)!=fsDirs.end();}
 void mkdir(const char*p){if(std::find(fsDirs.begin(),fsDirs.end(),p)==fsDirs.end())fsDirs.push_back(p);}File open(const String&p,const char*mode){opens++;if(mode[0]=='w'&&!exists(p))fsFiles.push_back(p);return {true};}
 void info(FSInfo&){}void remove(const String&p){deletes++;fsFiles.erase(std::remove(fsFiles.begin(),fsFiles.end(),p),fsFiles.end());}Dir openDir(const char*p){return {p};}}LittleFS;
bool isJpg(String s){s.toLowerCase();return s.endsWith(".jpg")||s.endsWith(".jpeg");}
bool isGif(String s){s.toLowerCase();return s.endsWith(".gif");}
bool isQoi565(String s){s.toLowerCase();return s.endsWith(".q565");}
bool validQoi565(const String&){return true;}
bool validGif(const String&){return true;}enum JpgResult:uint8_t{JPG_OK,JPG_BAD,JPG_NOMEM};static JpgResult jpgRes=JPG_OK;JpgResult validJpg(const String&){return jpgRes;}
uint32_t fsInfoAt;static size_t albumPushLimit=SIZE_MAX;
struct AlbumList{
 char*buf=nullptr;uint16_t used=0,cap=0;std::vector<uint16_t>off;
 size_t size()const{return off.size();}bool empty()const{return off.empty();}
 void clear(){free(buf);buf=nullptr;used=cap=0;off.clear();off.shrink_to_fit();}
 bool push_back(const String&s){if(off.size()>=albumPushLimit)return false;size_t len=s.length()+1;if((uint32_t)used+len>65535u)return false;if(used+len>cap){uint32_t need=(uint32_t)used+len;uint16_t nc=(uint16_t)std::min<uint32_t>(65535u,(need+255u)&~255u);char*nb=(char*)realloc(buf,nc);if(!nb)return false;buf=nb;cap=nc;}off.push_back(used);memcpy(buf+used,s.c_str(),len);used+=(uint16_t)len;return true;}
 void resize(size_t n,const String&s){clear();for(size_t i=0;i<n;i++)assert(push_back(s));}
 const char*operator[](size_t i)const{return buf+off[i];}
}album;
static bool albumListComplete=true;
${albumLimits}
static const char *MEDIA_DIRS[] = {"/image", "/gif"};
static int gifForgets=0;void gifOkForget(){gifForgets++;}
${fnFrom(alb,'rebuildAlbum')}
static int language;const char*tr(const char*a,const char*b,const char*c){return language==1?b:language==2?c:a;}
File uploadFile;String uploadPath,uploadError,packUploadError;
UploadGate photoGate,packGate;bool packFaceReady=false;
${source.slice(source.indexOf('static bool uploadWriteChunk('),source.indexOf('\n}',source.indexOf('static bool uploadWriteChunk('))+2)}
${fn('handleUpload')}
${fn('handlePackUpload')}
void reset(){jpgRes=JPG_OK;allowed=password=true;language=0;opens=writes=deletes=0;written=0;fsFiles.clear();fsDirs={"/image","/gif"};album.clear();albumListComplete=true;albumPushLimit=SIZE_MAX;uploadFile={};uploadPath="";uploadError="";packUploadError="";packFaceReady=false;photoGate={};packGate={};event={};}
void send(void(*handler)(),int status){event.status=status;handler();}
int main(){
 for(bool panel:{false,true}){reset();allowed=panel;password=false;
  send(handleUpload,UPLOAD_FILE_START);send(handleUpload,UPLOAD_FILE_WRITE);send(handleUpload,UPLOAD_FILE_END);
  assert(!opens&&!writes&&!deletes);reset();allowed=panel;password=false;
  send(handlePackUpload,UPLOAD_FILE_START);send(handlePackUpload,UPLOAD_FILE_WRITE);send(handlePackUpload,UPLOAD_FILE_END);
  assert(!opens&&!writes&&!deletes&&!packFaceReady);
 }
 reset();send(handleUpload,UPLOAD_FILE_START);send(handleUpload,UPLOAD_FILE_WRITE);send(handleUpload,UPLOAD_FILE_END);assert(opens==1&&writes==1&&written==1);
 // o que já foi conferido no álbum é esquecido antes de abrir para gravar e de novo no fim, mesmo quando o rebuild sai cedo
 reset();gifForgets=0;send(handleUpload,UPLOAD_FILE_START);assert(gifForgets==1);send(handleUpload,UPLOAD_FILE_WRITE);albumPushLimit=0;send(handleUpload,UPLOAD_FILE_END);assert(gifForgets==2);
 // foto sem memória para conferir: fica salva e o envio avisa; arquivo recusado pelo decodificador: apagado
 reset();jpgRes=JPG_NOMEM;send(handleUpload,UPLOAD_FILE_START);send(handleUpload,UPLOAD_FILE_WRITE);send(handleUpload,UPLOAD_FILE_END);assert(deletes==0&&uploadError.length()&&uploadError!="JPG fora do padrão"&&LittleFS.exists("/image/photo.jpg"));
 reset();jpgRes=JPG_BAD;send(handleUpload,UPLOAD_FILE_START);send(handleUpload,UPLOAD_FILE_WRITE);send(handleUpload,UPLOAD_FILE_END);assert(deletes==1&&uploadError=="JPG fora do padrão");
 reset();jpgRes=JPG_OK;send(handleUpload,UPLOAD_FILE_START);send(handleUpload,UPLOAD_FILE_WRITE);send(handleUpload,UPLOAD_FILE_END);assert(deletes==0&&!uploadError.length());
 reset();event.filename="a..b.jpg";send(handleUpload,UPLOAD_FILE_START);assert(uploadPath=="/image/a.b.jpg");
 reset();send(handleUpload,UPLOAD_FILE_START);event.currentSize=3*1024*1024+1;send(handleUpload,UPLOAD_FILE_WRITE);assert(!writes&&deletes==1&&!photoGate.active);
 // teto de envio: o 100º item entra; depois, nome novo recusa nos três idiomas sem criar parcial, mas substituição entra
 reset();album.resize(99,"/image/existente.jpg");event.filename="novo.jpg";send(handleUpload,UPLOAD_FILE_START);send(handleUpload,UPLOAD_FILE_WRITE);send(handleUpload,UPLOAD_FILE_END);assert(opens==1&&writes==1&&!uploadError.length()&&LittleFS.exists("/image/novo.jpg"));
 const char*full[]={"Álbum cheio (100 fotos e GIFs): apague alguns","Album full (100 photos and GIFs): delete some","Álbum lleno (100 fotos y GIF): borra algunos"};
 for(int l=0;l<3;l++){reset();language=l;album.resize(100,"/image/existente.jpg");event.filename="novo.jpg";send(handleUpload,UPLOAD_FILE_START);assert(uploadError==full[l]&&uploadPath==""&&!opens&&!writes&&!deletes&&!LittleFS.exists("/image/novo.jpg")&&!photoGate.active);}
 reset();album.resize(100,"/image/existente.jpg");fsFiles.push_back("/image/existente.jpg");event.filename="existente.jpg";send(handleUpload,UPLOAD_FILE_START);send(handleUpload,UPLOAD_FILE_WRITE);send(handleUpload,UPLOAD_FILE_END);assert(opens==1&&writes==1&&!uploadError.length()&&LittleFS.exists("/image/existente.jpg"));
 // teto do rebuild não remove o excedente da flash
 reset();for(int i=0;i<150;i++)fsFiles.push_back(String("/image/foto")+std::to_string(i)+".jpg");rebuildAlbum();assert(album.size()==ALBUM_MAX_LISTA&&fsFiles.size()==150&&!deletes);
 // realloc/limite interno falhou: preserva a lista completa anterior e bloqueia nome novo enquanto a contagem está incerta
 reset();fsFiles={"/image/a.jpg","/image/b.jpg"};rebuildAlbum();assert(album.size()==2&&albumListComplete);fsFiles.push_back("/image/c.jpg");albumPushLimit=1;rebuildAlbum();assert(album.size()==2&&!albumListComplete&&!strcmp(album[0],"/image/a.jpg")&&!strcmp(album[1],"/image/b.jpg"));event.filename="novo.jpg";send(handleUpload,UPLOAD_FILE_START);assert(uploadError.length()&&uploadPath==""&&!opens&&!writes);
 reset();send(handlePackUpload,UPLOAD_FILE_START);event.currentSize=24577;send(handlePackUpload,UPLOAD_FILE_WRITE);send(handlePackUpload,UPLOAD_FILE_END);assert(!writes&&!packFaceReady&&!packGate.active);
 reset();send(handlePackUpload,UPLOAD_FILE_START);event.currentSize=24576;send(handlePackUpload,UPLOAD_FILE_WRITE);send(handlePackUpload,UPLOAD_FILE_END);assert(writes==1&&packFaceReady);  // pacote de até 24 KB (formato 2, 1.26.0)
 reset();send(handlePackUpload,UPLOAD_FILE_START);send(handlePackUpload,UPLOAD_FILE_WRITE);send(handlePackUpload,UPLOAD_FILE_END);assert(packFaceReady&&written==1);
 reset();send(handlePackUpload,UPLOAD_FILE_START);send(handlePackUpload,UPLOAD_FILE_WRITE);send(handlePackUpload,UPLOAD_FILE_END);assert(packFaceReady&&LittleFS.exists("/faces/_novo.json"));
 event.name="preview";event.filename="p.png";send(handlePackUpload,UPLOAD_FILE_START);send(handlePackUpload,UPLOAD_FILE_ABORTED);
 assert(!packFaceReady&&!LittleFS.exists("/faces/_novo.json")&&!LittleFS.exists("/faces/_novo.png"));
 reset();send(handlePackUpload,UPLOAD_FILE_START);send(handlePackUpload,UPLOAD_FILE_ABORTED);assert(!packFaceReady);
 reset();event.name="unknown";send(handlePackUpload,UPLOAD_FILE_START);send(handlePackUpload,UPLOAD_FILE_WRITE);assert(!opens&&!writes);
 { // IPs de saída (outboundIpBad): broadcast da sub-rede bloqueado; clima exige IP público (rejeita RFC1918/CGNAT)
  auto ip4=[](uint8_t a,uint8_t b,uint8_t c,uint8_t d)->uint32_t{return (uint32_t)a|((uint32_t)b<<8)|((uint32_t)c<<16)|((uint32_t)d<<24);};
  const uint32_t self=ip4(192,168,1,108),mask=ip4(255,255,255,0);
  auto bad=[&](uint8_t a,uint8_t b,uint8_t c,uint8_t d,bool pub){return outboundIpBad(a,b,ip4(a,b,c,d),self,mask,pub);};
  assert(bad(127,0,0,1,false)&&bad(0,0,0,0,false)&&bad(169,254,1,1,false)&&bad(224,0,0,251,false)&&bad(255,255,255,255,false));
  assert(bad(192,168,1,108,false)&&bad(192,168,1,255,false)&&bad(192,168,1,0,false));  // próprio IP, broadcast e rede da sub-rede
  assert(!bad(192,168,1,50,false)&&bad(192,168,1,50,true));                            // Home Assistant vale em hooks, não no clima
  assert(bad(10,0,0,1,true)&&bad(172,16,0,1,true)&&bad(172,31,255,1,true)&&bad(100,64,0,1,true)&&bad(100,127,255,1,true));
  assert(!bad(1,1,1,1,true)&&!bad(172,32,0,1,true)&&!bad(100,128,0,1,true));
 }
 { // Accept-Language: idioma das páginas do Wi-Fi e da recuperação
  auto L=[](const char*h){return (int)langFromAccept(h);};
  assert(L("pt-BR,pt;q=0.9,en-US;q=0.8,en;q=0.7")==0);assert(L("en-US,en;q=0.9")==1);assert(L("es-419,es;q=0.9,en;q=0.5")==2);
  assert(L("fr-FR,fr;q=0.9")==1);assert(L("de;q=0.9, es;q=0.8, en;q=0.1")==2);assert(L("en;q=0.5, pt;q=0.9")==0);
  assert(L("pt;q=0, en")==1);assert(L("pt;q=0")==1);assert(L("PT-br")==0);assert(L("ptx")==1);assert(L("p")==1);assert(L("*")==1);
  assert(L("en , pt")==1);assert(L("pt , en")==0);assert(L("pt;q=abc, es;q=0.2")==2);assert(L("es;q=0.123,pt;q=0.122")==2);
  assert(L("")==255&&L(nullptr)==255);assert(L(";;;")==1);assert(L(",,,")==1);assert(L("pt;q=1.0000000")==0);assert(L("pt;")==0);assert(L("pt;q")==0);
  std::string big(5000,',');big+="es";assert(L(big.c_str())==2);
 }
 { // lista de redes do portal: sem nomes vazios nem repetidos, o sinal mais forte primeiro
  struct N{const char*s;int r;};
  auto pick=[](const std::vector<N>&v,int cap,std::vector<int>&idx){uint8_t o[32];
   int k=scanPick((int)v.size(),[&](int i,char*d){strcpy(d,v[i].s);},[&](int i){return v[i].r;},o,cap);idx.assign(o,o+k);return k;};
  std::vector<int> o;
  assert(pick({},12,o)==0);
  assert(pick({{"",-40},{"",-50}},12,o)==0);
  assert(pick({{"casa",-70},{"vizinho",-50},{"",-30},{"casa",-60},{"bar",-80}},12,o)==3&&o==std::vector<int>({1,3,4}));
  assert(pick({{"a",-50},{"a",-70}},12,o)==1&&o[0]==0);
  assert(pick({{"a",-70},{"a",-50}},12,o)==1&&o[0]==1);
  assert(pick({{"a",-50},{"a",-50}},12,o)==1&&o[0]==0);
  assert(pick({{"a",-60},{"b",-50},{"c",-70}},2,o)==2&&o==std::vector<int>({1,0}));
  assert(pick({{"a",-60},{"b",-50},{"c",-40}},2,o)==2&&o==std::vector<int>({2,1}));
  assert(pick({{"a",-60},{"b",-70},{"c",-80}},2,o)==2&&o==std::vector<int>({0,1}));
  srand(7);  // contra a conta por força bruta: sinais distintos (sem empate), nomes repetidos e vazios, qualquer limite
  const char*pool[]={"","casa","casa-5G","bar","loja","x","Y","wifi"};
  for(int t=0;t<20000;t++){
   int n=rand()%30,cap=1+rand()%14;std::vector<N> v;int perm[64];for(int i=0;i<64;i++)perm[i]=i;
   for(int i=63;i>0;i--)std::swap(perm[i],perm[rand()%(i+1)]);
   for(int i=0;i<n;i++)v.push_back({pool[rand()%8],-20-perm[i]});
   std::map<std::string,int> best;for(auto&x:v)if(x.s[0]&&(!best.count(x.s)||best[x.s]<x.r))best[x.s]=x.r;
   std::vector<std::pair<int,std::string>> want;for(auto&b:best)want.push_back({b.second,b.first});
   std::sort(want.rbegin(),want.rend());if((int)want.size()>cap)want.resize(cap);
   int k=pick(v,cap,o);assert(k==(int)want.size());
   for(int i=0;i<k;i++)assert(v[o[i]].r==want[i].first&&want[i].second==v[o[i]].s);
  }
 }
 UploadGate gate;gate.begin(true,10);assert(gate.take(10));assert(!gate.take(1));assert(!gate.take(0));
 gate.begin(true,10);assert(!gate.take(std::numeric_limits<size_t>::max()));
 const char*good[]={"http://192.168.1.2/path?a=b","http://example.com:8080/hook","http://a/"};
 for(auto u:good)assert(safeHttpUrl(u,strlen(u)));
 const char*bad[]={"http://a/\\r\\nInjected:1","http://a:65536/","http://a:0/","http://a:/","http://u@host/","https://a/","http://a/fragment#x","http://a/ space","http://a/\\t"};
 for(auto u:bad)assert(!safeHttpUrl(u,strlen(u)));
 const char nul[]="http://a/\\0hidden";assert(!safeHttpUrl(nul,sizeof(nul)-1));
 { // chave dos dados de fora (/apps.key): 32 hex minúsculos; Bearer exato, comparação de todos os bytes
  const char*k="0123456789abcdef0123456789abcdef";assert(appsKeyOk(k,32));
  assert(!appsKeyOk(k,31)&&!appsKeyOk("0123456789ABCDEF0123456789abcdef",32)&&!appsKeyOk("0123456789abcdeg0123456789abcdef",32));
  std::string b=std::string("Bearer ")+k;assert(appsBearerOk(b.c_str(),b.size(),k));
  std::string x=b;x.back()='0';assert(!appsBearerOk(x.c_str(),x.size(),k));
  x=b;x[7]='1';assert(!appsBearerOk(x.c_str(),x.size(),k));
  std::string c=std::string("bearer ")+k;assert(!appsBearerOk(c.c_str(),c.size(),k));
  std::string l=b+"0";assert(!appsBearerOk(l.c_str(),l.size(),k));assert(!appsBearerOk(b.c_str(),b.size()-1,k));
  assert(!appsBearerOk(b.c_str(),b.size(),""));assert(!appsBearerOk("Bearer ",7,k));
  std::string ruim=std::string("Bearer ")+"0123456789ABCDEF0123456789abcdef";assert(!appsBearerOk(ruim.c_str(),ruim.size(),"0123456789ABCDEF0123456789abcdef"));
 }
 const char*hosts[]={"192.168.1.2","192.168.1.2:80","0.0.0.0","255.255.255.255:65535"};
 for(auto h:hosts)assert(safeIpv4Host(h,strlen(h)));
 const char*badHosts[]={"smalltv.local","999.1.1.1","1.2.3","1.2.3.4:0","1.2.3.4:65536","1.2.3.4:80:1","1.2.3.4 ",""};
 for(auto h:badHosts)assert(!safeIpv4Host(h,strlen(h)));
 const char*own[]={"smalltv-1a2b.local","SmallTV-1A2B.LOCAL","smalltv-1a2b.local:80","smalltv-1a2b.local:65535"};
 for(auto h:own)assert(safeOwnHost(h,strlen(h),"smalltv-1a2b"));
 const char*notOwn[]={"smalltv-1a2c.local","smalltv-1a2b.local.evil.com","evil.smalltv-1a2b.local","smalltv-1a2b.loca","smalltv-1a2b.local:","smalltv-1a2b.local:0","smalltv-1a2b.local:655350","smalltv-1a2b.local:8a","smalltv-1a2b","smalltv-1a2b.localx",""};
 for(auto h:notOwn)assert(!safeOwnHost(h,strlen(h),"smalltv-1a2b"));
 assert(!safeOwnHost("x.local",7,""));
 {// mDNS mínimo: pergunta A/ANY pelo nosso nome; resposta, compressão maliciosa e rótulo com ponto
  auto q=[](std::initializer_list<uint8_t> b){return std::string(b.begin(),b.end());};
  const std::string hdr=q({0x12,0x34,0,0,0,1,0,0,0,0,0,0});
  const std::string nm=q({12})+"SmallTV-1a2b"+q({5})+"local"+q({0});
  auto ask=[&](const std::string&s,bool*qu=nullptr){return mdnsAsksFor((const uint8_t*)s.data(),s.size(),"smalltv-1a2b",qu);};
  bool qu=false;
  assert(ask(hdr+nm+q({0,1,0,1}),&qu)==MDNS_A&&!qu);
  assert(ask(hdr+nm+q({0,255,0x80,1}),&qu)==(MDNS_A|MDNS_AAAA)&&qu);
  assert(ask(hdr+nm+q({0,28,0x80,1}),&qu)==MDNS_AAAA&&qu);  // AAAA (o Windows pergunta junto com o A)
  assert(!ask(hdr+nm+q({0,16,0,1})));                       // TXT: não respondemos
  {std::string two=q({0,0,0,0,0,2,0,0,0,0,0,0})+nm+q({0,1,0,1})+q({0xC0,12,0,28,0x80,1});  // A e AAAA no mesmo pacote
   assert(ask(two,&qu)==(MDNS_A|MDNS_AAAA)&&qu);
   assert(ask(two.substr(0,two.size()-2),&qu)==MDNS_A&&!qu);}  // a 2ª pergunta cortada: vale a 1ª
  assert(!ask(hdr+nm+q({0,1,0,3})));                        // classe diferente de IN
  assert(!ask(hdr+nm+q({0,1})));                            // pergunta cortada
  std::string resp=hdr+nm+q({0,1,0,1});resp[2]=(char)0x84;assert(!ask(resp));  // é resposta, não pergunta
  assert(!ask(hdr+q({18})+"smalltv-1a2b.local"+q({0,0,1,0,1})));  // um rótulo só, com pontos
  assert(!ask(hdr+q({12})+"smalltv-1a2c"+q({5})+"local"+q({0,0,1,0,1})));
  std::string two=q({0,0,0,0,0,2,0,0,0,0,0,0})+q({5})+"other"+q({5})+"local"+q({0,0,1,0,1})+q({12})+"smalltv-1a2b"+q({0xC0,18,0,1,0,1});
  assert(ask(two));                                         // 2ª pergunta com ponteiro para ".local"
  assert(!ask(hdr+q({0xC0,12,0,1,0,1})));                   // ponteiro para si mesmo: laço limitado
  assert(!ask(hdr+q({0xC0,200,0,1,0,1})));                  // ponteiro para fora do pacote
  assert(!ask(hdr.substr(0,11)));
  uint8_t o[96],ip[4]={192,168,1,9};
  size_t m=mdnsAnswer(o,sizeof o,"smalltv-1a2b",ip,0x1234,false);
  assert(m==12+20+10+4&&o[0]==0&&o[1]==0&&o[2]==0x84&&o[7]==1&&o[5]==0&&!memcmp(o+m-4,ip,4)&&o[12+20+2]==0x80);
  m=mdnsAnswer(o,sizeof o,"smalltv-1a2b",ip,0x1234,true);
  assert(m==12+20+4+2+10+4&&o[0]==0x12&&o[1]==0x34&&o[5]==1&&o[36]==0xC0&&o[37]==12&&!memcmp(o+m-4,ip,4));
  {size_t j=12;char nb[64];assert(dnsReadName(o,m,j,nb,sizeof nb)&&!strcmp(nb,"smalltv-1a2b.local")&&j==32);}
  assert(!mdnsAnswer(o,40,"smalltv-1a2b",ip,0,false));
  assert(!mdnsAnswer(o,sizeof o,"smalltv-1a2b",ip,0,false,0));
  // percorre os registros de uma resposta: tipo, tamanho e dados de cada um, terminando no fim exato do pacote
  auto rrs=[&](const uint8_t*p,size_t n){std::vector<std::pair<int,std::string>> v;size_t j=12;char nb[64];
   unsigned qd=p[4]<<8|p[5],rr=(p[6]<<8|p[7])+(p[10]<<8|p[11]);
   for(unsigned k=0;k<qd;k++){assert(dnsReadName(p,n,j,nb,sizeof nb)&&j+4<=n);j+=4;}
   for(unsigned k=0;k<rr;k++){assert(dnsReadName(p,n,j,nb,sizeof nb)&&!strcmp(nb,"smalltv-1a2b.local")&&j+10<=n);
    int t=p[j]<<8|p[j+1];size_t l=p[j+8]<<8|p[j+9];assert(j+10+l<=n);v.push_back({t,std::string((const char*)p+j+10,l)});j+=10+l;}
   assert(j==n);return v;};
  const std::string v4((const char*)ip,4),mapped=std::string(10,0)+std::string(2,(char)0xFF)+v4;
  m=mdnsAnswer(o,sizeof o,"smalltv-1a2b",ip,0,false,MDNS_AAAA);   // só o AAAA: ele na resposta e o A como adicional
  assert(m==12+20+10+16+2+10+4&&o[7]==1&&o[11]==1);
  {auto v=rrs(o,m);assert(v.size()==2&&v[0].first==28&&v[0].second==mapped&&v[1].first==1&&v[1].second==v4);}
  m=mdnsAnswer(o,sizeof o,"smalltv-1a2b",ip,0,false,MDNS_A|MDNS_AAAA);  // os dois na resposta
  assert(o[7]==2&&o[11]==0);{auto v=rrs(o,m);assert(v.size()==2&&v[0].first==1&&v[1].first==28&&v[1].second==mapped);}
  m=mdnsAnswer(o,sizeof o,"smalltv-1a2b",ip,0x4321,true,MDNS_AAAA);  // resolvedor comum: repete a pergunta do AAAA
  assert(m==12+20+4+2+10+16+2+10+4&&o[0]==0x43&&o[5]==1&&o[32]==0&&o[33]==28);
  {auto v=rrs(o,m);assert(v.size()==2&&v[0].first==28&&v[1].first==1);}
  assert(!mdnsAnswer(o,m-1,"smalltv-1a2b",ip,0x4321,true,MDNS_AAAA));  // não cabe: nada
  assert(mdnsHasAnswer(o,m,"smalltv-1a2b"));
  {uint32_t r=12345;for(int t=0;t<20000;t++){  // pacotes aleatórios (com nomes de verdade às vezes): sem ler fora
    uint8_t b[256];size_t n=12+(r=r*1103515245+12345)%240;for(size_t k=0;k<n;k++)b[k]=(uint8_t)((r=r*1103515245+12345)>>16);
    b[2]&=t&1?0xFF:0x07;b[4]=0;b[5]=b[5]%4;if(t%3==0&&n>40)memcpy(b+12,nm.data(),nm.size());
    bool x;mdnsAsksFor(b,n,"smalltv-1a2b",&x);mdnsHasAnswer(b,n,"smalltv-1a2b");}}
  // sondagem: a pergunta que o relógio manda e a resposta de outro relógio que já usa o nome
  m=mdnsProbeQuery(o,sizeof o,"smalltv");
  assert(m==12+15+4&&o[5]==1&&o[2]==0&&o[m-4]==0&&o[m-3]==255&&o[m-2]==0x80);
  assert(mdnsAsksFor(o,m,"smalltv",&qu)&&qu);                              // outro relógio responderia
  m=mdnsAnswer(o,sizeof o,"SmallTV",ip,0,false);
  assert(mdnsHasAnswer(o,m,"smalltv")&&!mdnsHasAnswer(o,m,"smalltv-2"));
  m=mdnsAnswer(o,sizeof o,"smalltv",ip,7,true);assert(mdnsHasAnswer(o,m,"smalltv"));  // com pergunta + ponteiro
  assert(!mdnsHasAnswer(o,20,"smalltv"));                                   // pacote cortado no meio do nome
  {uint8_t pq[64];size_t pm=mdnsProbeQuery(pq,sizeof pq,"smalltv");assert(!mdnsHasAnswer(pq,pm,"smalltv"));}  // pergunta não é resposta
  {std::string big=q({0,0,0x84,0,0,0,0,1,0,0,0,0})+q({5})+"other"+q({5})+"local"+q({0,0,1,0,1,0,0,0,120,0xFF,0xFF});
   assert(!mdnsHasAnswer((const uint8_t*)big.data(),big.size(),"smalltv"));}  // tamanho de dados maior que o pacote

 }
 // hora do clima
 assert(isoToEpoch("1970-01-01T00:00")==0);assert(isoToEpoch("2026-10-23T00:30")==1792715400LL);
 assert(isoToEpoch("2026-13-01T00:00")==-1&&isoToEpoch("2026-10-23")==-1&&isoToEpoch(nullptr)==-1&&isoToEpoch("2026-10-23T0a:30")==-1);
 // cabeçalho Date do HTTP: só para mostrar a hora
 assert(httpDateToEpoch(" Wed, 28 Oct 2026 12:00:00 GMT\\r")==1793188800LL);assert(httpDateToEpoch("Thu, 01 Jan 1970 00:00:00 GMT")==-1);
 assert(httpDateToEpoch("Sat, 01 Jan 2000 00:00:00 GMT")==946684800LL&&httpDateToEpoch("Sun, 06 Nov 1994 08:49:37 GMT")==-1);assert(httpDateToEpoch("28 Oct 2026 12:00:00 GMT")==1793188800LL);
 assert(httpDateToEpoch("Wed, 28 Foo 2026 12:00:00 GMT")==-1&&httpDateToEpoch("Wed, 28 Oct 2026 25:00:00 GMT")==-1&&httpDateToEpoch("")==-1&&httpDateToEpoch(nullptr)==-1);
 assert(httpDateToEpoch("Wed, 28 Oct 2026 12:00 GMT")==-1&&httpDateToEpoch("Wed, 32 Oct 2026 12:00:00 GMT")==-1);
 {const int64_t T=1792715400LL;  // hora na memória RTC entre reinícios: soma o tempo que passou; lixo ou velho demais, não
  const uint32_t q12=(uint32_t)(5.75*4096);                              // ~5,75 µs por tick
  uint32_t tk=1000000;RtcClock c=rtcClockMake((uint32_t)T,tk);
  assert(rtcClockRestore(c,tk,q12)==T);
  assert(rtcClockRestore(c,tk+(uint32_t)(3100000.0/5.75),q12)==T+3);       // ~3,1 s depois
  assert(rtcClockRestore(c,tk-5,q12)==-1);                                 // contador voltou (ligou de novo): inválido
  assert(rtcClockRestore(c,tk+(uint32_t)(601e6/5.75),q12)==-1);            // parado há mais de 10 min
  RtcClock bad=c;bad.sec++;assert(rtcClockRestore(bad,tk,q12)==-1);       // corrompido
  RtcClock zero={0,0,0,0};assert(rtcClockRestore(zero,0,q12)==-1&&rtcClockRestore(c,tk,0)==-1);
  RtcClock old=rtcClockMake(1000,tk);assert(rtcClockRestore(old,tk,q12)==-1);
 }
 {const int64_t T=1792715400LL;  // TimeGuard: hora confirmada pelo clima; salto do SNTP desfeito até confirmar
  TimeGuard g;uint32_t ms=1000;
  assert(g.onSntp(T,ms,false)==T&&!g.ok(T,ms));                       // logo ao ligar: mostra, não grava
  assert(g.onWeather(T-300,T+5,ms+5000)==T+5&&g.ok(T+5,ms+5000));        // clima confirma
  ms+=3600000;int64_t now=T+5+3600-5;
  assert(g.onSntp(now+3,ms,false)==now+3&&g.ok(now+3,ms));             // correção pequena: aceita
  int64_t fake=now-40*86400;                                           // pacote forjado: 40 dias atrás
  assert(g.onSntp(fake,ms+10,false)==now+3&&g.undone==1&&g.ok(now+3,ms+10));
  assert(g.onSntp(T+100*86400,ms+20,false)==now+3&&g.undone==2);       // e para o futuro
  ms+=900000;now+=900;                                                 // clima de novo: a hora real segue confirmada
  assert(g.onWeather(now-600,now,ms)==now&&g.ok(now,ms));
  TimeGuard h;assert(h.onSntp(T,1000,false)==T);                       // ligou com hora falsa; o clima traz a real
  assert(h.onWeather(T+86400*3-300,T+20,21000)==T+20&&!h.ok(T+20,21000));
  assert(h.onSntp(T+86400*3,60000,false)==T+86400*3&&!h.ok(T+86400*3,60000));
  assert(h.onWeather(T+86400*3-300,T+86400*3+30,90000)==T+86400*3+30&&h.ok(T+86400*3+30,90000));
  TimeGuard k;assert(k.onSntp(T,1000,true)==T&&!k.ok(T,1000));         // sem clima: duas sincronizações
  assert(k.onSntp(T+60,61000,true)==T+60&&k.ok(T+60,61000));
  assert(k.onSntp(T-86400,121000,true)==T+120&&k.undone==1);           // salto: desfeito
  assert(k.onSntp(T-86400+60,181000,true)==T-86400+60);                // repetido 1 min depois: confirmado (sem clima, é o limite)
  TimeGuard w;w.confirm(T,4000000000u);assert(w.ok(T+400000,(uint32_t)(4000000000ull+400000000ull)));  // millis() voltando a zero
 }
 {AuthThrottle old;old.fail(5,1000);assert(old.blocked(5,1500));  // uma senha errada e 30 dias ligado: o IP não fica trancado
  uint32_t month=1000+30u*86400000u;assert(!old.blocked(5,month)&&!old.blocked(5,1000+64000UL));}
 {AuthThrottle a;assert(!a.blocked(7,1000));a.fail(7,1000);assert(a.blocked(7,1500)&&!a.blocked(8,1500)&&!a.blocked(7,2001));
  for(uint32_t ip=10;ip<20;ip++)a.fail(ip,3000+ip);assert(a.blocked(19,3100)&&!a.blocked(7,3100));}
 {RateLimit r;int n=0;for(int i=0;i<50;i++)n+=r.take(5000+i,4);assert(n==4);assert(r.take(6001,4));}
 { // espera crescente das chamadas HTTP: 2, 4, 8 e 15 min; o sucesso zera
  HttpBackoff b;assert(b.due(0));
  uint32_t t=1000,want[]={2,4,8,15,15,15};
  for(int i=0;i<6;i++){b.fail(t);uint32_t nx=b.at+b.wait;assert(nx==t+want[i]*60000UL&&b.fails==i+1);assert(!b.due(t)&&!b.due(nx-1)&&b.due(nx));t=nx;}
  b.ok(t,900000);assert(b.fails==0&&!b.due(t+899999)&&b.due(t+900000));
  b.fail(t);assert(b.at+b.wait==t+120000UL);                                // depois do sucesso recomeça em 2 min
  HttpBackoff w;w.fails=255;w.fail(5);assert(w.fails==255&&w.at+w.wait==5+900000UL);
  HttpBackoff z;z.fail(4294900000u);assert(!z.due(4294900000u+119999)&&z.due(4294900000u+120000));  // millis() dando a volta
  // depois de 24,8 dias parado (uptime de 30 dias, aviso que não disparou desde o início ou desde o último), o prazo não pode
  // parecer "no futuro": antes, due() ficava falso e todo aviso era descartado até o millis() dar a volta
  HttpBackoff d;assert(d.due(30u*86400000u));d.ok(1000,0);assert(d.due(1000)&&d.due(1000+30u*86400000u));
  d.fail(1000);assert(!d.due(1000+119999)&&d.due(1000+120000)&&d.due(1000+3000000000u));
  HttpBackoff n;n.fail(500);assert(!n.due(501));n.now();assert(n.due(501));  // "tenta já" (cidade nova, hora a confirmar)
 }
 { // cache de nomes: não bloqueia, vale 1 h, falha vira espera
  DnsCache c;uint32_t ip=0;int calls=0,mode=1;uint32_t got=0;
  auto start=[&](const char*h,uint32_t&out){calls++;if(mode==0){out=0x0100007f;return 0;}return mode;};
  assert(c.get("api.open-meteo.com",1000,ip,start)==0&&calls==1);       // em andamento: o laço segue
  assert(c.get("api.open-meteo.com",1100,ip,start)==0&&calls==1);       // sem disparar outra busca
  c.done("api.open-meteo.com",0x01020304,1500);
  assert(c.get("api.open-meteo.com",1600,ip,start)==1&&ip==0x01020304&&calls==1);
  assert(c.get("api.open-meteo.com",1500+DnsCache::TTL-1,ip,start)==1&&calls==1);   // vale 1 h
  assert(c.get("api.open-meteo.com",1500+DnsCache::TTL,ip,start)==0&&calls==2);     // venceu: busca de novo
  c.done("api.open-meteo.com",0,1500+DnsCache::TTL+50);                              // não achou
  assert(c.get("api.open-meteo.com",1500+DnsCache::TTL+60,ip,start)==-1&&calls==2);  // falha uma vez...
  assert(c.get("api.open-meteo.com",1500+DnsCache::TTL+70,ip,start)==0&&calls==3);   // ...e a seguinte recomeça
  assert(c.get("api.open-meteo.com",1500+DnsCache::TTL+70+DnsCache::WAIT,ip,start)==-1);  // sem resposta do lwIP: desiste
  c.done("api.open-meteo.com",0x05050505,0);                                          // aviso tardio é ignorado
  assert(c.find("api.open-meteo.com")==nullptr);
  mode=0;calls=0;assert(c.get("ex.com",10,ip,start)==1&&ip==0x0100007f&&calls==1);    // resolvido na hora (IP literal ou cache do lwIP)
  mode=-1;assert(c.get("ruim.com",10,ip,start)==-1&&c.find("ruim.com")==nullptr);      // erro ao iniciar
  mode=1;c.get("a.com",20,ip,start);c.get("b.com",30,ip,start);c.get("c.com",40,ip,start);
  c.done("a.com",1,40);c.done("b.com",2,41);c.done("c.com",3,42);
  assert(c.get("d.com",50,ip,start)==0&&c.find("a.com")==nullptr&&c.find("b.com")&&c.find("c.com"));  // troca o mais antigo
  std::string big(60,'x');assert(c.get(big.c_str(),60,ip,start)==-1);                  // nome grande demais
 }
 AuthThrottle throttle;uint32_t wait=0;
 assert(!throttle.blocked(1,100,&wait)&&wait==0);
 assert(throttle.fail(1,100)==1000&&throttle.blocked(1,100,&wait)&&wait==1000);
 assert(throttle.blocked(1,1099,&wait)&&wait==1&&!throttle.blocked(1,1100,&wait));
 assert(throttle.fail(1,1100)==2000);throttle.success(1);assert(!throttle.blocked(1,1100,&wait));
 AuthThrottle holes;holes.fail(10,100);holes.fail(20,100);holes.success(10);
 assert(holes.blocked(20,100,&wait)&&wait==1000);assert(!holes.blocked(30,100,&wait)&&wait==0);
 for(int i=0;i<8;i++){wait=throttle.fail(2,2000+i);}assert(wait==32000);
 assert(throttle.blocked(2,3000,&wait));
 AuthThrottle wrap;assert(wrap.fail(3,0xfffffff0UL)==1000);assert(wrap.blocked(3,20,&wait));
 puts("security: actual upload handlers deny unauthenticated writes; bounds, aborts and URL injection checks passed");
 puts("security: hora protegida contra NTP falso, bloqueio de senha por IP e limite de SSDP ok");
}
`);
