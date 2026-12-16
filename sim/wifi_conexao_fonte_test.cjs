// Contrato do código real da conexão do boot (modulos/web_portal.cpp, main.cpp) desde a 1.26.10, issue #250: o caminho do
// smalltv-mod, sem o contorno em 11g e sem a dica de canal/BSSID. O comportamento (tempos, wf, gravações do modo) está no
// wifi_ip_test.cjs; aqui ficam as regras que o SDK de mentira não pega.
const fs = require('fs');
const source = require('./fonte.cjs');
const cut = (head) => { const a = source.indexOf(head); if (a < 0) throw Error('não achei ' + head); return source.slice(a, source.indexOf('\n}', a)); };
const check = (c, m) => { if (!c) throw Error(m); };
const cs = cut('bool connectStored(uint32_t timeoutMs) {');
// nunca afrouxa a segurança nem grava a flash do SDK no boot
check(!/AUTH_OPEN|AUTH_WEP|WiFi\.persistent\(true\)|setAuthMode|open_and_wep|threshold/.test(cs), 'connectStored não mexe na exigência de WPA nem liga o persistent');
check(cs.indexOf('wifiHarden()') > 0, 'a exigência de WPA continua no connectStored');
// rádio em estado conhecido antes de qualquer begin; varredura antes do begin com a rede salva
const i = (t) => cs.indexOf(t);
check(i('WiFi.mode(WIFI_STA)') >= 0 && i('wifiRadioDefaults();') > i('WiFi.mode(WIFI_STA)') && i('wifiRadioDefaults();') < i('WiFi.begin('), 'wifiRadioDefaults depois do mode(STA) e antes do begin');
check(i('WiFi.scanNetworks();') > 0 && i('WiFi.scanNetworks();') < i('WiFi.persistent(false);') && i('WiFi.persistent(false);') < i('WiFi.begin(ssid.c_str(), psk.c_str());'), 'varredura e persistent desligado antes do begin(ssid, senha)');
check((cs.match(/WiFi\.begin\(/g) || []).length === 2, 'um begin com a rede salva e um begin() sem rede salva, nada além');
check(!/WIFIH_OFF|WifiHint|EEPROM/.test(cs), 'sem a dica de canal/BSSID da EEPROM');
// o modo do rádio só muda num lugar e só se for diferente (o SDK grava a flash a cada troca)
const rd = cut('static void wifiRadioDefaults() {');
check(rd.includes('if (WiFi.getPhyMode() != WIFI_PHY_MODE_11N) WiFi.setPhyMode(WIFI_PHY_MODE_11N);') && rd.includes('WiFi.setOutputPower(20.5f);'), '11n só se mudou, e 20,5 dBm');
check((source.match(/setPhyMode\(/g) || []).length === 1 && (source.match(/setOutputPower\(/g) || []).length === 1, 'modo e potência do rádio só no wifiRadioDefaults');
check(!/connectFallback|wifiFallbackPlan|wifiHintSave|wifiPinned|EEPROM\.(get|put)\(WIFIH_OFF/.test(source), 'o contorno em 11g e a dica saíram');
// boot: um prazo só, depois o portal
const main = fs.readFileSync(__dirname + '/../smalltv-pomodoro/main.cpp', 'utf8').replace(/\r\n/g, '\n');
check(main.includes('if (!connectStored(30000)) {') && main.indexOf('connectStored(30000)') < main.indexOf('startPortal();'), 'main: connectStored(30000) e então o portal');
check(!/wifiHintSave|connectFallback/.test(main), 'main sem dica nem contorno');
// a EEPROM mantém o espaço da dica reservado (quem volta para a 1.26.9 ainda o lê); a rede anterior vem depois dele
const app = fs.readFileSync(__dirname + '/../smalltv-pomodoro/app.h', 'utf8');
check(/sizeof\(WifiHint\) == 16/.test(app), 'WifiHint reservado na EEPROM');
check(app.includes('const int PREVW_OFF = WIFIH_OFF + sizeof(WifiHint);') && app.includes('const int EE_SIZE = PREVW_OFF + PREVW_N * sizeof(PrevWifi);') && app.includes('inline int prevWifiOff(int i)'), 'vagas PrevWifi seguidas depois do WifiHint, e a EEPROM termina na última');
check(/static_assert\(sizeof\(PrevWifi\) == 104/.test(app) && /static_assert\(PREVW_OFF == 460/.test(app) && /static_assert\(PREVW_N == 3 && EE_SIZE == 772/.test(app), 'tamanho, lugar e número de vagas conferidos (a vaga 0 é a PrevWifi do #257, sem migração)');
// redes conhecidas no boot: só depois da atual falhar, uma varredura (repetida se vier vazia), só as que aparecem, até PREVW_N (3), só
// na RAM até conectar; a rede que funcionou vai para o SDK antes de a atual ir para a EEPROM
check(i('connectSaved(ssid, psk)') > i('bool ok = waitWifi(timeoutMs);') && cs.indexOf('if (!ok) {') < i('connectSaved('), 'connectSaved só depois do prazo da atual');
const cp = cut('static bool connectSaved(');
const j = (t) => cp.indexOf(t);
check(!/setPhyMode|WiFi\.mode\(/.test(cp), 'connectSaved sem troca de modo do rádio');
check(j('cur != s[i].ssid') > 0 && j('cur != s[i].ssid') < j('WiFi.scanNetworks()') && j('if (tem)') < j('WiFi.scanNetworks()'), 'sem conhecida com outro nome não varre e a com o nome da atual não é tentada');
check(j('if (n <= 0) n = WiFi.scanNetworks();') > j('WiFi.scanNetworks()') && (cp.match(/WiFi\.scanNetworks\(\)/g) || []).length === 2, 'a varredura é repetida uma vez só, se vier vazia');
check(cp.includes('pick, PREVW_N);') && j('salvasPick(') < j('WiFi.begin(c.ssid, c.psk);'), 'até PREVW_N (3), só as que a varredura achou');
check(j('WiFi.begin(c.ssid, c.psk);') < j('waitWifi(20000)') && j('waitWifi(20000)') < j('WiFi.persistent(true);'), 'testa na RAM por 20 s e só grava depois de conectar');
check(cp.includes('WiFi.begin(c.ssid, c.psk, 0, nullptr, false);') && j('WiFi.persistent(true);') < j('WiFi.persistent(false);') && j('WiFi.persistent(false);') < j('prevWifiRemember('), 'grava no SDK sem reassociar, desliga o persistent e só então a atual entra na lista');
check(j('WiFi.scanDelete();') > 0 && j('WiFi.scanDelete();') < j('WiFi.begin(c.ssid, c.psk);'), 'a varredura sai do heap antes de conectar');
// troca pelo painel: a anterior vem da configuração gravada do SDK (com recuo para a RAM) e só é guardada depois de conectar
const tn = cut('void wifiTryNew(const String &ssid, const String &psk) {');
check(tn.indexOf('readDefaultWifi(') > 0 && tn.indexOf('readDefaultWifi(') < tn.indexOf('WiFi.begin('), 'wifiTryNew lê a rede gravada antes de testar');
check(tn.lastIndexOf('WiFi.persistent(false);') > tn.indexOf('if (ok) {') && tn.indexOf('prevWifiRemember(oldSsid, oldPsk, ssid.c_str())') > tn.indexOf('if (ok) {'), 'wifiTryNew: desliga persistent e guarda a antiga só com a nova conectada');
// esquecer a rede apaga a anterior; /save preserva a rede anterior e /api/wificonnect aceita senha salva sem expor .psk
const reset = cut('server.on(F("/api/wifireset"), HTTP_POST, [] {');
check(reset.indexOf('prevWifiClear();') > reset.indexOf('WiFi.disconnect(true);'), '/api/wifireset apaga a anterior');
const ota = fs.readFileSync(__dirname + '/../smalltv-pomodoro/modulos/ota_update.cpp', 'utf8').replace(/\r\n/g, '\n');
const recWifi = ota.slice(ota.indexOf('server.on("/rec/wifi"'), ota.indexOf('});', ota.indexOf('server.on("/rec/wifi"')));
check(recWifi.includes('prevWifiClear();'), '/rec/wifi apaga a anterior');
check(/server\.on\("\/rec\/wipe"[\s\S]*?for \(int i = 0; i < EE_SIZE; i\+\+\) EEPROM\.write\(i, 0\);/.test(ota), '/rec/wipe zera a EEPROM inteira, com a anterior');
const portal = cut('void portalRetryLoop() {'), save = source.slice(source.indexOf('server.on("/save", HTTP_POST'), source.indexOf('\n  });', source.indexOf('server.on("/save", HTTP_POST')));
check(save.includes('readDefaultWifi(') && save.includes('prevWifiRemember(') && !/server\.send\([^;]*\.psk/.test(save), '/save preserva a rede anterior sem expor .psk');
check(portal.includes('prevWifiLoad(') && portal.includes('prevWifiRemember(') && !/server\.send\([^;]*\.psk/.test(portal), 'portalRetryLoop tenta as conhecidas e preserva a anterior');
const wc = source.slice(source.indexOf('server.on(F("/api/wificonnect"), HTTP_POST'), source.indexOf('\n  });', source.indexOf('server.on(F("/api/wificonnect"), HTTP_POST')));
check(wc.includes('if (!guard()) return;') && wc.includes('prevWifiGet(') && !/server\.send\([^;]*\.psk/.test(wc), '/api/wificonnect: guard, aceita rede salva e não vaza .psk');
// esquecer só as conhecidas: POST protegido, mantém a atual (sem disconnect nem persistent)
const fa = source.indexOf('server.on(F("/api/wififorget"), HTTP_POST, [] {'), fg = source.slice(fa, source.indexOf('\n  });', fa));
check(fg.includes('if (!guard()) return;') && fg.includes('prevWifiClear();') && !/disconnect|persistent|safeRestart/.test(fg), '/api/wififorget: guard e só apaga as conhecidas');
// nome e senha das conhecidas nunca saem: nem no state/diag nem na varredura (só a contagem e a marca)
const dj = cut('static void diagJson(String &j, uint8_t frag) {'), wa = source.indexOf('server.on(F("/api/wifiscan"), HTTP_GET, [] {'), ws = source.slice(wa, source.indexOf('\n  });', wa));
check(!/\.psk|PrevWifi|prevWifiLoad/.test(dj + ws), 'diag e /api/wifiscan sem senha nem registro das conhecidas');
check(dj.includes('j += prevWifiCount();') && ws.includes('prevWifiKnows(') && ws.includes('prevWifiCount()'), 'diag.pw é a contagem e a varredura marca as conhecidas');
// a lista só é lida e gravada por estas funções
const quem = [...source.matchAll(/prevWifiLoad\(/g)].length;
check(quem >= 4 && !/prevWifiLoad\([^)]*\)[^;]*j \+=|server\.send\([^;]*\.psk/.test(source), 'prevWifiLoad só dentro das funções da lista');
console.log('wifi_conexao_fonte: caminho do smalltv-mod, WPA mantido, sem persistent, modo do rádio num lugar só, sem contorno nem dica; rede anterior depois do prazo, gravada só ao conectar, apagada ao esquecer');
