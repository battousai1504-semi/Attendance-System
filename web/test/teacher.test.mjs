// The teacher's page in a real browser, with the real built server behind it.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import http from 'node:http';
import path from 'node:path';
import { after, before, beforeEach, test } from 'node:test';
import { fileURLToPath } from 'node:url';
import { classroom } from '../../backend/test/google.mjs';
import { openPhone, sleep } from '../../firmware/test/page/browser.mjs';
import { audit } from './audit.mjs';

const pages = process.env.TEACHER_PAGE || path.join(path.dirname(fileURLToPath(import.meta.url)), '../teacher');
const shots = path.join(path.dirname(fileURLToPath(import.meta.url)), '../../build/shots');
const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css', '.png': 'image/png' };
const PUPILS = ['Trần Văn An', 'Lê Thị Bình', 'Phạm Minh Châu', 'Đỗ Quang Dũng', 'Nguyễn Hoàng Bảo Phương Trinh'];
let server; let site; let origin; let phone; let net;

before(async () => {
  fs.mkdirSync(shots, { recursive: true });
  site = http.createServer((request, response) => {
    const { pathname } = new URL(request.url, 'http://x');
    if (request.method === 'POST') {
      let body = '';
      request.on('data', (part) => { body += part; });
      request.on('end', async () => {
        const asked = JSON.parse(body);
        net.requests.push(asked);
        if (net.offline) return request.socket.destroy();
        const answer = JSON.stringify(server.post(body));
        await sleep(net.delay(asked));
        response.end(answer);
      });
      return;
    }
    const file = path.join(pages, pathname === '/' ? 'index.html' : pathname);
    if (!fs.existsSync(file)) { response.statusCode = 404; response.end(); return; }
    response.setHeader('content-type', TYPES[path.extname(file)]);
    // The page may only talk to Google; here this little server plays Google.
    response.end(/\.(html|js)$/.test(file)
      ? fs.readFileSync(file, 'utf8').replaceAll('https://script.google.com', origin) : fs.readFileSync(file));
  });
  await new Promise((resolve) => { site.listen(0, '127.0.0.1', resolve); });
  origin = `http://127.0.0.1:${site.address().port}`;
});
after(() => site.close());
beforeEach(() => { net = { offline: false, delay: () => 0, requests: [] }; });

