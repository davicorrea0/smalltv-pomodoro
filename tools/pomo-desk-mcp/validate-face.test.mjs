import assert from 'node:assert/strict';
import { test } from 'node:test';
import { readdir, readFile } from 'node:fs/promises';
import { validateFace } from './validate-face.mjs';

const face = (layers, sprites, format = 2) => validateFace(JSON.stringify({
  format, id: 'test', name: 'Test', layers, sprites
}));
const sprite = { pal: { a: '#FFE6BC' }, px: ['.a', 'a.'] };
const pose = (t, x = 18) => ({ t, x, y: 24 });
const animated = keys => ({ type: 'sprite', sprite: 'icon', motion: { period: 1000, keys } });
const icon = { type: 'sprite', sprite: 'icon' };

test('sprite palette rejects extra colors, non-ASCII keys and unpainted pixels', () => {
  assert.equal(face([icon], { icon: sprite }).valid, true);
  assert.match(face([icon], { icon: { ...sprite, frames: [sprite.px, ['.b', 'a.']] } }).errors[0], /frame 2.*"b"/);
  assert.match(face([icon], { icon: { ...sprite, pal: { '.': '#000000', 'é': '#FFFFFF' } } }).errors[0], /ASCII/);
  const pal = Object.fromEntries([...('abcdefghijklmnop')].map(key => [key, '#FFFFFF']));
  assert.match(face([icon], { icon: { ...sprite, pal } }).errors[0], /15 colors/);
});

test('motion keys must follow the native timeline; loop jumps are warnings', () => {
  const sprites = { icon: sprite };
  const closed = face([animated([pose(0), pose(500, 30), pose(1000)])], sprites);
  assert.equal(closed.valid, true);
  assert.deepEqual(closed.warnings, []);
  const jump = face([animated([pose(0), pose(1000, 30)])], sprites);
  assert.equal(jump.valid, true);
  assert.match(jump.warnings[0], /jumps back/);
  for (const keys of [[pose(0), pose(900)], [pose(0), pose(0), pose(1000)], [pose(0), pose(1000, 481)]]) {
    assert.match(face([animated(keys)], sprites).errors[0], /motion key/);
  }
});

test('text budget includes byte length and copies for untranslated languages', () => {
  const layer = text => ({ type: 'text', text });
  const pt = 'é'.repeat(23) + 'a';
  assert.equal(face([layer(pt)]).valid, true);
  assert.match(face([layer(pt + '!')]).errors[0], /47 UTF-8 bytes/);
  const copies = Array.from({ length: 11 }, () => layer({ pt }));
  assert.equal(face(copies.slice(0, 10)).valid, true);
  assert.match(face(copies).errors[0], /1536 bytes/);
});

test('live reference table counts comparisons, not negations or text substitutions', () => {
  const states = Array.from({ length: 8 }, (_, i) => ({ type: 'rect', when: 'x.state=' + i }));
  assert.equal(face([...states, { type: 'rect', when: '!x.state=0' }, { type: 'text', text: '{x.other}' }]).valid, true);
  assert.match(face([...states, { type: 'rect', when: 'x.state=extra' }]).errors[0], /8 distinct/);
  assert.match(face([{ type: 'rect', when: 'x.state=' + 'é'.repeat(8) }]).errors[0], /invalid live reference/);
  assert.match(face([{ type: 'rect', when: 'x.state=0' }], undefined, 1).errors[0], /format 2/);
});

test('overlay must use a supported digits font in format 2', () => {
  assert.match(face([{ type: 'text', font: 'pixel', overlay: true }]).errors[0], /overlay requires/);
  assert.equal(face([{ type: 'text', font: 'outfit', overlay: true }]).valid, true);
});

test('bundled gallery clock faces still pass the stricter checks', async () => {
  const dir = new URL('../../faces/', import.meta.url);
  const faces = (await readdir(dir)).filter(file => file.endsWith('.json') && file !== 'catalog.json');
  assert.ok(faces.length > 0);
  for (const file of faces) {
    const result = validateFace(await readFile(new URL(file, dir), 'utf8'), file);
    assert.equal(result.valid, true, file + ': ' + result.errors.join('; '));
  }
});

test('the original Varal demo fits the live miniapp budgets', async () => {
  const json = await readFile(new URL('../../docs/img/mcp/varal.json', import.meta.url), 'utf8');
  const result = validateFace(json);
  assert.equal(result.valid, true, result.errors.join('; '));
  assert.deepEqual(result.warnings, []);
  assert.equal(result.spriteBytes, 2628);
});
