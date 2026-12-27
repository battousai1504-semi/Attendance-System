// Faults found by the review of phase 4.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { classroom, loadServer } from './google.mjs';

const SANG = 'AUTO-4A2-20261228-SANG';

test('a new Sheet gets the school time zone; one in use is refused', () => {
  const server = classroom({ zone: 'America/Los_Angeles' });
  assert.equal(server.book.getSpreadsheetTimeZone(), 'Asia/Ho_Chi_Minh');
  const event = server.event(1, '2026-12-28T06:09:00');
  server.batch([event]);
  assert.equal(server.batch([event]).ok, true);
  assert.equal(server.rows('AuditLog').filter((row) => row[2] === 'EVENT_REJECTED').length, 0);
  server.book.setSpreadsheetTimeZone('Asia/Bangkok'); // the same clock
  assert.equal(server.call('migrateToV2').ok, true);
  server.book.setSpreadsheetTimeZone('America/Los_Angeles');
  assert.throws(() => server.call('migrateToV2'), /time zone/);
});

test('a check-in the teacher had not seen wins over the mark', () => {
  const server = classroom({ now: '2026-12-28T06:00:00' });
  const key = server.link();
  server.job();
  server.setNow('2026-12-28T07:20:00');
  const { as_of } = server.teacher('view', key).view;
  server.setNow('2026-12-28T07:20:20');
  server.batch([server.event(1, '2026-12-28T07:20:10'), server.event(2, '2026-12-28T07:20:12')]);
  server.setNow('2026-12-28T07:20:50');
  const mark = (id, seen) => server.teacher('mark', key,
    { session_id: SANG, student_ids: [id], status: 'EXCUSED', as_of: seen }).view;
  const old = mark('1', as_of);
  assert.equal(old.students[0].status, 'PRESENT');
  assert.equal(mark('2', old.as_of).students[1].status, 'EXCUSED', 'this check-in was on the page');
  assert.equal(mark('1', 9e14).students[0].status, 'EXCUSED', 'a wrong time counts as now');
});

test('the report goes to the address set now, or to nobody when it was cleared', () => {
  const day = (first, second) => {
    const server = classroom({ now: '2026-12-28T06:00:00', properties: { REPORT_EMAIL: first } });
    server.job();
    server.setNow('2026-12-28T07:10:00');
    server.batch([server.event(1, '2026-12-28T07:09:00')]);
    server.state.properties.REPORT_EMAIL = second;
    server.setNow('2026-12-28T10:35:00');
    server.heartbeat(0);
    server.job();
    server.setNow('2026-12-28T12:35:00');
    server.job();
    return [server.mail.map((mail) => mail.to), server.session('CHIEU')[10]];
  };
  assert.deepEqual(day('', 'dung@example.com'), [['dung@example.com'], 'dung@example.com']);
  assert.deepEqual(day('sai@example.com', 'dung@example.com'), [['dung@example.com'], 'dung@example.com']);
  assert.deepEqual(day('cu@example.com', ''), [[], '']);
});

test('a link is only made for the address teachers can open', () => {
  const server = classroom();
  const make = (url) => {
    server.state.url = url;
    return server.call('createTeacherLink', server.book, '4A2', 'x', server.date('2026-12-28T06:00:00'));
  };
  const id = 'AKfycbTESTdeployment_id-0123456789';
  assert.throws(() => make(`https://script.google.com/macros/s/${id}/dev`), /Deploy/);
  assert.match(make(`https://script.google.com/a/macros/truong.edu.vn/s/${id}/exec`), new RegExp(`#s=${id}&k=`));
});

test("the installer's replacement session stays on the page after it ends", () => {
  const server = classroom({ now: '2026-12-28T07:00:00' });
  server.job();
  const all = () => server.raw('allSessions', server.book);
  server.raw('setSessionStatus', server.book, all()[0], 'CANCELLED', server.date('2026-12-28T07:01:00'), 'Quản trị', '');
  server.sheets.Sessions.appendRow(['TAY-1', '4A2', '2026-12-28', 'Sáng', server.date('2026-12-28T07:05:00'),
    server.date('2026-12-28T07:30:00'), server.date('2026-12-28T10:00:00'), 'CLOSED', '', '', '', '', '', '', 0, '']);
  assert.equal(server.raw('sessionForNow', all(), '4A2', server.date('2026-12-28T10:10:00')).id, 'TAY-1');
});

test('the timed job has saved everything before others may write', () => {
  const server = classroom({ now: '2026-12-28T06:00:00' });
  server.job();
  server.setNow('2026-12-28T10:35:00');
  server.batch([server.event(1, '2026-12-28T07:09:00')]);
  server.heartbeat(0);
  server.job();
  assert.equal(server.mail.length, 1);
  assert.equal(server.state.savedAtRelease, true);
});

test('what a visitor can call from the installer page gives away no address or number', () => {
  const server = loadServer({ properties: { REPORT_EMAIL: 'gv@example.com', HELP_NAME: 'anh Hải', HELP_PHONE: '0900 000 000' } });
  // Google lets the page call every function whose name does not end in "_".
  const open = Object.keys(server.context).filter((name) => typeof server.context[name] === 'function' && !name.endsWith('_'));
  assert.ok(open.includes('adminLoad'));
  const now = server.date('2026-12-28T08:00:00');
  for (const name of open) {
    for (const args of [[], [[], 'x'], [{}, 'x', { current: true, session: null }, now], [{}, now], ['x', {}]]) {
      let answer;
      try { answer = JSON.stringify(server.context[name](...args)); } catch { continue; }
      assert.doesNotMatch(answer || '', /gv@example\.com|0900/, name);
    }
  }
});
