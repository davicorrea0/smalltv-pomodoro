// Previews with the firmware's own parser and renderer: sim/previa_miniapp, built by sim/build.sh.
// Nothing is drawn in JavaScript and no file is read or written, the frames travel over stdin/stdout.
import { spawn } from 'node:child_process';
import { existsSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { crc32, deflateSync } from 'node:zlib';

const renderer = fileURLToPath(new URL('../../sim/out/previa_miniapp' + (process.platform === 'win32' ? '.exe' : ''), import.meta.url));
const rendererMissing = 'The preview needs the firmware renderer. At the repository root run "sh sim/build.sh" (see docs/TECHNICAL.md#building), then "git checkout -- faces/ docs/ smalltv-pomodoro/web.h".';
const FRAME = 240 * 240 * 2;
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
      for (let at = 0; at + 4 + FRAME <= bytes.length; at += 4 + FRAME) {
        frames.push({ outside: bytes.readUInt32LE(at), pixels: bytes.subarray(at + 4, at + 4 + FRAME) });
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

// 240×240 frames side by side, up to three per row, on a gray gap.
function sheet(frames) {
  const gap = 8;
  const columns = Math.min(3, frames.length);
  const width = columns * (240 + gap) + gap;
  const height = Math.ceil(frames.length / columns) * (240 + gap) + gap;
  const rgb = Buffer.alloc(width * height * 3, 96);
  frames.forEach((pixels, i) => {
    const left = gap + (i % columns) * (240 + gap);
    const top = gap + Math.floor(i / columns) * (240 + gap);
    for (let p = 0; p < 240 * 240; p++) {
      const v = pixels.readUInt16LE(p * 2);
      const at = ((top + Math.floor(p / 240)) * width + left + (p % 240)) * 3;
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
    { name: 'zero', envios: send(Object.fromEntries([...fields.keys()].map(name => [name, 0]))) },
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

// The firmware answers in Portuguese and counts layers from 1: point at the JSON and list what it accepts.
function explainRejection(message) {
  const layer = /camada (\d+)/.exec(message);
  const hints = [
    [/tipo desconhecido/, 'type must be one of rect, circle, line, text, sprite, mascot, weather, bar, hand, image, arc, ticks, plant.'],
    [/font\/align\/when/, 'One of these is not accepted. font: pixel, dm, geo, dseg, bebas, outfit, righteous. align: left, center, right. when: day, night, rain, dry, weather, noweather, goal, nogoal, streak, or x.field. value: sec, min, hour, focos, hum, or x.field.'],
    [/nao existe/, 'The sprite name must be a key of "sprites".'],
    [/use "format": 2/, 'Set "format": 2 to use motion, overlay, live data or the larger limits.'],
    [/JSON invalido/, 'Send the raw package text, without Markdown fences or comments.']
  ];
  return {
    ...(layer ? { path: 'layers[' + (Number(layer[1]) - 1) + ']' } : {}),
    firmwareMessage: message,
    ...Object.fromEntries(hints.filter(([pattern]) => pattern.test(message)).map(([, hint]) => ['hint', hint]))
  };
}

export async function previewPackage(json, data = {}) {
  if (!existsSync(renderer)) return { error: rendererMissing };
  let face = null;
  try { face = JSON.parse(json); } catch { /* the firmware parser reports it */ }
  const layers = Array.isArray(face?.layers) ? face.layers.slice(0, 48) : [];
  const states = scenarios(liveFields(layers), data);
  const probes = textProbes(face, layers, states[0].envios ?? []);
  const { code, err, frames } = await run({ pacote: json, estados: [...states, ...probes.map(p => p.state)] });
  if (code === 2) return { error: 'The firmware rejects this package.', ...explainRejection(err) };
  if (code !== 0 || frames.length !== states.length + probes.length) {
    return { error: 'The renderer failed' + (err ? ': ' + err : '.') + ' If sim/out is old, run "sh sim/build.sh" again.' };
  }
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
      notShown: 'Night amber tint, backlight level, animation over time and images stored on the clock. Test those on the device.'
    }
  };
}
