import assert from 'node:assert/strict';
import { readFile, writeFile, mkdir, cp, copyFile, rm, stat, realpath } from 'node:fs/promises';
import { dirname, resolve, relative, isAbsolute } from 'node:path';
import { fileURLToPath } from 'node:url';
import { randomUUID } from 'node:crypto';
import { spawnSync } from 'node:child_process';

const workspace = dirname(fileURLToPath(import.meta.url));
const root = resolve(workspace, '..');
const args = process.argv.slice(2);
assert(args.every(arg => ['--check', '--stage'].includes(arg)), 'Usage: node build.mjs [--check] [--stage]');
const config = JSON.parse(await readFile(resolve(workspace, 'cydoc.config.json'), 'utf8'));
const descriptor = JSON.parse(await readFile(resolve(root, 'Plugins/CyUEMCPSDK/CyUEMCPSDK.uplugin'), 'utf8'));
assert.equal(config.version, descriptor.VersionName, 'Manual and plugin versions differ');
const pkg = resolve(workspace, 'node_modules/cydoc');
assert.equal(JSON.parse(await readFile(resolve(pkg, 'package.json'), 'utf8')).version, '0.2.0');
const { createDocumentation, hasAnchor } = await import('./node_modules/cydoc/dist/index.js');
await mkdir(resolve(workspace, 'internal'), { recursive: true });
const exportId = randomUUID();
const temporaryConfig = resolve(workspace, `.export-${exportId}.json`);
const fresh = resolve(workspace, 'internal', `export-${exportId}`);
const output = resolve(root, 'Documentation');
try {
  await writeFile(temporaryConfig, JSON.stringify({ ...config, out: relative(workspace, fresh) }));
  const result = spawnSync(process.execPath, [resolve(pkg, 'tools/cli.mjs'), args.includes('--check') ? 'check' : 'build', temporaryConfig], { cwd: workspace, stdio: 'inherit', windowsHide: true });
  if (result.error) throw result.error;
  assert.equal(result.status, 0, 'CyDoc generation failed');
  const manifest = JSON.parse(await readFile(resolve(fresh, 'DocData/manifest.json'), 'utf8'));
  const docs = createDocumentation(manifest);
  assert.deepEqual(docs.availableLocales().map(locale => locale.code), ['en', 'fr']);
  const english = docs.pages('en');
  for (const page of english) {
    const french = manifest.pages.find(other => other.id === page.id && other.locale === 'fr');
    assert(french?.text.trim(), `Missing French page: ${page.id}`);
    assert.deepEqual(french.headings.map(h => h.id), page.headings.map(h => h.id), `Section parity: ${page.id}`);
    const mediaIds = item => [...item.html.matchAll(/data-cydoc-id="([^"]+)"/g)].map(match => match[1]);
    assert.deepEqual(mediaIds(french), mediaIds(page), `Media ID parity: ${page.id}`);
    for (const key of ['parent', 'previous', 'next']) assert.equal(french[key], page[key], `${key} parity: ${page.id}`);
    assert.notEqual(page.kind, 'source', 'Source listings must not be distributed');
  }
  const baseline = JSON.parse(await readFile(resolve(workspace, 'legacy-routes.json'), 'utf8'));
  let addresses = 0;
  for (const contract of baseline) {
    const page = manifest.pages.find(page => page.id === contract.id && page.locale === contract.locale);
    assert(page, `Lost legacy page: ${contract.locale}/${contract.id}`);
    for (const anchor of contract.anchors) {
      assert(hasAnchor(page, anchor), `Lost legacy anchor: ${contract.locale}/${contract.id}/${anchor}`);
      addresses++;
    }
    for (const id of contract.media) assert(page.html.includes(`data-cydoc-id="${id}"`), `Lost media ID: ${id}`);
  }
  await copyFile(resolve(workspace, 'reader.html'), resolve(fresh, 'Documentation.html'));
  await copyFile(resolve(workspace, 'DocAI.md'), resolve(fresh, 'DocAI.md'));
  await copyFile(resolve(workspace, 'AgentGuide.md'), resolve(fresh, 'AgentGuide.md'));
  await copyFile(resolve(root, 'Docs/SDK080.md'), resolve(fresh, 'AgentReference.md'));
  await copyFile(resolve(pkg, 'LICENSE'), resolve(fresh, 'DocData/CyDoc-MIT.txt'));
  await copyFile(resolve(root, 'LICENSE'), resolve(fresh, 'DocData/CyUEMCPSDK-MIT.txt'));
  await copyFile(resolve(root, 'Plugins/CyUEMCPSDK/LICENCES/CyMCPSDK-MIT.txt'), resolve(fresh, 'DocData/CyMCPSDK-MIT.txt'));
  await cp(resolve(workspace, 'licenses'), resolve(fresh, 'DocData/notices'), { recursive: true });
  await writeFile(resolve(fresh, 'DocData/NOTICE.txt'), 'CyUEMCPSDK manual: Copyright (c) 2026 Cyberalien, MIT.\nCyDoc 0.2.0 reader: MIT, revision 9837f815cdaa67e3206f68e15d04f4700f040dbf.\nSDK documentation and screenshots adapted from CyMCPSDK 0.8.0 (MIT).\nSee the three MIT texts and notices/ in this directory. Node.js and generation tools are not reader requirements.\n');
  // Only replace known generated entries. Never delete unrelated application files.
  async function installExport(destination) {
    await mkdir(destination, { recursive: true });
    const data = resolve(destination, 'DocData');
    if (await stat(data).catch(() => null)) {
      const previous = JSON.parse(await readFile(resolve(data, 'manifest.json'), 'utf8'));
      assert(['CyUEMCPSDK', 'CyMCPSDK'].includes(previous.name), 'Refusing to replace unrelated documentation');
      const actual = await realpath(data);
      const delta = relative(await realpath(root), actual);
      assert(delta && !delta.startsWith('..') && !isAbsolute(delta), 'Unsafe generated data path');
      assert.equal(actual.toLowerCase(), data.toLowerCase(), 'Refusing a redirected documentation path');
      await rm(data, { recursive: true });
    }
    await cp(fresh, destination, { recursive: true });
  }
  await installExport(output);
  if (args.includes('--stage')) for (const [platform, library] of [['Win64', 'CyUEModel.dll'], ['Linux', 'libCyUEModel.so']]) {
    const native = resolve(root, 'Plugins/CyUEMCPSDK/Source/ThirdParty/CyMCPSDK', platform);
    if (await stat(resolve(native, library)).catch(() => null)) await installExport(resolve(native, 'Documentation'));
  }
  await writeFile(resolve(workspace, 'internal/build-report.json'), JSON.stringify({ pages: english.length, locales: ['en', 'fr'], legacyPages: baseline.length, legacyAnchors: addresses, modules: config.modules }, null, 2));
  console.log(`Verified ${english.length} pages in each language and ${addresses} legacy anchors. Export: ${output}`);
} finally {
  await rm(temporaryConfig, { force: true });
  const delta = relative(resolve(workspace, 'internal'), fresh);
  assert(delta && !delta.startsWith('..') && !isAbsolute(delta), 'Unsafe temporary export path');
  await rm(fresh, { recursive: true, force: true });
}
