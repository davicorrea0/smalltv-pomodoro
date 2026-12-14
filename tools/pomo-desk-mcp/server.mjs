import { readFile, realpath, stat } from 'node:fs/promises';
import { relative, isAbsolute, sep } from 'node:path';
import { fileURLToPath } from 'node:url';
import { McpServer } from '@modelcontextprotocol/server';
import { serveStdio } from '@modelcontextprotocol/server/stdio';
import * as z from 'zod/v4';
import { validateFace } from './validate-face.mjs';
import { createVisualizer, designInput, visualizerCatalog } from './visualizers.mjs';
import { previewPackage } from './preview.mjs';
import { authoringKinds, authoringInstructions, getAuthoringBrief, getDraftReview } from './authoring.mjs';

const repo = new URL('../../', import.meta.url);
const guides = {
  face_format: 'docs/PACOTES.en.md',
  face_format_pt: 'docs/PACOTES.md',
  miniapp_design: 'docs/DESIGN-MINIAPPS.md',
  native_faces: 'docs/CRIAR_MOSTRADOR.md',
  firmware: 'docs/TECHNICAL.md',
  home_assistant: 'docs/HOME-ASSISTANT.md',
  pixel_art: 'docs/PIXEL-ART.md',
  contributing: 'AGENTS.md',
  animation_engine: ['docs/PACOTES.en.md', '## Animation engine'],
  full_screen_scene: ['docs/PACOTES.en.md', '### Full-screen scene']
};
const examples = {
  large_clock: 'faces/bebas-gigante.json',
  animated_campfire: 'faces/fogueira.json',
  animated_tomato: 'faces/tomate-pulando.json',
  live_lights: 'docs/exemplos/casa-luzes.json',
  smart_plugs: 'docs/exemplos/casa-tomadas.json',
  washer: 'docs/exemplos/casa-lavadora.json',
  bento_clock: 'faces/bento.json',
  room_clock: 'faces/quartinho.json',
  animated_aquarium: 'faces/aquario.json',
  living_pond: 'faces/koi.json',
  showcase_scene: 'tools/pomo-desk-mcp/showcase/balloons.json',
  showcase_miniapp: 'tools/pomo-desk-mcp/showcase/plant.json'
};
const image = png => ({ type: 'image', data: png.toString('base64'), mimeType: 'image/png' });
const text = (value, isError = false) => ({
  content: [{ type: 'text', text: value }],
  ...(isError ? { isError: true } : {})
});

// A section runs from its heading to the next heading of the same level or higher, outside code fences.
function section(markdown, heading) {
  const level = heading.indexOf(' ');
  const lines = markdown.split(/\r?\n/);
  const start = lines.indexOf(heading);
  if (start < 0) throw new Error('Section not found');
  let fenced = false;
  let end = start + 1;
  for (; end < lines.length; end++) {
    if (lines[end].startsWith('```')) fenced = !fenced;
    const hashes = /^#+(?= )/.exec(lines[end]);
    if (!fenced && hashes && hashes[0].length <= level) break;
  }
  return lines.slice(start, end).join('\n');
}

async function readReference(file, heading) {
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
  const content = await readFile(actual, 'utf8');
  return file + '\n\n' + (heading ? section(content, heading) : content);
}

function addReferenceTool(server, name, description, files) {
  server.registerTool(name, {
    description,
    inputSchema: z.strictObject({ id: z.enum(Object.keys(files)) }),
    annotations: { readOnlyHint: true, openWorldHint: false }
  }, async ({ id }) => {
    const [file, heading] = [files[id]].flat();
    try {
      return text(await readReference(file, heading));
    } catch {
      return text('Reference unavailable in this checkout: ' + file, true);
    }
  });
}

