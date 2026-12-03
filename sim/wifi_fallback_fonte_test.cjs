// Contrato do código real de connectFallback (modulos/web_portal.cpp): o contorno nunca afrouxa a segurança do Wi-Fi e não
// grava a flash do SDK. Lê o fonte; a lógica dos passos está em wifi_fallback_test.cpp.
const source = require('./fonte.cjs');
const cut = (head) => { const a = source.indexOf(head); if (a < 0) throw Error('não achei ' + head); return source.slice(a, source.indexOf('\n}', a)); };
const fb = cut('bool connectFallback(uint32_t stepMs) {');
const check = (c, m) => { if (!c) throw Error(m); };
check(!/AUTH_OPEN|AUTH_WEP|WiFi\.persistent\(true\)|setAuthMode|open_and_wep|threshold/.test(fb), 'connectFallback não pode mexer na exigência de WPA nem ligar o persistent');
check(/WiFi\.persistent\(false\)/.test(fb), 'connectFallback precisa manter o persistent desligado');
check(fb.includes('wifiNormalReason = wifiLastReason;') && fb.indexOf('wifiNormalReason = wifiLastReason;') < fb.indexOf('wifiFallbackPlan('), 'guarda o motivo do caminho normal antes do contorno');
check(source.includes('bootWifiPath | (wifiG ? 16 : 0)'), 'boot.wf marca o radio em 11g (+16)');
check(/wifiFallbackPlan\(/.test(fb) && /wifiSetG\(false\)/.test(fb), 'plano da tabela e volta ao modo de fábrica quando nada funciona');
// só o begin() com a rede salva (SSID e senha do SDK): nunca uma rede aberta
check((fb.match(/WiFi\.begin\(/g) || []).length === 2 && !/WiFi\.begin\(\)/.test(fb) && /psk\.c_str\(\)/.test(fb), 'só begin(ssid, psk) da rede salva');
// o boot: remembered antes, fallback depois do normal e antes do portal
const main = require('fs').readFileSync(__dirname + '/../smalltv-pomodoro/main.cpp', 'utf8').replace(/\r\n/g, '\n');
check(main.includes('if (!connectStored(20000) && !connectFallback(7000)) {') && main.indexOf('connectFallback(7000)') < main.indexOf('startPortal();'), 'main: connectStored, connectFallback e so entao o portal');
// rádio num estado conhecido: dentro do connectStored, depois do mode(STA) e antes do primeiro begin; modo aplicado uma vez
const cs = cut('bool connectStored(uint32_t timeoutMs) {');
check(cs.indexOf('WiFi.mode(WIFI_STA)') >= 0 && cs.indexOf('wifiApplyRemembered();') > cs.indexOf('WiFi.mode(WIFI_STA)') && cs.indexOf('wifiApplyRemembered();') < cs.indexOf('WiFi.begin('), 'wifiApplyRemembered depois do mode(STA) e antes do begin');
check(cs.indexOf('scanBeforeJoin();') > 0 && fb.indexOf('scanBeforeJoin();') > 0 && fb.indexOf('scanBeforeJoin();') < fb.indexOf('WiFi.begin('), 'varredura antes de conectar sem dica e no contorno');
const ar = cut('void wifiApplyRemembered() {');
check((ar.match(/wifiSetG[(]/g) || []).length === 1 && ar.includes('WiFi.setOutputPower(20.5f);'), 'um wifiSetG só e potência de 20,5 dBm');
// o modo lembrado vai no byte livre do WifiHint (sem aumentar a EEPROM)
check(/\(uint8_t\)\(wifiG \? 1 : 0\)/.test(source) && /sizeof\(WifiHint\) == 16/.test(require('fs').readFileSync(__dirname + '/../smalltv-pomodoro/app.h', 'utf8')), 'pad do WifiHint');
console.log('wifi_fallback_fonte: contorno só com WPA da rede salva, sem persistent, ordem do boot e modo lembrado no pad ok');
