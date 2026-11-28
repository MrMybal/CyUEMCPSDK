import assert from 'node:assert/strict';
import { readFile, stat } from 'node:fs/promises';
import { resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { createDocumentation, hasAnchor, parseLink } from './node_modules/cydoc/dist/index.js';
import { Lexer, walkTokens } from 'marked';

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const docs = createDocumentation(JSON.parse(await readFile(resolve(root, 'Documentation/DocData/manifest.json'), 'utf8')));
const files = ['README.md', 'README.fr.md', 'Docs/SDKWorkspace.md', 'Docs/NativeEditorModule.md', 'Docs/Licensing.md', 'Docs/SDK070.md', 'Docs/AssistantUI.md', 'Docs/AssistantRuntime.md', 'Docs/Providers.md', 'Docs/Integration.md', 'Docs/ConnectorConventions.md'];
let checked = 0;
for (const name of files) {
  const path = resolve(root, name);
  const text = await readFile(path, 'utf8');
  const targets = [];
  walkTokens(Lexer.lex(text), token => { if (token.type === 'link' || token.type === 'image') targets.push(token.href); });
  for (const target of targets) {
    if (/^[a-z]+:/i.test(target)) continue;
    const hashIndex = target.indexOf('#');
    const file = hashIndex < 0 ? target : target.slice(0, hashIndex);
    const hash = hashIndex < 0 ? '' : target.slice(hashIndex);
    if (file) assert(await stat(resolve(dirname(path), file)).catch(() => null), `Missing link in ${name}: ${target}`);
    if (hash.startsWith('#/')) {
      const route = parseLink(hash, 'en', 'overview');
      const page = docs.resolve(route.pageId, route.locale)?.page;
      assert(page && page.locale === route.locale, `Missing manual page in ${name}: ${target}`);
      if (route.anchor) assert(hasAnchor(page, route.anchor), `Missing section in ${name}: ${target}`);
    }
    checked++;
  }
}
console.log(`Verified ${checked} local links in ${files.length} README/help guides.`);