async function open(t, now, arrange = () => {}, hash) {
  server = classroom({ now: '2026-12-28T06:00:00', pupils: PUPILS, properties: { HELP_NAME: 'anh Hải', HELP_PHONE: '0900 000 000' } });
  const key = server.link();
  server.job();
  arrange(server, key);
  server.setNow(now);
  phone = await openPhone(`${origin}/${hash ?? `#s=${'A'.repeat(60)}&k=${key}`}`);
  t.after(async () => { assert.deepEqual(phone.errors, []); await phone.close(); });
  return key;
}
const arrivals = (last = '08:10:00', pending = 0) => (s) => {
  s.setNow('2026-12-28T07:42:00');
  s.batch([s.event(1, '2026-12-28T07:10:00'), s.event(2, '2026-12-28T07:41:00')], 0);
  s.setNow(`2026-12-28T${last}`);
  s.heartbeat(pending);
};
const gone = async (words) => { await sleep(150); assert.ok(!(await phone.text()).includes(words), `still shows "${words}"`); };
const card = (name) => phone.run(`[...document.querySelectorAll('main li')].find((li) => li.innerText.includes('${name}'))?.innerText`);
const tapIn = (name, label) => phone.run(`(() => { const b = [...[...document.querySelectorAll('main li')]
  .find((li) => li.innerText.includes('${name}')).querySelectorAll('button')].find((b) => b.innerText.includes('${label}')); b.click(); return true; })()`);
const refresh = () => phone.run('document.dispatchEvent(new Event("visibilitychange"))');
const checked = async (name) => {
  assert.deepEqual(await phone.run(audit), [], name);
  await phone.photo(path.join(shots, `teacher-${name}.png`));
};
const lastMark = () => server.rows('AuditLog').filter((row) => row[2] === 'ATTENDANCE_OVERRIDE').at(-1);

test('lessons: who is missing, mark, undo', async (t) => {
  await open(t, '2026-12-28T08:10:00', arrivals());
  await phone.see('Vắng 3 em');
  await phone.see('Có mặt 2/5 em.');
  await phone.see('Các em đi trễ');
  assert.match(await card('Lê Thị Bình'), /7:41/);
  await checked('lessons');
  await tapIn('Phạm Minh Châu', 'Nghỉ có phép');
  await phone.see('✓ Đã ghi: nghỉ có phép');
  await phone.see('Có mặt 2/5 em. Nghỉ có phép 1 em.');
  await phone.see('Vắng 3 em');
  await checked('marked');
  await sleep(200);
  assert.equal(JSON.parse(lastMark()[6]).status, 'EXCUSED');
  await tapIn('Phạm Minh Châu', 'Bấm nhầm, sửa lại');
  await gone('Đã ghi');
  assert.equal(JSON.parse(lastMark()[6]).status, null);
  await tapIn('Đỗ Quang Dũng', 'Em có mặt');
  await phone.see('Vắng 2 em');
  await phone.see('✓ Đã ghi: em có mặt');
  assert.match(await phone.run('document.querySelector("a[href^=tel]").innerText + document.querySelector("a[href^=tel]").href'),
    /Gọi anh Hải: 0900 000 000tel:0900000000/);
});

test('before lessons: who has arrived', async (t) => {
  await open(t, '2026-12-28T06:55:00', (s) => { s.setNow('2026-12-28T06:50:00'); s.batch([s.event(1, '2026-12-28T06:49:00')], 0); });
  await phone.see('Đã đến 1 em');
  await phone.see('Còn 4 em chưa đến. Vào học lúc 7:30.');
  await tapIn('Lê Thị Bình', 'Nghỉ có phép');
  await phone.see('Còn 3 em chưa đến. Nghỉ có phép 1 em. Vào học lúc 7:30.');
  await checked('early');
});

test('everyone present; then one corrected in Cả lớp', async (t) => {
  await open(t, '2026-12-28T08:10:00', (s) => {
    s.setNow('2026-12-28T08:10:00');
    s.batch([1, 2, 3, 4, 5].map((id) => s.event(id, '2026-12-28T07:10:00')), 0);
  });
  await phone.see('Đủ cả lớp');
  await checked('full');
  await phone.tap('Cả lớp');
  await phone.see('Bấm “Sửa” nếu robot ghi sai.');
  await checked('class');
  await tapIn('Trần Văn An', 'Sửa');
  await phone.see('Sửa điểm danh, sáng thứ Hai, 28/12');
  await phone.see('✓ Có mặt');
  await checked('question');
  await phone.tap('Vắng không phép');
  await sleep(100);
  assert.match(await card('Trần Văn An'), /Vắng không phép/);
  await phone.tap('Hôm nay');
  await phone.see('Vắng 1 em');
  await tapIn('Trần Văn An', 'Bấm nhầm, sửa lại');
  await phone.see('Đủ cả lớp');
});

test('nobody checked in: nothing to do on a day off', async (t) => {
  await open(t, '2026-12-28T08:10:00', (s) => { s.setNow('2026-12-28T08:10:00'); s.heartbeat(0); });
  await phone.see('Chưa có em nào điểm danh');
  await phone.see('Nếu hôm nay nghỉ học thì không cần làm gì.');
  await checked('nobody');
});

test('robot lost before lessons: three steps, then the class by hand', async (t) => {
  await open(t, '2026-12-28T08:10:00', (s) => { s.setNow('2026-12-28T07:05:00'); s.batch([s.event(1, '2026-12-28T07:04:00')], 0); });
  await phone.see('Không liên lạc được với robot từ 7:05');
  await phone.see('3. Vẫn không được thì gọi anh Hải.');
  await phone.see('Chưa rõ 4 em');
  await checked('trouble');
  await tapIn('Lê Thị Bình', 'Em vắng');
  await phone.tap('Vắng không phép');
  await phone.see('Vắng 1 em, chưa rõ 3 em');
  await phone.tap('Các em còn lại đều có mặt');
  await phone.see('Có mặt 4/5 em.');
  await gone('hưa rõ');
  await sleep(200);
  assert.equal(server.rows('AuditLog').filter((row) => /PRESENT/.test(row[6])).length, 3);
});

test('robot still sending; session over; weekend; cancelled', async (t) => {
  await open(t, '2026-12-28T08:10:00', arrivals('08:10:00', 2));
  await phone.see('Robot còn đang gửi 2 em. Xin chờ vài phút.');
  server.setNow('2026-12-28T10:40:00');
  await refresh();
  await phone.see('Buổi học đã kết thúc.');
  await phone.see('Vắng 3 em');
  server.setNow('2026-12-27T09:00:00');
  await refresh();
  await phone.see('Hôm nay nghỉ');
  await phone.see('Sáng thứ Hai robot tự điểm danh từ 6:00.');
  await checked('weekend');
  server.setNow('2026-12-28T08:20:00');
  server.raw('setSessionStatus', server.book, server.raw('allSessions', server.book)[0], 'CANCELLED', server.date('2026-12-28T08:20:00'), 'Quản trị', '');
  await refresh();
  await phone.see('Buổi này nghỉ');
});

test('past sessions keep their date and go back to today', async (t) => {
  await open(t, '2026-12-28T13:00:00', (s) => { arrivals()(s); s.setNow('2026-12-28T10:35:00'); s.heartbeat(0); s.job(); });
  await phone.see('Đã đến 0 em');
  await phone.tap('Buổi trước');
  await phone.see('Vắng: Phạm Minh Châu, Đỗ Quang Dũng, Nguyễn Hoàng Bảo Phương Trinh');
  await checked('past');
  await phone.tap('Xem và sửa');
  await phone.see('Đang xem buổi trước:');
  assert.equal(await phone.run('document.querySelector("nav [aria-current]").innerText'), 'Buổi trước');
  await checked('past-session');
  await tapIn('Phạm Minh Châu', 'Sửa');
  await phone.see('Sửa điểm danh, sáng thứ Hai, 28/12');
  await phone.tap('Có mặt');
  await sleep(200);
  assert.equal(lastMark()[4], 'AUTO-4A2-20261228-SANG:3');
  await phone.tap('Về hôm nay');
  await phone.see('Đã đến 0 em');
  await phone.tap('Buổi trước');
  await phone.see('Vắng: Đỗ Quang Dũng, Nguyễn Hoàng Bảo Phương Trinh');
});

test('no internet: says so, keeps the list, and saves after "Thử lại"', async (t) => {
  await open(t, '2026-12-28T08:10:00', arrivals());
  await phone.see('Vắng 3 em');
  net.offline = true;
  await tapIn('Phạm Minh Châu', 'Nghỉ có phép');
  await phone.see('Chưa lưu được', 15000);
  await checked('not-saved');
  await refresh();
  await phone.see('Chưa cập nhật được danh sách');
  await phone.see('Đỗ Quang Dũng');
  net.offline = false;
  await tapIn('Phạm Minh Châu', 'Thử lại');
  await phone.see('✓ Đã ghi: nghỉ có phép');
  await gone('Chưa lưu được');
  await gone('Chưa cập nhật được');
  assert.equal(JSON.parse(lastMark()[6]).status, 'EXCUSED');
});

test('no internet at the start', async (t) => {
  net.offline = true;
  await open(t, '2026-12-28T08:10:00', arrivals());
  await phone.see('Không mở được danh sách');
  await checked('offline');
  net.offline = false;
  await phone.tap('Thử lại');
  await phone.see('Vắng 3 em');
});

test('a slow old answer does not undo a newer tap', async (t) => {
  await open(t, '2026-12-28T08:10:00', arrivals());
  await phone.see('Vắng 3 em');
  net.delay = (asked) => (asked.type === 'teacher_view' ? 700 : 50);
  await refresh();
  await sleep(100);
  await tapIn('Phạm Minh Châu', 'Em có mặt');
  await phone.see('Vắng 2 em');
  for (let i = 0; i < 12; i++) { await sleep(100); assert.match(await phone.text(), /Vắng 2 em/); }
});

test('an update keeps the open question and the place on the page', async (t) => {
  await open(t, '2026-12-28T08:10:00', arrivals());
  await phone.see('Vắng 3 em');
  const place = `[...document.querySelectorAll('main li')].find((li) => li.innerText.includes('Phương Trinh')).getBoundingClientRect().top`;
  await phone.run('window.scrollTo(0, 420)');
  const top = await phone.run(place);
  server.batch([server.event(3, '2026-12-28T08:09:00')], 0);
  await refresh();
  await phone.see('Vắng 2 em');
  assert.ok(Math.abs(await phone.run(place) - top) < 2, 'the card being read moved');
  await phone.tap('Cả lớp');
  await tapIn('Đỗ Quang Dũng', 'Sửa');
  await refresh();
  await sleep(200);
  await phone.see('Không sửa gì, quay lại');
  await phone.tap('Không sửa gì, quay lại');
  await gone('Không sửa gì');
});

test('a question left open over 12:30 is saved to the session it names', async (t) => {
  await open(t, '2026-12-28T10:20:00', arrivals('10:20:00'));
  await phone.see('Vắng 3 em');
  await phone.tap('Cả lớp');
  await tapIn('Phạm Minh Châu', 'Sửa');
  await phone.see('Sửa điểm danh, sáng thứ Hai, 28/12');
  server.setNow('2026-12-28T12:40:00');
  await refresh();
  await phone.see('Chưa đến');
  await phone.tap('Có mặt');
  await sleep(200);
  assert.equal(lastMark()[4], 'AUTO-4A2-20261228-SANG:3');
});

test('the mark tells which list the teacher was looking at', async (t) => {
  await open(t, '2026-12-28T07:20:00', (s) => { s.setNow('2026-12-28T07:20:00'); s.heartbeat(0); });
  await phone.see('Đã đến 0 em');
  server.setNow('2026-12-28T07:20:20');
  server.batch([server.event(1, '2026-12-28T07:20:10')], 0);
  server.setNow('2026-12-28T07:20:50');
  await tapIn('Trần Văn An', 'Nghỉ có phép');
  await phone.see('Đã đến 1 em');
});

test('past sessions load again by themselves after no internet', async (t) => {
  await open(t, '2026-12-28T13:00:00', (s) => { arrivals()(s); s.setNow('2026-12-28T10:35:00'); s.heartbeat(0); s.job(); });
  await phone.see('Đã đến 0 em');
  net.offline = true;
  await phone.tap('Buổi trước');
  await phone.see('Chưa cập nhật được danh sách');
  net.offline = false;
  await refresh();
  await phone.see('Vắng: Phạm Minh Châu');
});

test('a past session opened while a mark is still being saved', async (t) => {
  await open(t, '2026-12-28T13:00:00', (s) => { arrivals()(s); s.setNow('2026-12-28T10:35:00'); s.heartbeat(0); s.job(); });
  await phone.see('Đã đến 0 em');
  await phone.tap('Buổi trước');
  await phone.see('Vắng: Phạm Minh Châu');
  net.delay = (asked) => (asked.type === 'teacher_mark' ? 900 : 0);
  await phone.tap('Hôm nay');
  await tapIn('Trần Văn An', 'Nghỉ có phép');
  await phone.tap('Buổi trước');
  await phone.see('Vắng: Phạm Minh Châu');
  await phone.tap('Xem và sửa');
  await phone.see('Đang mở danh sách');
  await phone.see('Đỗ Quang Dũng', 3000);
});

test('a new link opened in the same tab', async (t) => {
  await open(t, '2026-12-28T08:10:00', arrivals());
  await phone.see('Vắng 3 em');
  server.call('cancelTeacherLink', server.book, server.sheets.Links.rows[1][0], server.date('2026-12-28T08:10:00'));
  await refresh();
  await phone.see('Đường dẫn này không còn dùng được');
  await phone.run(`location.hash = 's=${'A'.repeat(60)}&k=${server.link()}'`);
  await phone.see('Vắng 3 em');
});

test('a cancelled link says whom to call; a bare page explains itself', async (t) => {
  await open(t, '2026-12-28T08:10:00', arrivals());
  await phone.see('Vắng 3 em');
  server.call('cancelTeacherLink', server.book, server.sheets.Links.rows[1][0], server.date('2026-12-28T08:10:00'));
  await refresh();
  await phone.see('Đường dẫn này không còn dùng được');
  await phone.see('Gọi anh Hải: 0900 000 000');
  await gone('Đỗ Quang Dũng');
  await checked('cancelled');
});

test('the bare address shows no class', async (t) => {
  await open(t, '2026-12-28T08:10:00', arrivals(), '');
  await phone.see('Thầy cô mở trang này bằng đường dẫn riêng');
  assert.equal(net.requests.length, 0);
});

test('the icon still opens the class when the address lost its key', async (t) => {
  await open(t, '2026-12-28T08:10:00', arrivals());
  await phone.see('Vắng 3 em');
  await phone.run(`location.href = '${origin}/'`);
  await sleep(500);
  await phone.see('Vắng 3 em');
});

test('small phone and very large text', async (t) => {
  await open(t, '2026-12-28T08:10:00', (s) => { s.setNow('2026-12-28T07:05:00'); s.batch([s.event(1, '2026-12-28T07:04:00')], 0); });
  await phone.see('Chưa rõ 4 em');
  for (const [width, size] of [[320, ''], [360, '180%']]) {
    await phone.run(`document.documentElement.style.fontSize = '${size}'; document.body.style.width = '${width}px'`);
    for (const tab of ['Hôm nay', 'Cả lớp']) {
      await phone.tap(tab);
      assert.deepEqual(await phone.run(audit), [], `${width} px, ${size} ${tab}`);
    }
  }
});
