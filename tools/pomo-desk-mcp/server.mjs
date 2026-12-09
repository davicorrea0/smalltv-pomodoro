import { readFile, realpath, stat } from 'node:fs/promises';
import { relative, isAbsolute, sep } from 'node:path';
import { fileURLToPath } from 'node:url';
import { McpServer } from '@modelcontextprotocol/server';
import { serveStdio } from '@modelcontextprotocol/server/stdio';
import * as z from 'zod/v4';
import { validateFace } from './validate-face.mjs';
import { createVisualizer, designInput, visualizerCatalog } from './visualizers.mjs';

const repo = new URL('../../', import.meta.url);
const guides = {
  face_format: 'docs/PACOTES.en.md',
  face_format_pt: 'docs/PACOTES.md',
  miniapp_design: 'docs/DESIGN-MINIAPPS.md',
  native_faces: 'docs/CRIAR_MOSTRADOR.md',
  firmware: 'docs/TECHNICAL.md',
  home_assistant: 'docs/HOME-ASSISTANT.md'
};
const examples = {
  large_clock: 'faces/bebas-gigante.json',
  animated_campfire: 'faces/fogueira.json',
  animated_tomato: 'faces/tomate-pulando.json',
  live_lights: 'docs/exemplos/casa-luzes.json',
  smart_plugs: 'docs/exemplos/casa-tomadas.json'
};
const text = (value, isError = false) => ({
  content: [{ type: 'text', text: value }],
  ...(isError ? { isError: true } : {})
});

async function readReference(file) {
  // Only fixed public files, even if launched outside the repository.
  const path = fileURLToPath(new URL(file, repo));
  const root = await realpath(fileURLToPath(repo));
  const actual = await realpath(path);
  const fromRoot = relative(root, actual);
  if (!fromRoot || isAbsolute(fromRoot) || fromRoot === '..' || fromRoot.startsWith('..' + sep)) {
    throw new Error('Outside checkout');
  }
  const info = await stat(actual);
  if (!info.isFile() || info.size > 128 * 1024) throw new Error('Not a supported reference file');
  return file + '\n\n' + await readFile(actual, 'utf8');
}

function addReferenceTool(server, name, description, files) {
  server.registerTool(name, {
    description,
    inputSchema: z.strictObject({ id: z.enum(Object.keys(files)) }),
    annotations: { readOnlyHint: true, openWorldHint: false }
  }, async ({ id }) => {
    try {
      return text(await readReference(files[id]));
    } catch {
      return text('Reference unavailable in this checkout: ' + files[id], true);
    }
  });
}

serveStdio(() => {
  const server = new McpServer({ name: 'pomo-desk', version: '0.1.0' });
  addReferenceTool(server, 'get_guidelines',
    'Read an official Pomo Desk guide. face_format covers JSON, sprites and animation; face_format_pt is authoritative. Select miniapp_design, native_faces or firmware for the corresponding workflow.', guides);
  addReferenceTool(server, 'get_face_example',
    'Read the original JSON of a bundled Pomo Desk clock face. Choose a clock, animated sprites, or a live-data miniapp example.', examples);
  server.registerTool('validate_face_package', {
    description: 'Check a Pomo Desk clock-face JSON package before previewing it. Accepts raw JSON text, not a file path. Checks key format and sprite limits, not device compatibility or PXS1 .pxs scenes.',
    inputSchema: z.strictObject({
      json: z.string().max(64 * 1024),
      filename: z.string().max(255).optional()
    }),
    annotations: { readOnlyHint: true, openWorldHint: false }
  }, ({ json, filename }) => text(JSON.stringify(validateFace(json, filename), null, 2)));
  server.registerTool('list_visualizers', {
    description: 'Discover the supported Pomo Desk visualizers and live miniapp templates before creating one.',
    inputSchema: z.strictObject({}),
    annotations: { readOnlyHint: true, openWorldHint: false }
  }, () => text(JSON.stringify(visualizerCatalog, null, 2)));
  server.registerTool('create_visualizer', {
    description: 'Create a complete installable Pomo Desk JSON package from a clock, metric, gauge, or status layout. Returns the package, an approximate SVG preview with optional sample data, and live miniapp field instructions. Does not connect to the clock or save files.',
    inputSchema: designInput,
    annotations: { readOnlyHint: true, openWorldHint: false }
  }, (args) => {
    const result = createVisualizer(args);
    return text(JSON.stringify(result, null, 2), Boolean(result.error));
  });
  return server;
});
