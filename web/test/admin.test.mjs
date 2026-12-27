// The installer's page in a real browser. Google's google.script.run is
// replaced by requests to this test, which call the real built server.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import http from 'node:http';
import path from 'node:path';
import { test } from 'node:test';
import { fileURLToPath } from 'node:url';
import { classroom } from '../../backend/test/google.mjs';
import { openPhone, sleep } from '../../firmware/test/page/browser.mjs';

const root = path.join(path.dirname(fileURLToPath(import.meta.url)), '../..');
const shim = `<script>
const runner = (ok, bad) => new Proxy({}, { get: (_, name) =>
  name === 'withSuccessHandler' ? (f) => runner(f, bad) : name === 'withFailureHandler' ? (f) => runner(ok, f) :
  (...args) => fetch('/run', { method: 'POST', body: JSON.stringify([name, args]) }).then((r) => r.json())
    .then((a) => (a.error ? bad(new Error(a.error)) : ok(a.value))) });
window.google = { script: { run: runner(() => {}, () => {}) } };
window.confirm = () => true;
</script>`;

test('login, link, settings, sessions, CSV', async () => {
  const server = classroom({ now: '2026-12-28T06:00:00' });
  server.job();
  server.heartbeat(0);
  Object.assign(server.state.properties, { BOOTSTRAP_TEACHER_USERNAME: 'quantri', BOOTSTRAP_TEACHER_PASSWORD: 'test-only-password' });
  server.call('provisionDashboardAccountFromProperties');
  const site = http.createServer((request, response) => {
    if (request.method !== 'POST') {
      response.setHeader('content-type', 'text/html');
      response.end(fs.readFileSync(path.join(root, 'backend/pages/admin.html'), 'utf8').replace('<head>', `<head>${shim}`));
      return;
    }
    let body = '';
    request.on('data', (part) => { body += part; });
    request.on('end', () => {
      const [name, args] = JSON.parse(body);
      let answer;
      try { answer = { value: server.call(name, ...args) }; } catch (error) { answer = { error: error.message }; }
      response.end(JSON.stringify(answer));
    });
  });
  await new Promise((resolve) => { site.listen(0, '127.0.0.1', resolve); });
  const phone = await openPhone(`http://127.0.0.1:${site.address().port}/`);
  try {
    await phone.see('Đăng nhập');
    await phone.type('user', 'quantri');
    await phone.type('password', 'sai-mat-khau');
    await phone.tap('Đăng nhập');
    await phone.see('Sai tên hoặc mật khẩu');
    await phone.type('password', 'test-only-password');
    await phone.tap('Đăng nhập');
    await phone.see('robot-01');
    await phone.see('Đang kết nối');

    await phone.type('link-name', 'Điện thoại cô Lan');
    await phone.tap('Tạo đường dẫn');
    await phone.see('Chỉ hiện một lần');
    const link = await phone.run('document.getElementById("new-link").value');
    assert.match(link, /#s=.+&k=[0-9a-f]{64}$/);
    await phone.see('Điện thoại cô Lan');
    await phone.tap('Hủy đường dẫn');
    await phone.see('Đã hủy');
    assert.equal(server.teacher('view', link.split('&k=')[1]).error, 'link_invalid');

    await phone.type('help-phone', 'abc');
    await phone.tap('Lưu cài đặt');
    await phone.see('Số điện thoại không đúng');
    await phone.type('help-name', 'anh Hải');
    await phone.type('help-phone', '0900 000 000');
    await phone.tap('Lưu cài đặt');
    await phone.see('Đã lưu');
    assert.equal(server.state.properties.HELP_NAME, 'anh Hải');

    await phone.see('Sáng thứ Hai, 28/12');
    await phone.run('window.saved = []; HTMLAnchorElement.prototype.click = function () { window.saved.push(this.download); }');
    await phone.tap('Tải CSV');
    await sleep(200);
    assert.deepEqual(await phone.run('window.saved'), ['AUTO-4A2-20261228-SANG.csv']);
    await phone.tap('Hủy buổi');
    await phone.see('Đã hủy buổi');
    assert.equal(server.session('SANG')[7], 'CANCELLED');
    assert.equal(await phone.run('document.documentElement.scrollWidth > innerWidth'), false);
    await phone.photo(path.join(root, 'build/shots/admin.png'));
    assert.deepEqual(phone.errors, []);
  } finally {
    await phone.close();
    site.close();
  }
});
