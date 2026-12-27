import assert from 'node:assert/strict';
import { test } from 'node:test';
import { classroom } from './google.mjs';

const pupils = Array.from({ length: 29 }, (_, i) => `Em Số ${i + 1}`);

test('20 check-ins in one request, one write', () => {
  const server = classroom({ now: '2026-12-28T07:20:00', pupils });
  server.job();
  const events = Array.from({ length: 20 }, (_, i) => server.event(i + 1, `2026-12-28T07:10:${10 + i}`));
  const writes = server.sheets.Attendance.writes;
  assert.deepEqual(server.batch(events, 9),
    { ok: true, retryable: false, api_version: 2, accepted: 20, last_event_id: events[19].event_id });
  assert.equal(server.sheets.Attendance.writes - writes, 1);
  assert.equal(server.rows('Attendance').length, 20);
  assert.equal(server.rows('Attendance')[0][9], 'AUTO-4A2-20261228-SANG');
  assert.equal(server.rows('Devices')[0][8], 9);
});

test('the same group twice adds nothing', () => {
  const server = classroom({ now: '2026-12-28T07:20:00' });
  const events = [server.event(1, '2026-12-28T07:10:00'), server.event(2, '2026-12-28T07:11:00')];
  server.batch(events);
  assert.equal(server.batch(events).ok, true);
  assert.equal(server.batch([events[1], events[1], server.event(3, '2026-12-28T07:12:00')]).ok, true);
  assert.equal(server.rows('Attendance').length, 3);
  assert.equal(server.rows('AuditLog').filter((row) => row[2] === 'EVENT_REJECTED').length, 0);
});

test('a damaged check-in is logged and does not block the others', () => {
  const server = classroom({ now: '2026-12-28T07:20:00' });
  const good = server.event(1, '2026-12-28T07:10:00');
  const clash = { ...good, student_id: 2 };
  const answer = server.batch([good, { ...good, event_id: 'x', timestamp: 'hỏng' }, null, clash,
    server.event(3, '2026-12-28T07:12:00')]);
  assert.equal(answer.ok, true);
  assert.equal(server.rows('Attendance').length, 2);
  const logged = server.rows('AuditLog').filter((row) => row[2] === 'EVENT_REJECTED');
  assert.deepEqual(logged.map((row) => row[7]), ['invalid_schema', 'invalid_schema', 'event_conflict']);
  assert.match(logged[0][6], /hỏng/);
});

test('refuses empty and oversized groups and wrong secrets', () => {
  const server = classroom({ now: '2026-12-28T07:20:00' });
  assert.equal(server.batch([]).error, 'invalid_schema');
  assert.equal(server.batch(Array(21).fill(server.event(1, '2026-12-28T07:10:00'))).error, 'invalid_schema');
  assert.equal(server.post({ api_version: 2, type: 'attendance_batch', device_id: 'robot-01',
    token: 'x'.repeat(32), events: [], pending_events: 0 }).error, 'unauthorized');
});

test('a single v3 check-in leaves "waiting" unknown until the next heartbeat', () => {
  const server = classroom({ now: '2026-12-28T07:20:00' });
  server.heartbeat(0);
  server.checkIn(1, '2026-12-28T07:19:00');
  assert.equal(server.rows('Devices')[0][8], '');
  server.heartbeat(0);
  assert.equal(server.rows('Devices')[0][8], 0);
});
