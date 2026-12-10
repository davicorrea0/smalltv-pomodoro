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
  liveData: 'Miniapps use format 2 (firmware 1.26.2+) and one field from /api/apps/data. The starter layouts show -- and a NO DATA notice while the field is missing or expired, and keep a real 0.',
  preview: 'PNG drawn by the firmware renderer (preview_package); night tint and backlight are not simulated.'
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
const rect = (x, y, w, h, r, color) => ({ type: 'rect', x, y, w, h, r, color });
const label = (x, y, text, font, size, color) => ({ type: 'text', x, y, text, font, size, align: 'center', color });
const noData = { pt: 'SEM DADOS', en: 'NO DATA', es: 'SIN DATOS' };

// "!x.f" is also true for a real zero, so a patch of panel color hides the notice again when the value is "0".
// This depends on that color and on the order: notice, then patch. Change either and a real 0 reads as no data.
const missing = (field, y, p) => [
  { ...label(120, y, noData, 'pixel', 2, p.soft), when: '!x.' + field },
  { ...rect(60, y, 120, 16, 0, p.panel), when: 'x.' + field + '=0' }
];

export function createVisualizer({ template, id, title, author, palette: color, field, unit, max, sample }) {
  const live = template !== 'clock';
  if (live !== Boolean(field)) return { error: live ? 'A live miniapp needs a field name.' : 'A clock does not take a field.' };
  if (max !== undefined && template !== 'gauge') return { error: 'max only applies to the gauge template.' };
  if (unit && !['metric', 'gauge'].includes(template)) return { error: 'unit only applies to metric and gauge templates.' };
  if (sample !== undefined && !live) return { error: 'A clock uses a fixed preview time, not a sample value.' };
  const example = String(sample ?? '');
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
    // Smooth digits paint a box in their bg color: it has to be the panel, not the page.
    layers.push({ ...label(120, 88, '{HH}:{MM}', 'bebas', 74, p.fg), bg: p.panel });
  } else {
    layers.push(label(182, 25, '{HH}:{MM}', 'pixel', 2, p.soft));
    // The pixel font draws "--", minus signs and decimals; the smooth digit fonts drop them.
    if (template === 'status') {
      layers.push(label(120, 110, '{x.' + field + '}', 'pixel', 2, p.fg), ...missing(field, 140, p));
    } else {
      layers.push(...missing(field, 148, p), label(120, 85, '{x.' + field + '}', 'pixel', 8, p.fg));
    }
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
        empty: 'While the field is missing or expired the screen shows -- and NO DATA; a real 0 stays 0.' },
    } : {}),
    install: live ? 'Miniapps → Install miniapp from a file' : 'Clock → More faces → Install from a file',
    validation: 'Basic JSON/format checks passed. Look at the preview and verify on hardware.'
  };
}
