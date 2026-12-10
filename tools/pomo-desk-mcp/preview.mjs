// Previews with the firmware's own parser and renderer: sim/previa_miniapp, built by sim/build.sh.
// Nothing is drawn in JavaScript and no file is read or written, the frames travel over stdin/stdout.
import { spawn } from 'node:child_process';
import { existsSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { crc32, deflateSync } from 'node:zlib';

const renderer = fileURLToPath(new URL('../../sim/out/previa_miniapp' + (process.platform === 'win32' ? '.exe' : ''), import.meta.url));
const rendererMissing = 'The preview needs the firmware renderer. At the repository root run "sh sim/build.sh" (see docs/TECHNICAL.md#building), then "git checkout -- faces/ docs/ smalltv-pomodoro/web.h".';
const FRAME = 240 * 240 * 2;
const HEAD = 12;  // pixels off screen, average and worst frame cost in thousandths
const KOI = { average: 0.115, worst: 0.329 };  // docs/PACOTES.en.md, "Animation engine"
const SAFE = 12;

function run(request) {
  return new Promise(resolve => {
    const child = spawn(renderer, ['-'], { timeout: 10000, windowsHide: true });
    const out = [];
    let err = '';
    child.stdout.on('data', chunk => out.push(chunk));
    child.stderr.on('data', chunk => { err += chunk; });
    child.stdin.on('error', () => {});
    child.on('error', error => resolve({ code: -1, err: error.message }));
    child.on('close', code => {
      const bytes = Buffer.concat(out);
      const frames = [];
      for (let at = 0; at + HEAD + FRAME <= bytes.length; at += HEAD + FRAME) {
        frames.push({ outside: bytes.readUInt32LE(at), average: bytes.readUInt32LE(at + 4) / 1000,
          worst: bytes.readUInt32LE(at + 8) / 1000, pixels: bytes.subarray(at + HEAD, at + HEAD + FRAME) });
      }
      resolve({ code, err, frames });
    });
    child.stdin.end(JSON.stringify(request));
  });
}

function png(width, height, rgb) {
  const chunk = (type, data) => {
    const head = Buffer.alloc(8);
    head.writeUInt32BE(data.length);
    head.write(type, 4);
    const tail = Buffer.alloc(4);
    tail.writeUInt32BE(crc32(data, crc32(type)));
    return Buffer.concat([head, data, tail]);
  };
  const rows = Buffer.alloc((width * 3 + 1) * height);
  for (let y = 0; y < height; y++) rgb.copy(rows, y * (width * 3 + 1) + 1, y * width * 3, (y + 1) * width * 3);
  const header = Buffer.alloc(13);
  header.writeUInt32BE(width);
  header.writeUInt32BE(height, 4);
  header[8] = 8;
  header[9] = 2;
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', header),
    chunk('IDAT', deflateSync(rows)), chunk('IEND', Buffer.alloc(0))]);
}

// Frames side by side on a gray gap. half shows every other pixel, for sprite tiles drawn at an even scale.
function sheet(frames, perRow = 3, half = false) {
  const gap = 8;
  const tile = half ? 120 : 240;
  const step = half ? 2 : 1;
  const columns = Math.min(perRow, frames.length);
  const width = columns * (tile + gap) + gap;
  const height = Math.ceil(frames.length / columns) * (tile + gap) + gap;
  const rgb = Buffer.alloc(width * height * 3, 96);
  frames.forEach((pixels, i) => {
    const left = gap + (i % columns) * (tile + gap);
    const top = gap + Math.floor(i / columns) * (tile + gap);
    for (let p = 0; p < tile * tile; p++) {
      const v = pixels.readUInt16LE((Math.floor(p / tile) * 240 + (p % tile)) * step * 2);
      const at = ((top + Math.floor(p / tile)) * width + left + (p % tile)) * 3;
      rgb[at] = (v >> 11) * 255 / 31;
      rgb[at + 1] = ((v >> 5) & 63) * 255 / 63;
      rgb[at + 2] = (v & 31) * 255 / 31;
    }
  });
  return png(width, height, rgb);
}

const strings = value => typeof value === 'string' ? [value]
  : value && typeof value === 'object' ? Object.values(value).filter(v => typeof v === 'string') : [];

// Which outside fields the package reads, and which exact values it tests for.
function liveFields(layers) {
  const fields = new Map();
  const add = (name, value) => {
    if (!fields.has(name)) fields.set(name, new Set());
    if (value !== undefined && value !== '' && value !== '0') fields.get(name).add(value);
  };
  for (const layer of layers) {
    for (const ref of [layer?.when, layer?.value]) {
      const match = typeof ref === 'string' && /^!?x\.([a-z0-9_]{1,8})(?:=(.*))?$/.exec(ref);
      if (match) add(match[1], match[2]);
    }
    if (layer?.type === 'text') {
      for (const text of strings(layer.text)) {
        for (const match of text.matchAll(/\{x\.([a-z0-9_]{1,8})\}/g)) add(match[1]);
      }
    }
  }
  return fields;
}

