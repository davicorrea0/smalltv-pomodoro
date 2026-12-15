import { createMcpHandler } from '@modelcontextprotocol/server';
import { createPomoDeskServer, section } from '../core.mjs';
import { createPreviewPackage } from '../preview-core.mjs';
import { createWasmRunner } from './wasm-renderer.mjs';

const CORS_HEADERS = {
  'Access-Control-Allow-Origin': '*',
  'Access-Control-Allow-Methods': 'GET, POST, DELETE, OPTIONS',
  'Access-Control-Allow-Headers': 'Content-Type, Accept, MCP-Protocol-Version, Mcp-Session-Id, Last-Event-ID',
  'Access-Control-Expose-Headers': 'MCP-Protocol-Version, Mcp-Session-Id'
};

const TOOLS = [
  'get_guidelines',
  'get_face_example',
  'get_authoring_brief',
  'validate_face_package',
  'preview_package',
  'list_visualizers',
  'create_visualizer'
];

function withCors(response) {
  const headers = new Headers(response.headers);
  for (const [k, v] of Object.entries(CORS_HEADERS)) headers.set(k, v);
  return new Response(response.body, {
    status: response.status,
    statusText: response.statusText,
    headers
  });
}

function jsonResponse(data, status = 200) {
  return new Response(JSON.stringify(data, null, 2), {
    status,
    headers: { 'Content-Type': 'application/json; charset=utf-8', ...CORS_HEADERS }
  });
}

export function createWorkerApp({ wasmModule, references }) {
  if (!wasmModule) throw new Error('Missing compiled WASM module');
  if (!references || typeof references !== 'object') throw new Error('Missing bundled references');

  const runWasm = createWasmRunner(wasmModule);
  const previewPackage = createPreviewPackage(runWasm, {
    isAvailable: () => true,
    rendererLabel: 'firmware parser and renderer (previa-miniapp.wasm), 1×, 240×240 per frame'
  });

  async function readReference(file, heading) {
    if (!Object.hasOwn(references, file)) {
      throw new Error('Reference unavailable in bundle: ' + file);
    }
    const content = references[file];
    return file + '\n\n' + (heading ? section(content, heading) : content);
  }

  const mcpHandler = createMcpHandler(
    () => createPomoDeskServer({ readReference, previewPackage }),
    {
      legacy: 'stateless',
      maxRequestBodySize: 1024 * 1024
    }
  );

  return {
    async fetch(request) {
      if (request.method === 'OPTIONS') {
        return new Response(null, { status: 204, headers: CORS_HEADERS });
      }
      const url = new URL(request.url);
      if (request.method === 'GET' && (url.pathname === '/' || url.pathname === '/health')) {
        return jsonResponse({
          name: 'pomo-desk',
          version: '0.1.0',
          transport: 'streamable-http',
          endpoint: '/mcp',
          tools: TOOLS,
          docs: 'https://davicorrea0.github.io/smalltv-pomodoro/mcp.html'
        });
      }
      if (url.pathname === '/mcp' || (request.method === 'POST' && url.pathname === '/')) {
        return withCors(await mcpHandler.fetch(request));
      }
      return jsonResponse({ error: 'Not found', endpoint: '/mcp' }, 404);
    },
    previewPackage
  };
}
