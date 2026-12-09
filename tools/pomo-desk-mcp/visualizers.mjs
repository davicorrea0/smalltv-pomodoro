import * as z from 'zod/v4';
import { validateFace } from './validate-face.mjs';

export const visualizerCatalog = {
  display: '240×240',
  templates: {
    clock: 'Large, unobstructed clock face; no external data.',
    metric: 'One numeric value and an optional unit (e.g. room temperature or wattage).',
    gauge: 'One nonnegative number and a horizontal gauge (e.g. percentage or energy).',
    status: 'One text status (e.g. READY, OFF or WASHING).'
  },
  palettes: ['mint', 'warm', 'violet'],
  liveData: 'Miniapps use format 2 (firmware 1.26.2+) and one field from /api/apps/data. The starter layout has no firmware fallback for missing data; the SVG uses -- as a placeholder.',
  preview: 'SVG layout mockup only; on-device fonts, rendering and tint differ.'
};
const copy = z.string().regex(/^[A-Za-z0-9 .%+_/-]+$/);
export const designInput = z.strictObject({
  template: z.enum(['clock', 'metric', 'gauge', 'status']),
  id: z.string().regex(/^[a-z0-9_-]{1,23}$/).describe('Unique ID; choose a new one to avoid replacing an existing face.'),
  title: copy.max(14).describe('Short on-screen label, at most 14 plain ASCII characters.'),
  author: z.string().regex(/^[A-Za-z0-9 ._@-]{1,23}$/).optional().describe('Creator credit; leave out if unknown.'),
  palette: z.enum(['mint', 'warm', 'violet']).default('mint'),
  field: z.string().regex(/^[a-z0-9_]{1,8}$/).optional().describe('Required for miniapps. A unique, prefixed signal name (e.g. rm_temp).'),
  unit: copy.max(6).optional().describe('Optional unit for metric and gauge (e.g. C, W, %).'),
  max: z.number().int().min(1).max(9999).optional().describe('Gauge maximum; defaults to 100.'),
  sample: z.union([z.number().int(), copy.max(15)]).optional().describe('Optional mock data for preview only; never sent. Metric and gauge accept up to four characters of integer data.')
});
const palette = {
  mint: { bg: '#102B28', panel: '#18453D', fg: '#ECFFF3', soft: '#C2E6D4', accent: '#80E9B2', track: '#29594C' },
  warm: { bg: '#301D17', panel: '#583127', fg: '#FFF4DA', soft: '#F3D7AF', accent: '#FFB66F', track: '#704536' },
  violet: { bg: '#241D3C', panel: '#40305F', fg: '#FFF0FF', soft: '#E7D5F6', accent: '#E5A5FF', track: '#655186' }
};
const esc = x => String(x).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&apos;' })[c]);
const rect = (x, y, w, h, r, color) => ({ type: 'rect', x, y, w, h, r, color });
const label = (x, y, text, font, size, color) => ({ type: 'text', x, y, text, font, size, align: 'center', color });

function preview({ bg, layers }, example, max) {
  const svg = layers.map(layer => {
    if (layer.type === 'rect') return '<rect x="' + layer.x + '" y="' + layer.y + '" width="' + layer.w +
      '" height="' + layer.h + '" rx="' + layer.r + '" fill="' + layer.color + '"/>';
    if (layer.type === 'bar') {
      const width = example === '--' ? 0 : Math.max(0, Math.min(1, Number(example) / max)) * layer.w;
      return '<rect x="' + layer.x + '" y="' + layer.y + '" width="' + layer.w + '" height="' + layer.h +
        '" rx="6" fill="' + layer.track + '"/><rect x="' + layer.x + '" y="' + layer.y + '" width="' +
        width + '" height="' + layer.h + '" rx="' + Math.min(width / 2, 6) + '" fill="' + layer.color + '"/>';
    }
    const size = layer.font === 'pixel' ? layer.size * 8 : layer.size;
    const value = layer.text === '{HH}:{MM}' ? '12:34' : layer.text.startsWith('{x.') ? example : layer.text;
    return '<text x="' + layer.x + '" y="' + (layer.y + size * 0.8) + '" text-anchor="middle" font-family="monospace" font-size="' +
      size + '" fill="' + layer.color + '">' + esc(value) + '</text>';
  }).join('');
  return '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 240 240" width="240" height="240" role="img" aria-label="Approximate visualizer preview"><rect width="240" height="240" fill="' +
    bg + '"/>' + svg + '</svg>';
}

