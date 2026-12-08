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
// a EEPROM mantém o espaço da dica reservado (quem volta para a 1.26.9 ainda o lê)
check(/sizeof\(WifiHint\) == 16/.test(fs.readFileSync(__dirname + '/../smalltv-pomodoro/app.h', 'utf8')), 'WifiHint reservado na EEPROM');
console.log('wifi_conexao_fonte: caminho do smalltv-mod, WPA mantido, sem persistent, modo do rádio num lugar só, sem contorno nem dica');
