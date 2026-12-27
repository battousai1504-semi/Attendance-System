// Joins backend/src/*.js into the one Code.gs that is pasted into Google.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));

export function build(out = path.join(here, '../build/backend')) {
  fs.mkdirSync(out, { recursive: true });
  const files = fs.readdirSync(path.join(here, 'src')).filter((name) => name.endsWith('.js')).sort();
  const code = files.map((name) =>
    `// ---- ${name} ----\n${fs.readFileSync(path.join(here, 'src', name), 'utf8').trim()}\n`);
  const target = path.join(out, 'Code.gs');
  // Written aside and renamed: tests running side by side read this file.
  fs.writeFileSync(`${target}.${process.pid}`,
    `// Built from backend/src by backend/build.mjs. Change the sources, not this file.\n\n${code.join('\n')}`);
  fs.renameSync(`${target}.${process.pid}`, target);
  for (const [from, to] of [['pages/admin.html', 'Dashboard.html'], ['appsscript.json', 'appsscript.json']]) {
    if (fs.existsSync(path.join(here, from))) fs.copyFileSync(path.join(here, from), path.join(out, to));
  }
  return out;
}

if (process.argv[1] === fileURLToPath(import.meta.url)) console.log(`Built ${build()}`);