export function createVisualizer({ template, id, title, author, palette: color, field, unit, max, sample }) {
  const live = template !== 'clock';
  if (live !== Boolean(field)) return { error: live ? 'A live miniapp needs a field name.' : 'A clock does not take a field.' };
  if (max !== undefined && template !== 'gauge') return { error: 'max only applies to the gauge template.' };
  if (unit && !['metric', 'gauge'].includes(template)) return { error: 'unit only applies to metric and gauge templates.' };
  if (sample !== undefined && !live) return { error: 'A clock uses a fixed preview time, not a sample value.' };
  const example = String(sample ?? '--');
  if (sample !== undefined && template === 'status' && (typeof sample !== 'string' || !sample.trim())) {
    return { error: 'Use a short text status for the preview.' };
  }
  if (sample !== undefined && template !== 'status' && (!/^-?[0-9]+$/.test(example) || example.length > 4 || (template === 'gauge' && Number(example) < 0))) {
    return { error: 'Use an integer of at most four characters for a metric or gauge sample. Gauges require a nonnegative value.' };
  }
  const ceiling = max ?? 100;
  const p = palette[color];
  const layers = [
    rect(12, 12, 216, 216, 18, p.panel),
    label(120, live ? 50 : 43, title, 'pixel', 2, p.soft)
  ];
  if (!live) {
    layers.push(label(120, 88, '{HH}:{MM}', 'bebas', 74, p.fg));
  } else {
    layers.push(
      label(182, 25, '{HH}:{MM}', 'pixel', 2, p.soft),
      label(120, template === 'status' ? 110 : 85, '{x.' + field + '}', template === 'status' ? 'pixel' : 'bebas',
        template === 'status' ? 2 : 66, p.fg)
    );
    if (template === 'gauge') {
      layers.push({ type: 'bar', x: 34, y: 172, w: 172, h: 16, r: 6, value: 'x.' + field, max: ceiling, color: p.accent, track: p.track });
    }
    if (unit) layers.push(label(120, template === 'gauge' ? 195 : 172, unit, 'pixel', 2, p.soft));
  }
  const face = {
    format: live ? 2 : 1, id, name: title, ...(author ? { author } : {}), bg: p.bg, layers
  };
  const packageJson = JSON.stringify(face, null, 2) + '\n';
  const check = validateFace(packageJson);
  if (!check.valid) return { error: 'Generated layout failed preflight.', errors: check.errors };
  return {
    filename: id + '.json',
    packageJson,
    kind: live ? 'miniapp' : 'clock_face',
    ...(live ? {
      data: { field, endpoint: 'POST /api/apps/data', exampleBody: { ttl: 120, values: { [field]: sample ?? (template === 'status' ? 'READY' : 42) } },
        source: 'Home Assistant or a local script; see get_guidelines(home_assistant).',
        valueLimits: template === 'status' ? 'Up to 15 ASCII characters.' : (template === 'gauge' ? 'Use a nonnegative integer in up to four digits.' : 'Use an integer in up to four characters (including a minus sign).'),
        empty: 'In this starter package the firmware leaves the value blank if the field is missing or expired. Add an explicit missing state before publishing. The SVG alone uses --.' },
    } : {}),
    previewSvg: preview(face, example, ceiling),
    previewNote: 'Approximate SVG layout at 12:34, not the firmware simulator or pixel parity.',
    install: live ? 'Miniapps → Install miniapp from a file' : 'Clock → More faces → Install from a file',
    validation: 'Basic JSON/format checks passed. Preview on the simulator and verify on hardware.'
  };
}
