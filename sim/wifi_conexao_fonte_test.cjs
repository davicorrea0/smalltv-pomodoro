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
check(app.includes('const int PREVW_OFF = WIFIH_OFF + sizeof(WifiHint);') && app.includes('const int EE_SIZE = PREVW_OFF + sizeof(PrevWifi);'), 'PrevWifi depois do WifiHint, e a EEPROM termina nele');
check(/static_assert\(sizeof\(PrevWifi\) == 104/.test(app) && /static_assert\(PREVW_OFF == 460/.test(app), 'tamanho e lugar da PrevWifi conferidos');
// rede anterior no boot: só depois da atual falhar, sem varredura nova, só na RAM até conectar; a rede que funcionou vai
// para o SDK antes de a atual ir para a EEPROM
check(i('connectPrev(ssid, psk, timeoutMs)') > i('bool ok = waitWifi(timeoutMs);') && cs.indexOf('if (!ok) {') < i('connectPrev('), 'connectPrev só depois do prazo da atual');
const cp = cut('static bool connectPrev(');
const j = (t) => cp.indexOf(t);
check(!/scanNetworks|setPhyMode|WiFi\.mode\(/.test(cp), 'connectPrev sem varredura nem troca de modo');
check(j('cur == p.ssid') > 0 && j('cur == p.ssid') < j('WiFi.begin('), 'anterior com o nome da atual não é tentada');
check(j('WiFi.begin(p.ssid, p.psk);') < j('waitWifi(timeoutMs)') && j('waitWifi(timeoutMs)') < j('WiFi.persistent(true);'), 'testa na RAM e só grava depois de conectar');
check(cp.includes('WiFi.begin(p.ssid, p.psk, 0, nullptr, false);') && j('WiFi.persistent(true);') < j('WiFi.persistent(false);') && j('WiFi.persistent(false);') < j('prevWifiPut('), 'grava sem reassociar, desliga o persistent, e a atual vai por último para a EEPROM');
// troca pelo painel: a anterior vem da configuração gravada do SDK (não da RAM) e só é guardada depois de conectar
const tn = cut('void wifiTryNew(const String &ssid, const String &psk) {');
check(tn.indexOf('wifi_station_get_config_default(&old)') > 0 && tn.indexOf('wifi_station_get_config_default(&old)') < tn.indexOf('WiFi.begin('), 'wifiTryNew lê a rede gravada antes de testar');
check(tn.indexOf('prevWifiPut(oldSsid, oldPsk)') > tn.indexOf('if (ok) {') && tn.includes('ssid != oldSsid'), 'anterior guardada só com a nova conectada e de outro nome');
// esquecer a rede apaga a anterior; o portal e o /save não sabem dela
const reset = cut('server.on(F("/api/wifireset"), HTTP_POST, [] {');
check(reset.indexOf('prevWifiClear();') > reset.indexOf('WiFi.disconnect(true);'), '/api/wifireset apaga a anterior');
const ota = fs.readFileSync(__dirname + '/../smalltv-pomodoro/modulos/ota_update.cpp', 'utf8').replace(/\r\n/g, '\n');
const recWifi = ota.slice(ota.indexOf('server.on("/rec/wifi"'), ota.indexOf('});', ota.indexOf('server.on("/rec/wifi"')));
check(recWifi.includes('prevWifiClear();'), '/rec/wifi apaga a anterior');
check(/server\.on\("\/rec\/wipe"[\s\S]*?for \(int i = 0; i < EE_SIZE; i\+\+\) EEPROM\.write\(i, 0\);/.test(ota), '/rec/wipe zera a EEPROM inteira, com a anterior');
const portal = cut('void portalRetryLoop() {'), save = source.slice(source.indexOf('server.on("/save", HTTP_POST'), source.indexOf('});', source.indexOf('server.on("/save", HTTP_POST')));
check(!/prevWifi|PrevWifi|PREVW|connectPrev/.test(portal + save), 'portal e /save sem a rede anterior');
console.log('wifi_conexao_fonte: caminho do smalltv-mod, WPA mantido, sem persistent, modo do rádio num lugar só, sem contorno nem dica; rede anterior depois do prazo, gravada só ao conectar, apagada ao esquecer');
