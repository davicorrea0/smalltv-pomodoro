import { readFile, realpath, stat } from 'node:fs/promises';
import { relative, isAbsolute, sep } from 'node:path';
import { fileURLToPath } from 'node:url';
import { serveStdio } from '@modelcontextprotocol/server/stdio';
import { createPomoDeskServer, section } from './core.mjs';
import { previewPackage } from './preview.mjs';

const repo = new URL('../../', import.meta.url);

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

serveStdio(() => createPomoDeskServer({ readReference, previewPackage }));
