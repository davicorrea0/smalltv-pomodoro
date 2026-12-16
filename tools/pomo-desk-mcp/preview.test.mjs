// Runs against sim/previa_miniapp; build it with "sh sim/build.sh". Skipped when it is not there.
import assert from 'node:assert/strict';
import { existsSync } from 'node:fs';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import { inflateSync } from 'node:zlib';
import test from 'node:test';
import { previewPackage } from './preview.mjs';
import { createVisualizer } from './visualizers.mjs';
import { limits } from './limits.mjs';

const renderer = fileURLToPath(new URL('../../sim/out/previa_miniapp' + (process.platform === 'win32' ? '.exe' : ''), import.meta.url));
const options = { skip: existsSync(renderer) ? false : 'build the renderer with "sh sim/build.sh"' };
const size = png => [png.readUInt32BE(16), png.readUInt32BE(20)];
const face = (layers, extra = {}) => JSON.stringify({ format: 2, id: 'test', name: 'Test', bg: '#000000', ...extra, layers });
const text = extra => ({ type: 'text', x: 120, y: 100, text: 'OK', size: 3, align: 'center', color: '#ffffff', ...extra });

test('a miniapp is drawn with sample, zero, no data and night frames', options, async () => {
  const { packageJson } = createVisualizer({ template: 'gauge', id: 'power', title: 'Solar', field: 'sol', palette: 'warm', max: 30 });
  const { png, report, error } = await previewPackage(packageJson, { sol: 18 });
  assert.equal(error, undefined);
  assert.deepEqual(report.frames, ['sample {"sol":18}', 'zero', 'no data', 'night, 23:59']);
  assert.deepEqual(report.layoutWarnings, []);
  assert.deepEqual(size(png), [3 * 248 + 8, 2 * 248 + 8]);
  const idat = png.indexOf('IDAT');
  const rows = inflateSync(png.subarray(idat + 4, idat + 4 + png.readUInt32BE(idat - 4)));
  assert.equal(rows.length, (size(png)[0] * 3 + 1) * size(png)[1]);
});

test('every starter template renders without layout warnings', options, async () => {
  for (const template of ['clock', 'metric', 'gauge', 'status']) {
    const { packageJson } = createVisualizer({ template, id: 'demo', title: 'Energia solar', palette: 'mint', ...(template === 'clock' ? {} : { field: 'room' }) });
    const { report, error } = await previewPackage(packageJson, template === 'status' ? { room: 'LAVANDO' } : {});
    assert.equal(error, undefined, template);
    assert.deepEqual(report.layoutWarnings, [], template);
  }
});

test('cut and edge text is reported with its JSON path', options, async () => {
  const { report } = await previewPackage(face([text(), text({ x: 235 }), text({ x: 4, align: 'left' })]));
  assert.equal(report.layoutWarnings.length, 2);
  assert.match(report.layoutWarnings[0], /^layers\[1\].*cut off/);
  assert.match(report.layoutWarnings[1], /^layers\[2\].*spans x 4/);
});

test('the firmware refusal comes back with its JSON path', options, async () => {
  const { error, path, hint, firmwareMessage } = await previewPackage(face([text(), text({ font: 'arial' })]));
  assert.match(error, /firmware rejects/);
  assert.equal(path, 'layers[1]');
  assert.match(firmwareMessage, /camada 2/);
  assert.match(hint, /face_format/);
  assert.match((await previewPackage('{')).firmwareMessage, /JSON/);
});

test('exact states a package tests for get their own frame', options, async () => {
  const layers = [text({ text: '{x.wash}' }), { type: 'rect', x: 20, y: 20, w: 40, h: 40, color: '#ff0000', when: 'x.wash=DONE' }];
  const { report } = await previewPackage(face(layers), { wash: 'WASHING' });
  assert.ok(report.frames.some(name => name.startsWith('wash=DONE')));
});

test('a bundled gallery face renders', options, async () => {
  const json = await readFile(new URL('../../faces/bento.json', import.meta.url), 'utf8');
  const { png, error } = await previewPackage(json);
  assert.equal(error, undefined);
  assert.ok(png.length > 1000);
});