serveStdio(() => {
  const server = new McpServer({ name: 'pomo-desk', version: '0.1.0' }, { instructions: authoringInstructions });
  addReferenceTool(server, 'get_guidelines',
    'Read an official Pomo Desk guide. animation_engine (how motion, frames and redraw really work, with recipes) and pixel_art (how to draw the sprites) come before any art; full_screen_scene for scenes. face_format covers JSON, sprites and animation; face_format_pt is authoritative. Select miniapp_design, native_faces or firmware for the corresponding workflow.', guides);
  addReferenceTool(server, 'get_face_example',
    'Read the original JSON of a bundled Pomo Desk clock face. Choose a clock, animated sprites, or a live-data miniapp example.', examples);
  server.registerTool('get_authoring_brief', {
    description: 'Read this first for a Smalltv Pomo Desk clock face, animated scene, or miniapp. Returns the official project design guidance, supported limits, original examples, and the visual checks to perform.',
    inputSchema: z.strictObject({ kind: z.enum(authoringKinds) }),
    annotations: { readOnlyHint: true, openWorldHint: false }
  }, ({ kind }) => text(JSON.stringify(getAuthoringBrief(kind), null, 2)));
  server.registerTool('validate_face_package', {
    description: 'Check a Pomo Desk clock-face JSON package before previewing it. Accepts raw JSON text, not a file path. Checks size, layers, sprite palettes, motion, text storage and live conditions. Not a renderer, device compatibility check, or PXS1 validator; then call preview_package to run the firmware parser and see the screen.',
    inputSchema: z.strictObject({
      json: z.string().max(64 * 1024),
      filename: z.string().max(255).optional()
    }),
    annotations: { readOnlyHint: true, openWorldHint: false }
  }, ({ json, filename }) => text(JSON.stringify(validateFace(json, filename), null, 2)));
  server.registerTool('preview_package', {
    description: 'See a package exactly as the SmallTV draws it, with the firmware parser and renderer. Call it after every change. view "screen" (default): several states, cut or edge text, and pixels per frame. view "animation": eight moments over "seconds", with the frame cost. view "sprites": every sprite enlarged, or all frames of the one named in "sprite", over the package bg or over "background", to judge the pixel art. data gives sample values for x.field references.',
    inputSchema: z.strictObject({
      json: z.string().max(24 * 1024),
      data: z.record(z.string().regex(/^[a-z0-9_]{1,8}$/), z.union([z.number().int(), z.string().max(15)])).optional(),
      view: z.enum(['screen', 'animation', 'sprites']).optional(),
      sprite: z.string().max(23).optional(),
      background: z.string().regex(/^#[0-9a-fA-F]{6}$/).optional(),
      seconds: z.number().int().min(1).max(60).optional()
    }),
    annotations: { readOnlyHint: true, openWorldHint: false }
  }, async ({ json, data, ...options }) => {
    const { png, report, ...failure } = await previewPackage(json, data, options);
    if (!png) return text(JSON.stringify(failure, null, 2), true);
    return { content: [...text(JSON.stringify(report, null, 2)).content, image(png)] };
  });
  server.registerTool('list_visualizers', {
    description: 'Discover the supported Pomo Desk visualizers and live miniapp templates before creating one.',
    inputSchema: z.strictObject({}),
    annotations: { readOnlyHint: true, openWorldHint: false }
  }, () => text(JSON.stringify(visualizerCatalog, null, 2)));
  server.registerTool('create_visualizer', {
    description: 'Create a complete installable Pomo Desk JSON package from a clock, metric, gauge, or status layout. Returns the package, a firmware-rendered PNG preview with optional sample data (when the renderer is built), and live miniapp field instructions. A starter layout only. Use get_authoring_brief before designing. Does not connect to the clock or save files.',
    inputSchema: designInput,
    annotations: { readOnlyHint: true, openWorldHint: false }
  }, async (args) => {
    const result = createVisualizer(args);
    if (result.error) return text(JSON.stringify(result, null, 2), true);
    const data = result.data ? result.data.exampleBody.values : {};
    const { png, report, ...failure } = await previewPackage(result.packageJson, data);
    const answer = text(JSON.stringify({ ...result, preview: png ? report : failure, review: getDraftReview(result.kind) }, null, 2));
    if (png) answer.content.push(image(png));
    return answer;
  });
  return server;
});
