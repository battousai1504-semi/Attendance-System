// Drives headless Chrome over its DevTools protocol, with no dependencies.
import { spawn } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

const CANDIDATES = [process.env.CHROME, '/usr/bin/google-chrome', '/usr/bin/chromium',
  '/usr/bin/chromium-browser'];

// Teachers' phones can be old: iPhones that stop at iOS 12 have none of these.
const OLD_PHONE = `delete Element.prototype.replaceChildren; delete Document.prototype.replaceChildren;
  delete AbortSignal.timeout; delete AbortSignal.any; delete window.structuredClone;
  delete Array.prototype.at; delete String.prototype.at; delete String.prototype.replaceAll;
  delete Array.prototype.findLast; delete Object.hasOwn; delete Promise.any; delete Promise.allSettled;
  delete String.prototype.matchAll; delete window.ResizeObserver;`;

export async function openPhone(url) {
  const chrome = CANDIDATES.find((file) => file && fs.existsSync(file));
  if (!chrome) return null;
  const profile = fs.mkdtempSync(path.join(os.tmpdir(), 'setup-page-'));
  const process_ = spawn(chrome, ['--headless=new', '--no-sandbox', '--disable-gpu',
    '--remote-debugging-port=0', `--user-data-dir=${profile}`, 'about:blank'], { stdio: 'ignore' });
  const portFile = path.join(profile, 'DevToolsActivePort');
  for (let i = 0; i < 100 && !fs.existsSync(portFile); i++) await sleep(100);
  const port = fs.readFileSync(portFile, 'utf8').split('\n')[0];
  const target = await (await fetch(`http://127.0.0.1:${port}/json/new?about:blank`, { method: 'PUT' })).json();
  const socket = new WebSocket(target.webSocketDebuggerUrl);
  await new Promise((resolve) => { socket.onopen = resolve; });
  const waiting = new Map();
  const errors = [];
  let next = 1;
  socket.onmessage = (event) => {
    const message = JSON.parse(event.data);
    if (message.method === 'Runtime.exceptionThrown') errors.push(message.params.exceptionDetails);
    if (waiting.has(message.id)) { waiting.get(message.id)(message); waiting.delete(message.id); }
  };
  const send = (method, params = {}) => new Promise((resolve) => {
    waiting.set(next, resolve);
    socket.send(JSON.stringify({ id: next++, method, params }));
  });
  await send('Runtime.enable');
  await send('Page.enable');
  await send('Emulation.setDeviceMetricsOverride', { width: 390, height: 780, deviceScaleFactor: 2, mobile: true });
  await send('Page.addScriptToEvaluateOnNewDocument', { source: OLD_PHONE });
  await send('Page.navigate', { url });

  const run = async (expression) => {
    const answer = await send('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true });
    if (answer.result.exceptionDetails) throw new Error(JSON.stringify(answer.result.exceptionDetails));
    return answer.result.result.value;
  };
  const text = () => run(`[...document.querySelectorAll('main,#lost,#ask')]
    .filter((part) => !part.hidden).map((part) => part.innerText).join('\\n')`);
  const phone = {
    errors, run, text,
    async see(wanted, timeout = 8000) {
      for (const end = Date.now() + timeout; Date.now() < end;) {
        if ((await text().catch(() => '')).includes(wanted)) return;
        await sleep(80);
      }
      throw new Error(`Never saw "${wanted}". Page shows:\n${await text()}`);
    },
    async tap(label) {
      const tapped = await run(`(() => {
        const button = [...document.querySelectorAll('button,summary')].find((b) =>
          b.offsetParent && !b.disabled && b.innerText.includes(${JSON.stringify(label)}));
        if (button) button.click();
        return !!button;
      })()`);
      if (!tapped) throw new Error(`No button "${label}". Page shows:\n${await text()}`);
    },
    type: (id, value) => run(`document.getElementById('${id}').value = ${JSON.stringify(value)}`),
    async photo(file) {
      const shot = await send('Page.captureScreenshot', { format: 'png' });
      fs.writeFileSync(file, Buffer.from(shot.result.data, 'base64'));
    },
    async close() {
      socket.close();
      const gone = new Promise((resolve) => { process_.on('exit', resolve); });
      process_.kill();
      await gone;
      // Chrome's helpers outlive it for a moment and still write here; rmSync's
      // own retries do not cover files that appear in a folder being emptied.
      for (let tries = 0; ; tries++) {
        try { fs.rmSync(profile, { recursive: true, force: true }); return; } catch (error) {
          if (tries === 50) throw error;
          await sleep(100);
        }
      }
    },
  };
  return phone;
}

export const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