const doc = async path => (await readFile(new URL('../../' + path, import.meta.url), 'utf8')).replaceAll('\r\n', '\n');
const recipes = markdown => [...markdown.matchAll(/```json\n(\{"format":\d,"id":"receita-[\s\S]*?)\n```/g)].map(m => m[1]);

test('the animation recipes in both guides render, move and stay under the koi ceiling', options, async () => {
  const [pt, en] = await Promise.all([doc('docs/PACOTES.md'), doc('docs/PACOTES.en.md')]);
  assert.equal(recipes(en).length, 3);
  assert.deepEqual(recipes(pt), recipes(en));
  for (const json of recipes(en)) {
    const { report, error } = await previewPackage(json);
    assert.equal(error, undefined);
    assert.deepEqual(report.layoutWarnings, []);
    assert.equal(report.verdict, 'Within the koi ceiling.', JSON.stringify(report.pixelsPerFrame));
    const strip = await previewPackage(json, {}, { view: 'animation' });
    assert.equal(strip.report.moving, true);
    assert.ok(strip.report.pixelsPerFrame.worst > 0);
  }
});

test('frame cost matches the published koi figures', options, async () => {
  const { report } = await previewPackage(await doc('faces/koi.json'), {}, { view: 'animation' });
  assert.deepEqual(report.pixelsPerFrame, report.ceiling);
});

test('sprites are shown enlarged, first frames or all frames of one', options, async () => {
  const json = await doc('faces/fogueira.json');
  const all = await previewPackage(json, {}, { view: 'sprites' });
  assert.deepEqual(all.report.frames.map(f => f.split(' ')[0]), ['cena0', 'cena1', 'luz', 'vagalume', 'chama', 'lenha', 'fagulhas']);
  const one = await previewPackage(json, {}, { view: 'sprites', sprite: 'chama' });
  assert.equal(one.report.frames.length, 6);
  assert.deepEqual(size(one.png), [4 * 128 + 8, 2 * 128 + 8]);
  assert.match((await previewPackage(json, {}, { view: 'sprites', sprite: 'nada' })).error, /No sprite/);
});

test('limits told to the client match the firmware constants', async () => {
  const source = await doc('smalltv-pomodoro/facepack.cpp');
  const constant = name => Number(new RegExp('\\b' + name + ' = (\\d+)').exec(source)[1]);
  assert.equal(limits.layers, constant('MAX_LAYERS'));
  assert.equal(limits.spriteDefinitions, constant('MAX_SPRITES'));
  assert.equal(limits.format2.framesPerSprite, constant('MAX_FRAMES'));
  assert.equal(limits.format1.framesPerSprite, constant('V1_FRAMES'));
  assert.equal(limits.format2.motionLayers, constant('MAX_MOTION'));
  assert.equal(limits.format2.spriteBytes, constant('MAX_SPR_BYTES'));
  assert.equal(limits.format1.spriteBytes, constant('V1_SPR_BYTES'));
  assert.equal(limits.format1.fileBytes, constant('V1_FILE'));
  assert.equal(limits.textPoolBytes, constant('MAX_POOL'));
});

test('the showcase scene and miniapp render clean and within the budget', options, async () => {
  for (const name of ['balloons', 'plant']) {
    const json = await doc('tools/pomo-desk-mcp/showcase/' + name + '.json');
    const { report, error } = await previewPackage(json, name === 'plant' ? { pl_um: 62, pl_est: 'OK' } : {});
    assert.equal(error, undefined, name);
    assert.deepEqual(report.layoutWarnings, [], name);
    assert.equal(report.verdict, 'Within the koi ceiling.', name);
    // every state of the miniapp has its own screen, and zero keeps the state words
    if (name === 'plant') assert.equal(report.frames.filter(f => f.includes('same frame')).length, 0);
  }
});

test('the showcase packages are the output of their scripts', async () => {
  for (const name of ['balloons', 'plant']) {
    const { default: written } = await import('./showcase/' + name + '.cjs');
    assert.equal(await doc('tools/pomo-desk-mcp/showcase/' + name + '.json'), written, name + ': run node showcase/' + name + '.cjs');
  }
});
