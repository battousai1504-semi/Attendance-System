// Styles and syntax that iPhones stopping at iOS 12 do not know. Missing
// functions are checked in the browser tests (openPhone removes them).
import assert from 'node:assert/strict';
import fs from 'node:fs';
import { test } from 'node:test';

const root = new URL('../../', import.meta.url);
for (const file of ['web/teacher/style.css', 'web/teacher/app.js', 'firmware/components/portal/www/setup.html']) {
  test(`${file} works on old phones`, () => {
    const text = fs.readFileSync(new URL(file, root), 'utf8');
    for (const [what, pattern] of [['inset', /[;{\s]inset\s*:/], ['gap', /[;{\s](row-|column-)?gap\s*:/],
      ['margin-inline', /-(inline|block)\s*:/], ['?.', /\w\?\.[\w([]/], ['??', /\?\?/], [':is', /:(is|where|has)\(/]]) {
      assert.doesNotMatch(text, pattern, what);
    }
  });
}
