// Runs against sim/previa_miniapp; build it with "sh sim/build.sh". Skipped when it is not there.
import assert from 'node:assert/strict';
import { existsSync } from 'node:fs';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import { inflateSync } from 'node:zlib';
import test from 'node:test';
import { previewPackage } from './preview.mjs';
import { createVisualizer } from './visualizers.mjs';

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

test('the firmware refusal comes back with a path and a hint', options, async () => {
  const { error, path, hint, firmwareMessage } = await previewPackage(face([text(), text({ font: 'arial' })]));
  assert.match(error, /firmware rejects/);
  assert.equal(path, 'layers[1]');
  assert.match(firmwareMessage, /camada 2/);
  assert.match(hint, /pixel, dm, geo/);
  assert.match((await previewPackage('{')).hint, /raw package text/);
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
