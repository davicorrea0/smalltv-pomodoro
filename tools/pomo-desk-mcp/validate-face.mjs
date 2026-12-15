import { limits } from './limits.mjs';
import { validateMotion, createTextBudget, validatePalette, createReferences } from './package-checks.mjs';

// Keep limits in sync with docs/PACOTES.md and smalltv-pomodoro/facepack.cpp.
// This is a preflight, not an implementation of the firmware's parser.
const layerTypes = new Set('rect circle line text sprite mascot weather bar hand image arc ticks plant'.split(' '));
const object = value => value !== null && typeof value === 'object' && !Array.isArray(value);
const idPattern = /^[a-z0-9_-]{1,23}$/;

export function validateFace(json, filename = '') {
  const errors = [];
  const warnings = [];
  const bytes = Buffer.byteLength(json, 'utf8');
  const result = { valid: false, bytes, errors, warnings };
  if (/\.pxs$/i.test(filename) || json.startsWith('PXS1')) {
    errors.push('PXS1 .pxs scenes are a separate binary format, not JSON clock-face packages.');
    return result;
  }
  if (bytes > limits.format2.fileBytes) {
    errors.push('Package is over the firmware maximum of 24576 UTF-8 bytes.');
    return result;
  }
  let face;
  try {
    face = JSON.parse(json);
  } catch {
    errors.push('Invalid JSON; pass the raw package text, without Markdown fences.');
    return result;
  }
  if (!object(face)) {
    errors.push('The top-level JSON value must be an object.');
    return result;
  }

  const { format, id, layers, sprites = {} } = face;
  result.format = format === 1 || format === 2 ? format : null;
  if (result.format === null) errors.push('format must be the number 1 or 2.');
  if (typeof id !== 'string' || !idPattern.test(id)) {
    errors.push('id must be 1–23 lowercase letters, digits, underscores or hyphens.');
  }
  if (typeof face.name !== 'string' || !face.name.trim()) {
    warnings.push('Set a name so this face can be identified in the gallery.');
  }
  if (format === 1 && bytes > limits.format1.fileBytes) errors.push('Format 1 is limited to 16384 UTF-8 bytes.');

  if (!Array.isArray(layers) || layers.length < 1 || layers.length > limits.layers) {
    errors.push('layers must be an array with 1–48 entries.');
  } else {
    let motions = 0;
    const checkText = createTextBudget(errors);
    const checkReference = createReferences(format, errors);
    layers.forEach((layer, i) => {
      const label = 'Layer ' + (i + 1) + ': ';
      if (!object(layer) || !layerTypes.has(layer.type)) {
        errors.push(label + 'unknown or missing layer type.');
        return;
      }
      if (layer.type === 'sprite' && (typeof layer.sprite !== 'string' ||
          !object(sprites) || !Object.hasOwn(sprites, layer.sprite))) {
        errors.push(label + 'sprite must name an entry in sprites.');
      }
      checkText(layer, label);
      checkReference(layer, label);
      if (layer.overlay === true && (layer.type !== 'text' ||
          !['bebas', 'outfit', 'righteous'].includes(layer.font))) {
        errors.push(label + 'overlay requires a text layer in bebas, outfit, or righteous.');
      }
      if (layer.motion != null) {
        motions++;
        if (layer.type !== 'sprite') errors.push(label + 'motion is only supported on sprite layers.');
        else validateMotion(layer.motion, label, errors, warnings);
      }
      if (format === 1 && (layer.motion != null || layer.overlay === true)) {
        errors.push(label + 'motion and overlay require format 2.');
      }
    });
    if (motions > limits.format2.motionLayers) errors.push('Only 12 layers can use motion.');
  }
  if (!object(sprites) || Object.keys(sprites).length > limits.spriteDefinitions) {
    errors.push('sprites must be an object with at most 12 entries.');
  } else {
    let spriteBytes = 0;
    const frameLimit = format === 1 ? limits.format1.framesPerSprite : limits.format2.framesPerSprite;
    for (const [name, sprite] of Object.entries(sprites)) {
      const label = 'Sprite ' + JSON.stringify(name) + ': ';
      if (!object(sprite) || Buffer.byteLength(name, 'utf8') > 23) {
        errors.push(label + 'expected an object and a name of at most 23 UTF-8 bytes.');
        continue;
      }
      const frames = sprite.frames ?? [sprite.px];
      if (!Array.isArray(frames) || frames.length < 1 || frames.length > frameLimit) {
        errors.push(label + 'expected 1–' + frameLimit + ' frames.');
        continue;
      }
      if (sprite.fps !== undefined && (!Number.isInteger(sprite.fps) || sprite.fps < 1 || sprite.fps > limits.maxSpriteFps)) {
        errors.push(label + 'fps must be an integer from 1 to 10.');
      }
      const width = typeof frames[0]?.[0] === 'string' ? Buffer.byteLength(frames[0][0]) : 0;
      const height = Array.isArray(frames[0]) ? frames[0].length : 0;
      if (width < 1 || width > limits.spriteWidth || height < 1 || height > limits.spriteHeight || frames.some(rows =>
        !Array.isArray(rows) || rows.length !== height ||
        rows.some(row => typeof row !== 'string' || Buffer.byteLength(row) !== width))) {
        errors.push(label + 'all frames must have the same dimensions, from 1×1 to 32×32.');
        continue;
      }
      validatePalette(sprite.pal, frames, label, errors);
      spriteBytes += 4 + 2 * limits.visibleColorsPerSprite + frames.length * Math.ceil(width * height / 2);
    }
    result.spriteBytes = spriteBytes;
    const limit = format === 1 ? limits.format1.spriteBytes : limits.format2.spriteBytes;
    if (spriteBytes > limit) errors.push('Sprites exceed the format budget of ' + limit + ' bytes.');
  }
  result.valid = errors.length === 0;
  return result;
}
