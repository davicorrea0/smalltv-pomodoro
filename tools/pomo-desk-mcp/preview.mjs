// Previews with the firmware's own parser and renderer: sim/previa_miniapp, built by sim/build.sh.
// Nothing is drawn in JavaScript and no file is read or written, the frames travel over stdin/stdout.
import { spawn } from 'node:child_process';
import { existsSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { createPreviewPackage, decodeFrames } from './preview-core.mjs';

const renderer = fileURLToPath(new URL('../../sim/out/previa_miniapp' + (process.platform === 'win32' ? '.exe' : ''), import.meta.url));
const rendererMissing = 'The preview needs the firmware renderer. At the repository root run "sh sim/build.sh" (see docs/TECHNICAL.md#building), then "git checkout -- faces/ docs/ smalltv-pomodoro/web.h".';

function runNative(request) {
  return new Promise(resolve => {
    const child = spawn(renderer, ['-'], { timeout: 10000, windowsHide: true });
    const out = [];
    let err = '';
    child.stdout.on('data', chunk => out.push(chunk));
    child.stderr.on('data', chunk => { err += chunk; });
    child.stdin.on('error', () => {});
    child.on('error', error => resolve({ code: -1, err: error.message }));
    child.on('close', code => resolve({ code, err, frames: decodeFrames(Buffer.concat(out)) }));
    child.stdin.end(JSON.stringify(request));
  });
}

export const previewPackage = createPreviewPackage(runNative, {
  isAvailable: () => existsSync(renderer),
  missingMessage: rendererMissing,
  rendererLabel: 'firmware parser and renderer (sim/previa_miniapp), 1×, 240×240 per frame',
  rebuildHint: 'If sim/out is old, run "sh sim/build.sh" again.'
});
