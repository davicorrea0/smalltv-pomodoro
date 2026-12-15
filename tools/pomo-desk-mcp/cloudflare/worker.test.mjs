import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { inflateSync } from 'node:zlib';
import test from 'node:test';
import { createWorkerApp } from './app.mjs';
import { REFERENCES } from './dist/references.generated.mjs';

const cloudflareDir = fileURLToPath(new URL('./', import.meta.url));
const rootDir = resolve(cloudflareDir, '../../..');
const wasmBytes = readFileSync(resolve(cloudflareDir, 'dist/previa-miniapp.wasm'));
const wasmModule = new WebAssembly.Module(wasmBytes);
const app = createWorkerApp({ wasmModule, references: REFERENCES });

async function readRpcResponse(res) {
  const ctype = res.headers.get('content-type') || '';
  const text = await res.text();
  if (ctype.includes('text/event-stream')) {
    const dataLines = text
      .split(/\r?\n/)
      .filter(line => line.startsWith('data:'))
      .map(line => line.slice(5).trim())
      .filter(Boolean);
    assert.ok(dataLines.length > 0, `Empty SSE response: ${text}`);
    return JSON.parse(dataLines[dataLines.length - 1]);
  }
  return JSON.parse(text);
}

async function rpc(method, params = {}, id = 1, protocolVersion) {
  const headers = {
    'Content-Type': 'application/json',
    'Accept': 'application/json, text/event-stream'
  };
  if (protocolVersion) headers['MCP-Protocol-Version'] = protocolVersion;
  const req = new Request('https://pomo-desk-mcp.workers.dev/mcp', {
    method: 'POST',
    headers,
    body: JSON.stringify({ jsonrpc: '2.0', id, method, params })
  });
  const res = await app.fetch(req);
  assert.equal(res.status, 200, `Expected 200 for ${method}, got ${res.status}`);
  assert.equal(res.headers.get('access-control-allow-origin'), '*');
  const body = await readRpcResponse(res);
  assert.equal(body.error, undefined, `Unexpected RPC error for ${method}: ${JSON.stringify(body.error)}`);
  return body.result;
}

test('WASM renderer computes koi frame cost matching native build', async () => {
  const koi = readFileSync(resolve(rootDir, 'faces/koi.json'), 'utf8');
  const { report, error, png } = await app.previewPackage(koi, {}, { view: 'animation' });
  assert.equal(error, undefined);
  assert.ok(Buffer.isBuffer(png));
  assert.deepEqual(report.pixelsPerFrame, { average: 0.115, worst: 0.329 });
});

test('GET /health and OPTIONS /mcp return metadata and CORS headers', async () => {
  const preflight = await app.fetch(new Request('https://pomo-desk-mcp.workers.dev/mcp', { method: 'OPTIONS' }));
  assert.equal(preflight.status, 204);
  assert.equal(preflight.headers.get('access-control-allow-origin'), '*');
  assert.match(preflight.headers.get('access-control-allow-headers') || '', /MCP-Protocol-Version/i);

  const health = await app.fetch(new Request('https://pomo-desk-mcp.workers.dev/health'));
  assert.equal(health.status, 200);
  const info = await health.json();
  assert.equal(info.name, 'pomo-desk');
  assert.equal(info.transport, 'streamable-http');
  assert.equal(info.endpoint, '/mcp');
  assert.equal(info.tools.length, 7);
});

test('Streamable HTTP MCP serves initialize, all 7 tools, all 22 references, and valid PNG previews', async () => {
  const init = await rpc('initialize', {
    protocolVersion: '2025-06-18',
    capabilities: {},
    clientInfo: { name: 'worker-test', version: '1.0.0' }
  });
  assert.match(init.instructions, /get_authoring_brief/);

  const { tools } = await rpc('tools/list', {});
  assert.deepEqual(tools.map(t => t.name).sort(), [
    'create_visualizer',
    'get_authoring_brief',
    'get_face_example',
    'get_guidelines',
    'list_visualizers',
    'preview_package',
    'validate_face_package'
  ]);

  let refCalls = 0;
  for (const tool of tools.filter(t => ['get_face_example', 'get_guidelines'].includes(t.name))) {
    for (const refId of tool.inputSchema.properties.id.enum) {
      const res = await rpc('tools/call', { name: tool.name, arguments: { id: refId } }, ++refCalls);
      assert.notEqual(res.isError, true, `${tool.name}(${refId}) errored`);
      assert.ok(res.content[0].text.length > 50, `${tool.name}(${refId}) empty`);
    }
  }
  assert.equal(refCalls, 22);

  const brief = await rpc('tools/call', { name: 'get_authoring_brief', arguments: { kind: 'miniapp' } }, 30);
  assert.equal(JSON.parse(brief.content[0].text).kind, 'miniapp');

  const created = await rpc('tools/call', {
    name: 'create_visualizer',
    arguments: { template: 'gauge', id: 'solar-desk', title: 'Solar', field: 'sol', sample: 18, max: 30 }
  }, 31);
  assert.equal(created.content.length, 2);
  assert.equal(created.content[1].type, 'image');
  assert.equal(created.content[1].mimeType, 'image/png');

  const { packageJson } = JSON.parse(created.content[0].text);
  const check = await rpc('tools/call', {
    name: 'validate_face_package',
    arguments: { json: packageJson }
  }, 32);
  assert.equal(JSON.parse(check.content[0].text).valid, true);

  const preview = await rpc('tools/call', {
    name: 'preview_package',
    arguments: { json: packageJson, data: { sol: 18 } }
  }, 33);
  assert.equal(preview.content.length, 2);
  assert.equal(preview.content[1].mimeType, 'image/png');
  const png = Buffer.from(preview.content[1].data, 'base64');
  const width = png.readUInt32BE(16);
  const height = png.readUInt32BE(20);
  assert.deepEqual([width, height], [3 * 248 + 8, 2 * 248 + 8]);
  const idat = png.indexOf('IDAT');
  const rawRows = inflateSync(png.subarray(idat + 4, idat + 4 + png.readUInt32BE(idat - 4)));
  assert.equal(rawRows.length, (width * 3 + 1) * height);
});