function scenarios(fields, data) {
  const send = values => [{ ttl: 300, values }];
  if (!fields.size) {
    return [{ name: 'day, 14:37' }, { name: 'night, 23:59', hora: 23, minuto: 59 }, { name: 'no weather', semClima: true }];
  }
  const sample = Object.fromEntries([...fields].map(([name, values]) => [name, data[name] ?? [...values][0] ?? 42]));
  const states = [];
  for (const [name, values] of fields) {
    for (const value of values) {
      if (String(sample[name]) !== value && states.length < 4) {
        states.push({ name: name + '=' + value, envios: send({ ...sample, [name]: value }) });
      }
    }
  }
  return [
    { name: 'sample ' + JSON.stringify(sample), envios: send(sample) },
    // only numbers go to zero: a state word turned into "0" would show a screen no sender produces
    { name: 'zero', envios: send(Object.fromEntries(Object.entries(sample).map(([name, value]) => [name, typeof value === 'number' ? 0 : value]))) },
    { name: 'no data', envios: [] },
    ...states,
    { name: 'night, 23:59', hora: 23, minuto: 59, envios: send(sample) }
  ];
}

// One extra frame per still text layer, alone, white on black: its real size with the firmware fonts.
function textProbes(face, layers, envios) {
  return layers.flatMap((layer, index) => {
    if (layer?.type !== 'text' || layer.motion) return [];
    const { when, glow, bg, color2, ...rest } = layer;
    const alone = { format: face.format, id: 'probe', bg: '#000000', layers: [{ ...rest, color: '#ffffff' }] };
    return [{ index, state: { pacote: JSON.stringify(alone), hora: 23, minuto: 59, envios } }];
  });
}

function layoutWarning(index, { outside, pixels }) {
  const where = 'layers[' + index + ']: text ';
  if (outside) return where + 'is cut off, ' + outside + ' pixels fall outside the 240×240 screen. Move it or lower size.';
  let left = 240, top = 240, right = -1, bottom = -1;
  for (let p = 0; p < 240 * 240; p++) {
    if (!pixels.readUInt16LE(p * 2)) continue;
    const x = p % 240, y = Math.floor(p / 240);
    left = Math.min(left, x); right = Math.max(right, x);
    top = Math.min(top, y); bottom = Math.max(bottom, y);
  }
  if (right < 0 || (left >= SAFE && top >= SAFE && right < 240 - SAFE && bottom < 240 - SAFE)) return;
  return where + 'spans x ' + left + '–' + right + ', y ' + top + '–' + bottom + '; keep important text inside ' + SAFE + '–' + (239 - SAFE) + '.';
}

// The firmware answers in Portuguese and counts layers from 1: point at the JSON. The accepted
// values are not copied here, they would drift from facepack.cpp; the guide lists them.
function explainRejection(message) {
  const layer = /camada (\d+)/.exec(message);
  return {
    ...(layer ? { path: 'layers[' + (Number(layer[1]) - 1) + ']' } : {}),
    firmwareMessage: message,
    hint: 'The message is the firmware\'s own, in Portuguese. get_guidelines("face_format") lists the accepted types, fields and limits.'
  };
}

const object = value => value !== null && typeof value === 'object' && !Array.isArray(value);

async function render(json, states) {
  const { code, err, frames } = await run({ pacote: json, estados: states });
  if (code === 2) return { error: 'The firmware rejects this package.', ...explainRejection(err) };
  if (code !== 0 || frames.length !== states.length) {
    return { error: 'The renderer failed' + (err ? ': ' + err : '.') + ' If sim/out is old, run "sh sim/build.sh" again.' };
  }
  return { frames };
}

const animated = (layers, sprites) => layers.some(layer => layer?.motion || layer?.glow ||
  (layer?.type === 'sprite' && sprites[layer.sprite]?.frames?.length > 1));

function budget({ average, worst }) {
  return {
    pixelsPerFrame: { average, worst },
    ceiling: KOI,
    verdict: average > KOI.average || worst > KOI.worst
      ? 'Over the koi ceiling: use smaller sprites, mix fps values, put fewer shapes under moving things.'
      : 'Within the koi ceiling.'
  };
}

