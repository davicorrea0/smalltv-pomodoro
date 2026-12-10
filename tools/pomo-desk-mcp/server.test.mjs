import assert from 'node:assert/strict';
import { fileURLToPath } from 'node:url';
import { readFile } from 'node:fs/promises';
import test from 'node:test';
import { Client } from '@modelcontextprotocol/client';
import { StdioClientTransport } from '@modelcontextprotocol/client/stdio';

test('authoring tools through the official MCP stdio client', { timeout: 15000 }, async () => {
  const client = new Client({ name: 'pomo-mcp-test', version: '1.0.0' });
  const server = fileURLToPath(new URL('./server.mjs', import.meta.url));
  try {
    await client.connect(new StdioClientTransport({ command: process.execPath, args: [server] }));
    const { tools } = await client.listTools();
    assert.deepEqual(tools.map(t => t.name).sort(), ['create_visualizer', 'get_face_example', 'get_guidelines', 'list_visualizers', 'validate_face_package']);
    const call = async (name, args) => client.callTool({ name, arguments: args });
    for (const entry of tools.filter(t => ['get_face_example', 'get_guidelines'].includes(t.name))) {
      for (const ref of entry.inputSchema.properties.id.enum) {
        const answer = await call(entry.name, { id: ref });
        assert.notEqual(answer.isError, true, ref);
        const [path, ...rest] = answer.content[0].text.split('\n\n');
        const file = await readFile(new URL('../../' + path, import.meta.url), 'utf8');
        assert.equal(rest.join('\n\n'), file, ref);
        if (entry.name === 'get_face_example') {
          const report = await call('validate_face_package', { json: file, filename: path });
          assert.equal(JSON.parse(report.content[0].text).valid, true, ref);
        }
      }
    }

    const catalog = JSON.parse((await call('list_visualizers', {})).content[0].text);
    assert.deepEqual(Object.keys(catalog.templates), ['clock', 'metric', 'gauge', 'status']);
    for (const template of Object.keys(catalog.templates)) {
      const live = template !== 'clock';
      const design = { template, id: 'demo-' + template, title: 'Desk display',
        ...(live ? { field: 'room', sample: template === 'status' ? 'READY' : 42 } : {}) };
      const result = await call('create_visualizer', design);
      assert.notEqual(result.isError, true, result.content[0].text);
      const { packageJson, previewSvg, data, kind } = JSON.parse(result.content[0].text);
      const pkg = JSON.parse(packageJson);
      assert.equal(pkg.format, live ? 2 : 1);
      assert.equal(kind, live ? 'miniapp' : 'clock_face');
      assert.match(previewSvg, /viewBox="0 0 240 240"/);
      if (live) {
        assert.equal(data.exampleBody.values.room, design.sample);
        assert.ok(pkg.layers.some(l => l.text === '{x.room}'));
        assert.match(previewSvg, new RegExp('>' + design.sample + '<'));
      }
      assert.ok(pkg.layers.some(l => l.text === '{HH}:{MM}'));
      const check = await call('validate_face_package', { json: packageJson });
      assert.equal(JSON.parse(check.content[0].text).valid, true);
    }
    const missing = await call('create_visualizer', { template: 'metric', id: 'empty', title: 'Room', field: 'room' });
    assert.match(JSON.parse(missing.content[0].text).previewSvg, />--</);
    const badDesign = await call('create_visualizer', { template: 'status', id: 'empty', title: 'Room' });
    assert.equal(badDesign.isError, true);
    const invalidId = await call('get_guidelines', { id: '../private.txt' });
    assert.equal(invalidId.isError, true);
    const check = async (json, filename) =>
      JSON.parse((await call('validate_face_package', { json, filename })).content[0].text);
    assert.match((await check('PXS1', 'scene.pxs')).errors[0], /separate binary format/);
    assert.match((await check('{')).errors[0], /Invalid JSON/);
    assert.match((await check('{"format":1,"id":"Wrong","layers":[]}')).errors[0], /lowercase/);
    const face = { format: 2, id: 'demo', name: 'Demo', layers: [{ type: 'text', text: '12:00', overlay: true }] };
    assert.equal((await check(JSON.stringify(face))).valid, true);
    assert.match((await check(JSON.stringify({ ...face, format: 1 }))).errors[0], /require format 2/);
    const oversized = JSON.stringify({ ...face, name: 'é'.repeat(13000) });
    assert.match((await check(oversized)).errors[0], /UTF-8 bytes/);
  } finally {
    await client.close();
  }
});
