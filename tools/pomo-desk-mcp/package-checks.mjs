import { limits } from './limits.mjs';

const object = value => value !== null && typeof value === 'object' && !Array.isArray(value);
const utf8 = value => Buffer.byteLength(value, 'utf8');
const between = (value, min, max) => Number.isInteger(value) && value >= min && value <= max;

export function validateMotion(motion, label, errors, warnings) {
  const { period, keys } = motion;
  if (!object(motion) || !between(period, 100, 60000) ||
      !Array.isArray(keys) || !between(keys.length, 2, 6)) {
    errors.push(label + 'motion needs period 100–60000 ms and 2–6 keys.');
    return;
  }
  let previous = -1;
  for (const [i, key] of keys.entries()) {
    if (!object(key) || !between(key.x, -480, 480) || !between(key.y, -480, 480) ||
        !between(key.t, 0, period) || key.t <= previous || (i === 0 && key.t !== 0) ||
        (i === keys.length - 1 && key.t !== period)) {
      errors.push(label + 'motion key ' + (i + 1) +
        ' needs integer x/y from −480 to 480 and increasing t from 0 to period.');
      return;
    }
    previous = key.t;
  }
  const first = keys[0];
  const last = keys.at(-1);
  if (first.x !== last.x || first.y !== last.y) {
    warnings.push(label + 'the end of the motion jumps back to the first position.');
  }
}

export function validatePalette(palette, frames, label, errors) {
  if (palette !== undefined && !object(palette)) {
    errors.push(label + 'pal must be an object.');
    return;
  }
  const entries = Object.keys(palette ?? {});
  if (entries.length > limits.visibleColorsPerSprite) errors.push(label + 'pal supports at most 15 colors.');
  if (entries.some(key => key === limits.transparentPixel || !/^[ -~]$/.test(key))) {
    errors.push(label + 'palette keys must be single printable ASCII characters; "." is transparent.');
  }
  for (const [index, rows] of frames.entries()) {
    const unknown = [...new Set(rows.join(''))].find(key => key !== limits.transparentPixel && !entries.includes(key));
    if (unknown !== undefined) {
      errors.push(label + 'frame ' + (index + 1) + ' uses ' + JSON.stringify(unknown) + ' without a palette entry.');
      return;
    }
  }
}

export function createTextBudget(errors) {
  // The firmware allocates a sentinel byte plus one terminator per stored string.
  let used = 1;
  return (layer, label) => {
    let strings;
    if (layer.type === 'image') strings = [layer.file ?? ''];
    else if (layer.type === 'text') {
      if (object(layer.text)) {
        const pt = layer.text.pt ?? '';
        strings = [pt, layer.text.en ?? pt, layer.text.es ?? pt];
      } else strings = [layer.text ?? ''];
    } else return;
    for (const value of strings) {
      if (typeof value !== 'string' || value.includes('\0')) {
        errors.push(label + 'text and file values must be strings without NUL characters.');
        continue;
      }
      const bytes = utf8(value);
      if (bytes > limits.textBytesPerLayer) errors.push(label + 'each text or file string is limited to 47 UTF-8 bytes.');
      const before = used;
      used += bytes + 1;
      if (before <= limits.textPoolBytes && used > limits.textPoolBytes) errors.push(label + 'package text storage exceeds 1536 bytes.');
    }
  };
}

export function createReferences(format, errors) {
  const registered = new Set();
  const check = (ref, label, allowComparison) => {
    const match = /^x\.([a-z0-9_]{1,8})(?:=([\s\S]*))?$/.exec(ref);
    const operand = match?.[2];
    if (!match || match[0] !== ref || ref.includes('\0') || (operand !== undefined && (!allowComparison || utf8(operand) > 15))) {
      errors.push(label + 'invalid live reference: ' + JSON.stringify(ref) + '.');
      return false;
    }
    return true;
  };
  return (layer, label) => {
    const when = typeof layer.when === 'string' ? layer.when.replace(/^!/, '') : '';
    const value = ['bar', 'arc'].includes(layer.type) ? layer.value : '';
    for (const [ref, allowComparison] of [[when, true], [value, false]]) {
      if (typeof ref !== 'string' || !ref.startsWith('x.')) continue;
      if (!check(ref, label, allowComparison)) continue;
      if (format === 1) errors.push(label + 'live conditions and values require format 2.');
      const before = registered.size;
      registered.add(ref);
      if (before === limits.dataReferencesPerPackage && registered.size > before) errors.push(label + 'package exceeds 8 distinct live conditions/values.');
    }
    const text = object(layer.text) ? [layer.text.pt, layer.text.en, layer.text.es] : [layer.text];
    if (layer.type === 'text') for (const variant of text) {
      if (typeof variant !== 'string') continue;
      for (const match of variant.matchAll(/\{(x\.[^{}]*)\}/g)) check(match[1], label, false);
    }
  };
}