// Sprites that all change on the same tick are the usual cause of a heavy, mechanical frame.
function unisonNotes(layers, sprites) {
  const byFps = new Map();
  for (const layer of layers) {
    const sprite = layer?.type === 'sprite' && sprites[layer.sprite];
    if (sprite?.frames?.length > 1) {
      const fps = sprite.fps ?? 4;
      byFps.set(fps, (byFps.get(fps) ?? new Set()).add(layer.sprite));
    }
  }
  return [...byFps].filter(([, names]) => names.size > 2)
    .map(([fps, names]) => [...names].join(', ') + ' all change at ' + fps + ' fps, on the same tick. Mix tempos.');
}

// Every frame of one sprite, or the first frame of each, enlarged over the package background by the firmware itself.
async function spriteSheet(face, sprites, name, background = face.bg) {
  if (name !== undefined && !Object.hasOwn(sprites, name)) return { error: 'No sprite called ' + JSON.stringify(name) + '.' };
  const picked = (name === undefined ? Object.keys(sprites) : [name]).slice(0, 12).flatMap(key => {
    const sprite = sprites[key];
    const all = sprite?.frames ?? [sprite?.px];
    return (name === undefined ? all.slice(0, 1) : all.slice(0, 16)).map((rows, frame) => ({ key, sprite, rows, frame }));
  });
  if (!picked.length) return { error: 'This package has no sprites.' };
  const states = picked.map(({ sprite, rows }) => {
    const w = rows?.[0]?.length || 1;
    const h = rows?.length || 1;
    const size = Math.max(2, Math.floor(108 / Math.max(w, h)) * 2);
    return { pacote: JSON.stringify({ format: 1, id: 'probe', bg: background, sprites: { s: { pal: sprite?.pal, px: rows } },
      layers: [{ type: 'sprite', sprite: 's', size, x: Math.floor((240 - w * size) / 2), y: Math.floor((240 - h * size) / 2) }] }) };
  });
  const { frames, ...failure } = await render(JSON.stringify(face), states);
  if (!frames) return failure;
  return {
    png: sheet(frames.map(f => f.pixels), 4, true),
    report: {
      view: 'sprites',
      frames: picked.map(({ key, rows, frame }) => key + ' ' + rows[0].length + '×' + rows.length + ' frame ' + (frame + 1)),
      check: 'Silhouette readable when flat? One light direction? Outline colored and only where needed? Stray single pixels? Same anchor in every frame?'
    }
  };
}

export async function previewPackage(json, data = {}, { view = 'screen', sprite, background, seconds = 8 } = {}) {
  if (!existsSync(renderer)) return { error: rendererMissing };
  let face = null;
  try { face = JSON.parse(json); } catch { /* the firmware parser reports it */ }
  const layers = Array.isArray(face?.layers) ? face.layers.slice(0, 48) : [];
  const sprites = object(face?.sprites) ? face.sprites : {};
  if (view === 'sprites') {
    // let the firmware judge the whole package first, so the probes only ever fail for the same reason
    const whole = await render(json, [{}]);
    return whole.frames ? spriteSheet(face, sprites, sprite, background) : whole;
  }
  const states = scenarios(liveFields(layers), data);
  const moving = animated(layers, sprites);
  if (view === 'animation') {
    // the extra 130 ms keeps a regular step from always landing on the same sprite frame
    const times = Array.from({ length: 8 }, (_, i) => Math.round(i * seconds * 1000 / 8) + i * 130);
    const { frames, ...failure } = await render(json, times.map((ms, i) => ({ envios: states[0].envios, ms, custo: i === 0 })));
    if (!frames) return failure;
    return {
      png: sheet(frames.map(f => f.pixels), 4),
      report: {
        view: 'animation',
        frames: times.map(ms => (ms / 1000).toFixed(1) + ' s'),
        moving,
        ...budget(frames[0]),
        notes: unisonNotes(layers, sprites)
      }
    };
  }
  if (moving) states[0].custo = true;
  const probes = textProbes(face, layers, states[0].envios ?? []);
  const { frames, ...failure } = await render(json, [...states, ...probes.map(p => p.state)]);
  if (!frames) return failure;
  const shown = [];
  const names = [];
  states.forEach(({ name }, i) => {
    const same = shown.findIndex(frame => frame.equals(frames[i].pixels));
    if (same >= 0) names[same] += ' (same frame: ' + name + ')';
    else { shown.push(frames[i].pixels); names.push(name); }
  });
  return {
    png: sheet(shown),
    report: {
      renderedBy: 'firmware parser and renderer (sim/previa_miniapp), 1×, 240×240 per frame',
      frames: names,
      layoutWarnings: probes.map((probe, i) => layoutWarning(probe.index, frames[states.length + i])).filter(Boolean),
      ...(moving ? { ...budget(frames[0]), notes: unisonNotes(layers, sprites), next: 'Call again with view "animation" to see it move.' } : {}),
      notShown: 'Night amber tint, backlight level and images stored on the clock. Test those on the device.'
    }
  };
}
