import assert from 'node:assert/strict';
import { test } from 'node:test';
import { classroom } from './google.mjs';

const current = (server) => {
  const found = server.raw('sessionForNow', server.raw('allSessions', server.book), '4A2', server.date(server.at));
  return found && [found.id, found.row > 0];
};
const showing = (now) => { const server = classroom({ now }); server.at = now; return current(server); };

test('the page shows the coming morning, keeps it until 12:30, then the afternoon', () => {
  for (const time of ['00:01:00', '05:45:00', '10:29:00', '12:29:59']) {
    assert.deepEqual(showing(`2026-12-28T${time}`), ['AUTO-4A2-20261228-SANG', false], time);
  }
  for (const time of ['12:30:00', '16:21:00', '23:59:00']) {
    assert.deepEqual(showing(`2026-12-28T${time}`), ['AUTO-4A2-20261228-CHIEU', false], time);
  }
  assert.equal(showing('2026-12-27T08:00:00'), null);
  assert.equal(showing('2026-12-26T08:00:00'), null);
});

test('sessions open by themselves on school days, once', () => {
  const server = classroom({ now: '2026-12-28T05:59:00' });
  server.job();
  assert.equal(server.rows('Sessions').length, 0);
  server.setNow('2026-12-28T06:00:00');
  server.job();
  server.job();
  assert.equal(server.rows('Sessions').length, 1);
  const row = server.session('SANG');
  assert.deepEqual([row[1], row[3], row[7], row[8], row[10]], ['4A2', 'Sáng', 'ACTIVE', '', 'gv@example.com']);
  server.setNow('2026-12-27T08:00:00');
  server.job();
  assert.equal(server.rows('Sessions').length, 1);
});

test('AUTO_SESSIONS=false and disabled classes open nothing', () => {
  const off = classroom({ properties: { AUTO_SESSIONS: 'false' } });
  off.job();
  assert.equal(off.rows('Sessions').length, 0);
  const disabled = classroom();
  disabled.sheets.Classes.appendRow(['4A2', 'Lớp 4A2', false, '', '']);
  disabled.job();
  assert.equal(disabled.rows('Sessions').length, 0);
});

test('R8: an empty session is a day off: cancelled, no email', () => {
  const server = classroom();
  server.job();
  server.setNow('2026-12-28T10:35:00');
  server.job();
  assert.equal(server.session('SANG')[7], 'CANCELLED');
  server.setNow('2026-12-28T13:00:00');
  server.job();
  assert.equal(server.mail.length, 0);
  assert.equal(server.session('SANG')[7], 'CANCELLED');
});

test('R8: a delayed check-in makes the day off a normal session again', () => {
  const server = classroom();
  server.job();
  server.setNow('2026-12-28T10:35:00');
  server.job();
  server.setNow('2026-12-28T11:00:00');
  assert.equal(server.batch([server.event(1, '2026-12-28T07:10:00')], 0).ok, true);
  const row = server.session('SANG');
  assert.deepEqual([row[7], row[11]], ['CLOSED', 'PENDING']);
  assert.equal(server.rows('Attendance')[0][9], 'AUTO-4A2-20261228-SANG');
  server.setNow('2026-12-28T11:05:00');
  server.heartbeat(0);
  server.job();
  assert.match(server.mail[0].subject, /^4A2 sáng 28\/12: vắng 3 em$/);
});

test('R8: a v3 robot reopens it too', () => {
  const server = classroom();
  server.job();
  server.setNow('2026-12-28T10:35:00');
  server.job();
  assert.equal(server.checkIn(1, '2026-12-28T07:10:00').session_id, 'AUTO-4A2-20261228-SANG');
  assert.equal(server.session('SANG')[7], 'CLOSED');
});

test('R8: a session the installer cancelled stays cancelled', () => {
  const server = classroom();
  server.job();
  server.raw('setSessionStatus', server.book, server.raw('allSessions', server.book)[0], 'CANCELLED',
    server.date('2026-12-28T06:20:00'), 'Quản trị', 'nghỉ lễ');
  assert.equal(server.batch([server.event(1, '2026-12-28T07:10:00')], 0).ok, true);
  assert.equal(server.session('SANG')[7], 'CANCELLED');
  assert.equal(server.rows('Attendance').length, 1);
});

test('a check-in before the session exists still counts in it', () => {
  const server = classroom({ now: '2026-12-28T06:01:00' });
  server.checkIn(1, '2026-12-28T06:00:30');
  assert.equal(server.rows('Attendance')[0][9], '');
  server.job();
  server.setNow('2026-12-28T10:31:00');
  server.job();
  assert.equal(server.session('SANG')[7], 'CLOSED');
});
