// Testes automatizados do simulador WebAssembly em Node.js.
const fs = require('fs');
const path = require('path');
const assert = require('assert');
const SmallTVSim = require('./smalltv-wasm.js');

const ROOT = path.join(__dirname, '..', '..');
const WASM_PATH = path.join(__dirname, 'smalltv-sim.wasm');

function hashRgba(u8) {
  let h = 2166136261 >>> 0;
  for (let i = 0; i < u8.length; i++) {
    h ^= u8[i];
    h = Math.imul(h, 16777619) >>> 0;
  }
  return h;
}

function nonBlackPixels(u8) {
  let n = 0;
  for (let i = 0; i < u8.length; i += 4) {
    if (u8[i] || u8[i + 1] || u8[i + 2]) n++;
  }
  return n;
}

function pixelAt(u8, x, y) {
  const o = (y * 240 + x) * 4;
  return [u8[o], u8[o + 1], u8[o + 2], u8[o + 3]];
}

(async () => {
  const wasmBytes = fs.readFileSync(WASM_PATH);
  const mod = new WebAssembly.Module(wasmBytes);
  const imps = WebAssembly.Module.imports(mod).map(i => `${i.module}.${i.name}`).sort();
  assert.deepStrictEqual(imps, [
    'wasi_snapshot_preview1.fd_close',
    'wasi_snapshot_preview1.fd_seek',
    'wasi_snapshot_preview1.fd_write'
  ], 'imports WASI inesperados: ' + imps.join(', '));

  const sim = await SmallTVSim.fromBytes(wasmBytes);
  const faces = sim.faces();
  assert(faces.length >= 13, 'esperado >= 13 mostradores embutidos, veio ' + faces.length);

  // 1. Todos os mostradores embutidos renderizam quadros não vazios e distintos
  const faceHashes = new Set();
  for (let i = 0; i < faces.length; i++) {
    sim.setPomodoro({ phase: 0 });
    sim.setTheme(i);
    sim.setMs(1000);
    sim.render(true);
    const fb = sim.rgba();
    assert.strictEqual(fb.length, 240 * 240 * 4);
    const nb = nonBlackPixels(fb);
    assert(nb > 200, `mostrador #${i} (${faces[i].name}) quase vazio: ${nb} px`);
    const h = hashRgba(fb);
    assert(!faceHashes.has(h), `mostrador #${i} gerou quadro repetido`);
    faceHashes.add(h);
  }

  // 2. Ordem de canais RGBA: o tomate do mostrador Tomate é vermelho (R alto, G e B baixos)
  const tomIdx = faces.findIndex(f => /tomate/i.test(f.name));
  assert(tomIdx >= 0, 'mostrador Tomate não encontrado');
  sim.setTheme(tomIdx);
  sim.setMs(0);
  sim.render(true);
  let red = 0;
  const fbT = sim.rgba();
  for (let i = 0; i < fbT.length; i += 4) if (fbT[i] > 180 && fbT[i + 1] < 100 && fbT[i + 2] < 100) red++;
  assert(red > 150, `tomate sem vermelho (RGB invertido?): ${red} px`);

  // 4. Pomodoro: foco, pausa curta, pausa longa, pausado, comemorando
  const pomoStates = [
    { phase: 1, running: true, remainingMs: 18 * 60000, totalMs: 25 * 60000, activity: 2 },
    { phase: 2, running: true, remainingMs: 4 * 60000, totalMs: 5 * 60000 },
    { phase: 3, running: true, remainingMs: 12 * 60000, totalMs: 15 * 60000 },
    { phase: 1, running: false, remainingMs: 18 * 60000, totalMs: 25 * 60000 },
    { phase: 2, running: true, remainingMs: 5 * 60000, totalMs: 5 * 60000, celebrate: true }
  ];
  const pomoHashes = new Set();
  for (const ps of pomoStates) {
    sim.setPomodoro(ps);
    sim.setMs(500);
    sim.render(true);
    const fb = sim.rgba();
    assert(nonBlackPixels(fb) > 500, 'tela do Pomodoro vazia');
    const h = hashRgba(fb);
    assert(!pomoHashes.has(h), 'estado do Pomodoro repetiu quadro');
    pomoHashes.add(h);
  }

  // 5. Gama digital ST7789V (warm.h): cor quente reduz azul e verde LCD desloca canais
  sim.setPomodoro({ phase: 0 });
  sim.setTheme(6); // LCD retrô
  sim.setDisplay({ warm: 0, lcdGreen: false, brightness: 100 });
  sim.render(true);
  const lcdNormal = Buffer.from(sim.rgba());
  sim.setDisplay({ warm: 100, lcdGreen: false, brightness: 100 });
  sim.render(false);
  const lcdWarm = Buffer.from(sim.rgba());
  let sumBlueNormal = 0, sumBlueWarm = 0;
  for (let i = 0; i < lcdNormal.length; i += 4) {
    sumBlueNormal += lcdNormal[i + 2];
    sumBlueWarm += lcdWarm[i + 2];
  }
  assert(sumBlueWarm < sumBlueNormal * 0.7, 'cor quente não reduziu o canal azul como esperado');

  sim.setDisplay({ warm: 0, lcdGreen: true, brightness: 100 });
  sim.render(false);
  const hLcdGreen = hashRgba(sim.rgba());
  assert.notStrictEqual(hLcdGreen, hashRgba(lcdNormal), 'modo verde LCD não alterou os pixels');
  sim.setDisplay({ warm: 0, lcdGreen: false, brightness: 100 });

  // 6. Pacotes reais de faces/*.json (com sprites animados e estáticos)
  for (const file of ['koi.json', 'tomate-pulando.json', 'bento.json']) {
    const json = fs.readFileSync(path.join(ROOT, 'faces', file), 'utf8');
    const res = sim.loadPack(json);
    assert(res.ok, `falha ao carregar ${file}: ${res.err}`);
    if (file !== 'bento.json') assert(res.spriteBytes > 0, `${file} devia usar bytes de sprite`);
    sim.setMs(300);
    sim.render(true);
    assert(nonBlackPixels(sim.rgba()) > 400, `pacote ${file} renderizou quase vazio`);
  }

  // 7. Pacote gerado pelo editor do painel (web/editor.js)
  const w = {};
  new Function('window', fs.readFileSync(path.join(ROOT, 'web', 'editor.js'), 'utf8'))(w);
  const edPack = w.faceEditor.pack({ m: 2, n: 'Teste', id: 'ed-wasm', b: [{ c: 'hora' }, { c: 'data' }, { c: 'temp' }] });
  const edRes = sim.loadPack(edPack);
  assert(edRes.ok, 'falha ao carregar pacote do editor: ' + edRes.err);
  sim.render(true);
  assert(nonBlackPixels(sim.rgba()) > 300, 'pacote do editor renderizou vazio');

  // 8. appData (miniapps): formato direto /api/apps/data e atalho {campo: valor}
  const putRaw = sim.putAppData(JSON.stringify({ ttl: 300, values: { temp: '24', msg: 'OK' } }));
  assert(putRaw.ok, 'appDataPut recusou payload oficial: ' + putRaw.err);
  const putRes = sim.putAppData({ temp: '25', msg: 'OI' });
  assert(putRes.ok, 'appDataPut recusou atalho válido: ' + putRes.err);
  sim.clearAppData();

  // 9. JSON inválido e pacote grande são rejeitados sem travar o WASM
  const bad1 = sim.loadPack('{invalido');
  assert.strictEqual(bad1.ok, false);
  assert(bad1.err.length > 0, 'JSON inválido deve devolver mensagem de erro');
  const bad2 = sim.loadPack('x'.repeat(40000));
  assert.strictEqual(bad2.ok, false);
  assert(bad2.err.length > 0, 'pacote acima do limite deve devolver mensagem de erro');

  sim.unloadPack();
  console.log(`wasm: ok (${faces.length} mostradores, 5 fases Pomodoro, warm.h, 3 pacotes + editor, erro JSON)`);
})();
