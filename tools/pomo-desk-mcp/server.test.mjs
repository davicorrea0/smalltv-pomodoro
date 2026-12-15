import assert from 'node:assert/strict';
import { fileURLToPath } from 'node:url';
import { readFile } from 'node:fs/promises';
import { existsSync } from 'node:fs';
import test from 'node:test';
import { Client } from '@modelcontextprotocol/client';
import { StdioClientTransport } from '@modelcontextprotocol/client/stdio';

const renderer = fileURLToPath(new URL('../../sim/out/previa_miniapp' + (process.platform === 'win32' ? '.exe' : ''), import.meta.url));

test('authoring tools through the official MCP stdio client', { timeout: 15000 }, async () => {
  const client = new Client({ name: 'pomo-mcp-test', version: '1.0.0' });
  const server = fileURLToPath(new URL('./server.mjs', import.meta.url));
  try {
    await client.connect(new StdioClientTransport({ command: process.execPath, args: [server] }));
    assert.match(client.getInstructions(), /get_authoring_brief/);
    assert.match(client.getInstructions(), /different composition, silhouette, and visual concept/);
    assert.match(client.getInstructions(), /PXS1/);
    const { tools } = await client.listTools();
    assert.deepEqual(tools.map(t => t.name).sort(), ['create_visualizer', 'get_authoring_brief', 'get_face_example', 'get_guidelines', 'list_visualizers', 'preview_package', 'validate_face_package']);
    const call = async (name, args) => client.callTool({ name, arguments: args });
    for (const entry of tools.filter(t => ['get_face_example', 'get_guidelines'].includes(t.name))) {
      for (const ref of entry.inputSchema.properties.id.enum) {
        const answer = await call(entry.name, { id: ref });
        assert.notEqual(answer.isError, true, ref);
        const [path, ...rest] = answer.content[0].text.split('\n\n');
        const file = await readFile(new URL('../../' + path, import.meta.url), 'utf8');
        if (['animation_engine', 'full_screen_scene'].includes(ref)) {
          const part = rest.join('\n\n');
          assert.ok(file.replaceAll('\r\n', '\n').includes(part), ref);
          assert.match(part, ref === 'animation_engine' ? /Animation recipes[\s\S]*receita-neve/ : /Scene animation[\s\S]*Far from the time/);
          assert.doesNotMatch(part, /^## Limits$|^### Test$/m);
        } else assert.equal(rest.join('\n\n'), file, ref);
        if (entry.name === 'get_face_example') {
          const report = await call('validate_face_package', { json: file, filename: path });
          assert.equal(JSON.parse(report.content[0].text).valid, true, ref);
        }
      }
    }

    const kinds = ['clock_face', 'animated_scene', 'miniapp'];
    const toolInputs = id => tools.find(tool => tool.name === id).inputSchema.properties.id.enum;
    for (const kind of kinds) {
      const response = await call('get_authoring_brief', { kind });
      assert.notEqual(response.isError, true);
      const brief = JSON.parse(response.content[0].text);
      assert.equal(brief.kind, kind);
      assert.deepEqual([brief.display.width, brief.display.height, brief.display.safeTextMarginPx], [240, 240, 12]);
      assert.equal(brief.limits.maxSpriteFps, 10);
      assert.deepEqual(brief.limits.format1, { fileBytes: 16384, spriteBytes: 6144, framesPerSprite: 8 });
      assert.deepEqual(brief.limits.format2, { fileBytes: 24576, spriteBytes: 8192, framesPerSprite: 16, motionLayers: 12 });
      assert.ok(brief.guideIds.every(id => toolInputs('get_guidelines').includes(id)));
      assert.ok(brief.exampleIds.every(id => toolInputs('get_face_example').includes(id)));
      assert.ok(brief.simulatorCases.includes(kind === 'miniapp' ? 'missing / expired' : kind === 'animated_scene' ? 'loop seam' : 'wide time'));
      if (kind === 'miniapp') assert.ok(brief.design.some(rule => rule.includes('x.field=0')));
    }
    assert.equal((await call('get_authoring_brief', { kind: 'firmware' })).isError, true);
    const catalog = JSON.parse((await call('list_visualizers', {})).content[0].text);
    assert.deepEqual(Object.keys(catalog.templates), ['clock', 'metric', 'gauge', 'status']);
    for (const template of Object.keys(catalog.templates)) {
      const live = template !== 'clock';
      const design = { template, id: 'demo-' + template, title: 'Desk display',
        ...(live ? { field: 'room', sample: template === 'status' ? 'READY' : 42 } : {}) };
      const result = await call('create_visualizer', design);
      assert.notEqual(result.isError, true, result.content[0].text);
      const { packageJson, preview, data, kind, review } = JSON.parse(result.content[0].text);
      assert.equal(result.content.length, existsSync(renderer) ? 2 : 1);
      if (!existsSync(renderer)) assert.match(preview.error, /sim\/build\.sh/);
      const pkg = JSON.parse(packageJson);
      assert.equal(pkg.format, live ? 2 : 1);
      assert.equal(kind, live ? 'miniapp' : 'clock_face');
      assert.equal(review.kind, kind);
      assert.equal(review.status, 'starter_layout_not_reviewed');
      if (live) {
        assert.equal(data.exampleBody.values.room, design.sample);
        assert.match(data.empty, /NO DATA/);
        assert.ok(pkg.layers.some(l => l.text === '{x.room}' && l.font === 'pixel'));
        assert.ok(pkg.layers.some(l => l.when === '!x.room'));
        assert.ok(pkg.layers.some(l => l.when === 'x.room=0'));
      }
      assert.ok(pkg.layers.some(l => l.text === '{HH}:{MM}'));
      const check = await call('validate_face_package', { json: packageJson });
      assert.equal(JSON.parse(check.content[0].text).valid, true);
    }
    const badDesign = await call('create_visualizer', { template: 'status', id: 'empty', title: 'Room' });
    assert.equal(badDesign.isError, true);
    const invalidId = await call('get_guidelines', { id: '../private.txt' });
    assert.equal(invalidId.isError, true);
    const check = async (json, filename) =>
      JSON.parse((await call('validate_face_package', { json, filename })).content[0].text);
    assert.match((await check('PXS1', 'scene.pxs')).errors[0], /separate binary format/);
    assert.match((await check('{')).errors[0], /Invalid JSON/);
    assert.match((await check('{"format":1,"id":"Wrong","layers":[]}')).errors[0], /lowercase/);
    const face = { format: 2, id: 'demo', name: 'Demo', layers: [{ type: 'text', text: '12:00', font: 'bebas', overlay: true }] };
    assert.equal((await check(JSON.stringify(face))).valid, true);
    assert.match((await check(JSON.stringify({ ...face, format: 1 }))).errors[0], /require format 2/);
    const brokenMotion = { ...face, layers: [{ type: 'sprite', sprite: 'icon', motion: {
      period: 1000, keys: [{ t: 0, x: 10, y: 10 }, { t: 900, x: 10, y: 10 }]
    } }], sprites: { icon: { pal: { a: '#FFFFFF' }, px: ['a'] } } };
    const motionReport = await check(JSON.stringify(brokenMotion));
    assert.equal(motionReport.valid, false);
    assert.match(motionReport.errors[0], /motion key 2/);
    const oversized = JSON.stringify({ ...face, name: 'é'.repeat(13000) });
    assert.match((await check(oversized)).errors[0], /UTF-8 bytes/);
  } finally {
    await client.close();
  }
});
