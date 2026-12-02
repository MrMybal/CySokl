import { copyFile, mkdir, readFile, writeFile } from 'node:fs/promises';

const root = new URL('./', import.meta.url);
const output = new URL('../Documentation/DocData/', root);
const cydoc = JSON.parse(await readFile(new URL('node_modules/cydoc/package.json', root), 'utf8'));
if (cydoc.version !== '0.2.0') throw new Error('This manual requires CyDoc 0.2.0');
await mkdir(new URL('licenses/', output), { recursive: true });
for (const [source, target] of [
  ['cydoc/LICENSE', 'CyDoc.txt'],
  ['marked/LICENSE.md', 'marked.txt'],
  ['prismjs/LICENSE', 'PrismJS.txt'],
  ['esbuild/LICENSE.md', 'esbuild.txt']
]) {
  await copyFile(new URL(`node_modules/${source}`, root), new URL(`licenses/${target}`, output));
}
await copyFile(new URL('../LICENSE', root), new URL('licenses/CySokl.txt', output));
await copyFile(new URL('notices/CyInsightLib.txt', root), new URL('licenses/CyInsightLib.txt', output));
await writeFile(new URL('generator.json', output), JSON.stringify({
  name: 'CyDoc', version: cydoc.version,
  source: 'https://github.com/MrMybal/CyDoc/tree/v0.2.0',
  commit: 'dd4e7dd2e0372871ae4540d6fb4d4508b0be5924'
}, null, 2) + '\n');
