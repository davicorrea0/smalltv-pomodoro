// Desgaste da flash do SDK: com WiFi.persistent(true), WiFi.mode() e softAP() gravam o modo e o AP na flash a cada
// troca (núcleo 3.1.2, ESP8266WiFiGeneric.cpp, mode()). O persistent fica desligado (padrão do núcleo) e só é ligado
// logo antes de uma gravação de propósito: a rede no /save do portal, a troca pelo painel (wifiTryNew), a volta para a
// rede anterior no boot (connectSaved, só quando ela conecta), a promoção de vaga salva no portal (portalRetryLoop, só após
// wifiUp()) e o esquecimento (wifireset, rec/wifi, rec/wipe). Este teste confere isso no código real: sete ligações, cada
// uma seguida de WiFi.begin() ou de WiFi.disconnect(true), nenhuma no connectStored nem no boot normal; connectSaved e
// portalRetryLoop desligam de novo logo depois (o boot e o portal seguem só na RAM).
const source = require('./fonte.cjs');
const ligas = [...source.matchAll(/WiFi\.persistent\(true\)/g)].map(m => m.index);
if (ligas.length !== 7) throw Error('WiFi.persistent(true) deve aparecer só nas 7 gravações de propósito, achei ' + ligas.length);
for (const i of ligas) {
  const depois = source.slice(i, i + 160);
  if (!/WiFi\.(begin\(|disconnect\(true\))/.test(depois)) throw Error('WiFi.persistent(true) sem gravação logo depois: ' + depois.slice(0, 80));
}
for (const head of ['bool connectStored(uint32_t timeoutMs) {', 'void startPortal() {']) {
  const a = source.indexOf(head), b = source.indexOf('\n}', a);
  if (a < 0) throw Error('não achei ' + head);
  let corpo = source.slice(a, b);
  if (head.startsWith('void startPortal')) corpo = corpo.slice(0, corpo.indexOf('server.on("/save"'));  // o /save liga de propósito
  if (/WiFi\.persistent\(true\)/.test(corpo)) throw Error(head + ' não pode ligar o persistent');
}
const troca = source.slice(source.indexOf('void wifiTryNew(const String &ssid, const String &psk) {'));
const corpoT = troca.slice(0, troca.indexOf('safeRestart();'));
if (!(corpoT.indexOf('WiFi.persistent(false)') >= 0 && corpoT.indexOf('WiFi.persistent(false)') < corpoT.indexOf('WiFi.begin(') && corpoT.indexOf('if (ok)') < corpoT.indexOf('WiFi.persistent(true)')) || corpoT.includes('disconnect(true')) throw Error('wifiTryNew: testar na RAM e gravar só depois de conectar');
const cpA = source.indexOf('static bool connectSaved('), cp = source.slice(cpA, source.indexOf('\n}', cpA));
if (!/WiFi\.persistent\(true\);\n\s*WiFi\.begin\([^\n]*false\);[^\n]*\n\s*WiFi\.persistent\(false\);/.test(cp)) throw Error('connectSaved: persistent ligado só para a gravação e desligado logo depois');
const prA = source.indexOf('void portalRetryLoop() {'), pr = source.slice(prA, source.indexOf('\n}', prA));
const prUp = pr.indexOf('if (wifiUp())'), prRst = pr.indexOf('safeRestart();', prUp), prP1 = pr.indexOf('WiFi.persistent(true);');
if (prP1 < prUp || prP1 > prRst || !/WiFi\.persistent\(true\);\n\s*WiFi\.begin\([^\n]*false\);\n\s*WiFi\.persistent\(false\);/.test(pr))
  throw Error('portalRetryLoop: persistent ligado só após wifiUp() e desligado logo depois');
console.log('wifi_flash: persistent só ligado nas 7 gravações de propósito; boot e portal não gravam a flash sem conectar');
