// R10: was the robot watching when lessons started? A power cut and an
// internet cut look the same from here until the robot says how long it has
// been switched on.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { classroom } from './google.mjs';

const SANG = 'AUTO-4A2-20261228-SANG';
/** Child 1 checked in at 07:10; the last contact was at the given time. */
function morning(lastContact) {
  const server = classroom({ now: '2026-12-28T06:00:00' });
  server.key = server.link();
  server.job();
  server.heartbeat(0);
  server.setNow('2026-12-28T07:10:20');
  server.batch([server.event(1, '2026-12-28T07:10:00')], 0);
  server.setNow(`2026-12-28T${lastContact}`);
  server.heartbeat(0);
  server.look = (time, session) => {
    if (time) server.setNow(`2026-12-28T${time}`);
    return server.teacher('view', server.key, session && { session_id: session })
      .view.students.map((child) => child.status).join(' ');
  };
  return server;
}

test('a robot that reported a moment ago is not lost when the bell rings', () => {
  const server = morning('07:29:40');
  assert.equal(server.look('07:30:05'), 'PRESENT ABSENT ABSENT ABSENT');
  assert.equal(server.look('07:32:40'), 'PRESENT ABSENT ABSENT ABSENT');
  assert.equal(server.look('07:32:41'), 'PRESENT UNKNOWN UNKNOWN UNKNOWN');
});

test('plugged in again during lessons: who came meanwhile stays unknown', () => {
  const server = morning('07:12:00');
  assert.equal(server.look('07:35:00'), 'PRESENT UNKNOWN UNKNOWN UNKNOWN');
  // The first thing it sends can be a check-in; the heartbeat follows.
  server.setNow('2026-12-28T07:45:00');
  server.batch([server.event(2, '2026-12-28T07:44:50')], 0);
  assert.equal(server.look(), 'PRESENT LATE UNKNOWN UNKNOWN');
  server.heartbeat(0, 300);
  assert.equal(server.look(), 'PRESENT LATE UNKNOWN UNKNOWN');
  server.setNow('2026-12-28T10:35:00');
  server.heartbeat(0, 10500);
  server.job();
  assert.equal(server.mail[0].subject, '4A2 sáng 28/12: chưa rõ 2 em');
  assert.match(server.mail[0].body, /Vắng không phép: không có em nào/);
});

test('only the internet was gone: the robot saw everyone, so the missing are absent', () => {
  const server = morning('07:12:00');
  server.setNow('2026-12-28T07:45:00');
  server.batch([server.event(2, '2026-12-28T07:20:00')], 0);
  server.heartbeat(0, 86400);
  assert.equal(server.look(), 'PRESENT PRESENT ABSENT ABSENT');
});

test('switched on before the bell, internet back after it', () => {
  const server = morning('06:01:00');
  server.setNow('2026-12-28T07:40:00');
  server.heartbeat(0, 1800); // on since 07:10
  assert.equal(server.look(), 'PRESENT ABSENT ABSENT ABSENT');
});

test('an old session does not change with what the robot is sending today', () => {
  const server = morning('07:12:00');
  server.setNow('2026-12-28T10:35:00');
  server.job();
  server.setNow('2026-12-28T11:00:00');
  server.batch([server.event(2, '2026-12-28T07:20:00')], 0);
  server.heartbeat(0);
  server.job();
  const before = server.look('11:05:00', SANG);
  assert.equal(before, 'PRESENT PRESENT ABSENT ABSENT');
  server.setNow('2026-12-29T07:10:00');
  server.batch([server.event(1, '2026-12-29T07:09:00')], 5);
  assert.equal(server.look('', SANG), before);
});
