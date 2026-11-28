import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { readFile, writeFile, mkdir, stat, cp } from 'node:fs/promises';
import { dirname, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { randomUUID } from 'node:crypto';

const workspace = dirname(fileURLToPath(import.meta.url));
const root = resolve(workspace, '..');
const internal = resolve(workspace, 'internal');
await mkdir(internal, { recursive: true });
const browserPath = process.env.CYDOC_BROWSER || 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe';
assert(await stat(browserPath).catch(() => null), 'Set CYDOC_BROWSER to an installed Chromium executable');
const profile = resolve(internal, `browser-${randomUUID()}`);
const browser = spawn(browserPath, ['--headless=new', '--remote-debugging-port=0', `--user-data-dir=${profile}`, '--no-first-run', '--no-default-browser-check', '--disable-background-networking', '--disable-component-update', '--disable-sync', 'about:blank'], { windowsHide: true, stdio: 'ignore' });
browser.on('error', error => console.error(error));
const delay = ms => new Promise(done => setTimeout(done, ms));
async function until(probe, message) {
  const deadline = Date.now() + 15000;
  do { const value = await probe(); if (value) return value; await delay(60); } while (Date.now() < deadline);
  throw new Error(`Timed out: ${message}`);
}
let socket;
const pending = new Map();
const errors = [];
const requests = new Set();
const checks = [];
try {
  const port = await until(async () => (await readFile(resolve(profile, 'DevToolsActivePort'), 'utf8').catch(() => '')).split('\n')[0], 'headless browser startup');
  const targets = await (await fetch(`http://127.0.0.1:${port}/json/list`)).json();
  socket = new WebSocket(targets.find(target => target.type === 'page').webSocketDebuggerUrl);
  await new Promise((done, fail) => { socket.addEventListener('open', done, { once: true }); socket.addEventListener('error', fail, { once: true }); });
  socket.addEventListener('message', event => {
    const message = JSON.parse(event.data);
    if (message.id) {
      const request = pending.get(message.id);
      if (!request) return;
      pending.delete(message.id);
      message.error ? request.reject(new Error(JSON.stringify(message.error))) : request.resolve(message.result);
    } else if (message.method === 'Runtime.exceptionThrown') errors.push(message.params.exceptionDetails.exception?.description || message.params.exceptionDetails.text);
    else if (message.method === 'Network.requestWillBeSent') requests.add(message.params.request.url);
    else if (message.method === 'Network.loadingFailed' && message.params.errorText !== 'net::ERR_ABORTED') errors.push(message.params.errorText);
  });
  let serial = 0;
  function send(method, params = {}) {
    const id = ++serial;
    return new Promise((resolve, reject) => { pending.set(id, { resolve, reject }); socket.send(JSON.stringify({ id, method, params })); });
  }
  async function evaluate(expression) {
    const result = await send('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true });
    if (result.exceptionDetails) throw new Error(result.exceptionDetails.exception?.description || result.exceptionDetails.text);
    return result.result.value;
  }
  async function ready(expression) { return until(() => evaluate(expression), expression); }
  const click = selector => evaluate(`document.querySelector(${JSON.stringify(selector)}).click()`);
  async function key(key, code = key, modifiers = 0) {
    const virtual = key === 'Escape' ? 27 : key.toUpperCase().charCodeAt(0);
    await send('Input.dispatchKeyEvent', { type: 'keyDown', key, code, modifiers, windowsVirtualKeyCode: virtual, nativeVirtualKeyCode: virtual });
    await send('Input.dispatchKeyEvent', { type: 'keyUp', key, code, modifiers, windowsVirtualKeyCode: virtual, nativeVirtualKeyCode: virtual });
  }
  async function screenshot(name) {
    const result = await send('Page.captureScreenshot', { format: 'png', captureBeyondViewport: false });
    await writeFile(resolve(internal, name), Buffer.from(result.data, 'base64'));
  }
  await send('Page.enable');
  await send('Runtime.enable');
  await send('Network.enable');
  await send('Network.setBlockedURLs', { urls: ['http://*', 'https://*'] });
  await send('Emulation.setDeviceMetricsOverride', { width: 1440, height: 1000, deviceScaleFactor: 1, mobile: false });
  const manifest = JSON.parse(await readFile(resolve(root, 'Documentation/DocData/manifest.json'), 'utf8'));
  const base = pathToFileURL(resolve(root, 'Documentation/Documentation.html')).href;
  await send('Page.navigate', { url: base });
  await ready(`document.documentElement.lang === 'en' && !!document.querySelector('article.prose')`);
  checks.push('file URL bootstrap defaults to English, without a content server');
  async function route(locale, id, anchor) {
    const hash = `#/${locale}/${id}${anchor ? '/' + anchor : ''}`;
    await evaluate(`location.hash=${JSON.stringify(hash)}`);
    const title = manifest.pages.find(page => page.id === id && page.locale === locale).title;
    await ready(`document.documentElement.lang === ${JSON.stringify(locale)} && document.querySelector('#main-content h1')?.textContent === ${JSON.stringify(title)} && location.hash === ${JSON.stringify(hash)}`);
  }
  for (const page of manifest.pages) {
    await route(page.locale, page.id);
    assert(await evaluate(`!!document.querySelector('.side-nav [data-page=${JSON.stringify(page.id)}]')`), `Missing tree item ${page.id}`);
    assert(await evaluate(`document.querySelector('.page-breadcrumb')?.textContent.includes(${JSON.stringify(page.title)})`));
  }
  checks.push(`all ${manifest.pages.length} pages render with tree items and breadcrumbs`);
  await route('en', 'chat-lab', 'commands');
  await evaluate(`const select=document.querySelector('.locale-control select'); select.value='fr'; select.dispatchEvent(new Event('change',{bubbles:true}));`);
  await ready(`location.hash === '#/fr/chat-lab/commands' && document.documentElement.lang === 'fr'`);
  assert(await evaluate(`!!document.getElementById('commands')`));
  checks.push('language switch preserves page and explicit section anchor');
  await route('en', 'overview');
  await key('k', 'KeyK', 2);
  await ready(`document.querySelector('#documentation-search').open`);
  await evaluate(`const input=document.querySelector('.search-form input'); input.value='mutation'; input.dispatchEvent(new Event('input',{bubbles:true}));`);
  await ready(`document.querySelectorAll('#search-results a').length > 0`);
  assert(await evaluate(`!!document.querySelector('#search-results a[href*="permissions"]')`));
  await click('#search-results a[href*="permissions"]');
  await ready(`location.hash.includes('/permissions') && !document.querySelector('#documentation-search').open`);
  checks.push('Ctrl+K search finds permission content and opens its local result');
  await route('fr', 'overview');
  await click('.diagram-expand');
  await ready(`document.querySelector('.diagram-dialog').open && !!document.querySelector('.diagram-dialog svg')`);
  await screenshot('reader-diagram-expanded.png');
  await key('Escape');
  await ready(`!document.querySelector('.diagram-dialog').open && document.activeElement.classList.contains('diagram-expand')`);
  checks.push('diagram enlargement, Escape and focus restoration');
  await screenshot('reader-fr-desktop.png');
  for (const locale of ['en', 'fr']) {
    await route(locale, 'quickstart', 'demo');
    await evaluate(`document.querySelector('[data-cydoc-id="chat-overview"]').scrollIntoView({block:'center'})`);
    await ready(`document.querySelector('.cy-image .image-layer img')?.naturalWidth > 0`);
    await click('.cy-image [data-action="expand"]');
    await ready(`!!document.querySelector('.cy-image.media-expanded')`);
    await key('Escape');
    await ready(`!document.querySelector('.media-expanded')`);
    await route(locale, 'chat-lab');
    for (const id of ['provider-settings', 'automatic-connection', 'connection-journal']) {
      const host = `[data-cydoc-id="${id}"]`;
      await evaluate(`document.querySelector(${JSON.stringify(host)}).scrollIntoView({block:'center'})`);
      await ready(`document.querySelector(${JSON.stringify(host + ' .image-layer img')})?.naturalWidth > 0`);
    }
    await route(locale, 'blueprint-tutorial', 'graph');
    await evaluate(`document.querySelector('[data-cydoc-id="blueprint-workflow"]').scrollIntoView({block:'center'})`);
    await ready(`document.querySelectorAll('.cy-graph .graph-node').length === 3`);
    await click('.graph-text-view summary');
    assert.equal(await evaluate(`document.querySelectorAll('.graph-node-list > li').length`), 3);
    assert(await evaluate(`!!document.querySelector('.graph-node-list a[href*="permissions"]')`));
    await click('[data-locate-node="edit"]');
    assert(await evaluate(`document.querySelector('[data-node="edit"]').getAttribute('aria-pressed') === 'true'`));
    await click('[data-graph="explore"]');
    assert(await evaluate(`document.querySelector('.cy-graph').classList.contains('is-exploring')`));
    await key('Escape');
    assert(await evaluate(`!document.querySelector('.cy-graph').classList.contains('is-exploring')`));
    await click('.graph-text-view summary');
  }
  checks.push('all eight English/French local images decode; enlargement and graph text, links, selection and exploration work');
  await click('.cy-graph [data-action="expand"]');
  await ready(`!!document.querySelector('.cy-graph.media-expanded')`);
  await click('[data-graph="fit"]');
  await ready(`(() => { const stage=document.querySelector('.cy-graph .media-stage').getBoundingClientRect(); return [...document.querySelectorAll('.graph-node')].every(node=>{const r=node.getBoundingClientRect(); return r.left >= stage.left && r.right <= stage.right && r.top >= stage.top && r.bottom <= stage.bottom;}); })()`);
  await screenshot('reader-graph-desktop.png');
  await key('Escape');
  await route('en', 'overview');
  await click('[data-set-theme="light"]');
  assert.equal(await evaluate(`document.querySelector('.cydoc-viewer').dataset.theme`), 'light');
  await screenshot('reader-en-light.png');
  await click('[data-set-theme="dark"]');
  checks.push('light and dark themes switch using the stock reader controls');
  await send('Emulation.setDeviceMetricsOverride', { width: 390, height: 844, deviceScaleFactor: 1, mobile: true });
  await send('Emulation.setTouchEmulationEnabled', { enabled: true });
  for (const locale of ['en', 'fr']) for (const id of ['overview', 'permissions', 'blueprint-tutorial', 'integration']) {
    await route(locale, id);
    assert(await evaluate(`document.documentElement.scrollWidth <= innerWidth + 1`), `Horizontal page overflow: ${locale}/${id}`);
  }
  await route('fr', 'overview');
  await click('[data-menu]');
  assert.equal(await evaluate(`document.querySelector('[data-menu]').getAttribute('aria-expanded')`), 'true');
  await click('[data-menu]');
  await screenshot('reader-fr-narrow.png');
  await route('en', 'blueprint-tutorial', 'graph');
  await evaluate(`document.querySelector('[data-cydoc-id="blueprint-workflow"]').scrollIntoView({block:'center'})`);
  await ready(`document.querySelectorAll('.cy-graph .graph-node').length === 3`);
  await click('.cy-graph [data-action="expand"]');
  await ready(`!!document.querySelector('.cy-graph.media-expanded')`);
  await click('[data-graph="fit"]');
  await screenshot('reader-graph-narrow.png');
  await key('Escape');
  checks.push('390px touch emulation: menu and overview, permissions, graph and C++ page widths in both languages');
  // Exercise percent-encoded paths rather than merely inspecting a constructed URL.
  const encodedRoot = resolve(internal, 'Aide été #100%');
  await cp(resolve(root, 'Documentation'), encodedRoot, { recursive: true });
  const encodedUrl = pathToFileURL(resolve(encodedRoot, 'Documentation.html')).href + '#/fr/chat-lab/commands';
  await send('Page.navigate', { url: encodedUrl });
  await ready(`document.documentElement.lang === 'fr' && !!document.getElementById('commands')`);
  checks.push('file URL works from a path containing spaces, accents, # and %');
  assert(![...requests].some(url => /^https?:/.test(url)), 'Reader attempted a network request');
  assert.deepEqual(errors, [], 'Browser runtime or local resource failures');
  const report = { browser: browserPath, checks, requestedFiles: requests.size, externalRequests: 0, errors, limitations: ['No Unreal Editor Help/F1 click was performed.', 'Headless Windows Chromium checks do not validate native Linux integration or physical touch devices.'] };
  await writeFile(resolve(internal, 'reader-report.json'), JSON.stringify(report, null, 2));
  console.log(`Passed ${checks.length} reader checks through file://; ${requests.size} local resources; no external requests.`);
} finally {
  if (socket?.readyState === WebSocket.OPEN) {
    socket.send(JSON.stringify({ id: 999999, method: 'Browser.close' }));
    await delay(500);
  }
  socket?.close();
  browser.kill();
}
