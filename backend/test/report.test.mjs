import assert from 'node:assert/strict';
import { test } from 'node:test';
import { classroom } from './google.mjs';

/** A morning in which children 1 (07:10) and 2 (07:41) checked in. */
function morning() {
  const server = classroom({ now: '2026-12-28T06:00:00' });
  server.job();
  server.heartbeat(0);
  server.setNow('2026-12-28T07:42:00');
  server.batch([server.event(1, '2026-12-28T07:10:00'), server.event(2, '2026-12-28T07:41:00')], 0);
  server.heartbeat(0);
  return server;
}
const at = (server, time, pending) => {
  server.setNow(`2026-12-28T${time}`);
  if (pending !== undefined) server.heartbeat(pending);
  server.job();
};
const excuse = (server, student) => server.sheets.AuditLog.appendRow([
  server.date('2026-12-28T08:00:00'), 'Cô Lan', 'ATTENDANCE_OVERRIDE', 'SESSION_STUDENT',
  `AUTO-4A2-20261228-SANG:${student}`, '{}', '{"status":"EXCUSED"}', '']);

test('subject and names as in the specification', () => {
  const server = morning();
  excuse(server, 3);
  at(server, '10:35:00', 0);
  assert.equal(server.mail.length, 1);
  const [mail] = server.mail;
  assert.equal(mail.to, 'gv@example.com');
  assert.equal(mail.subject, '4A2 sáng 28/12: vắng 2 em (1 có phép)');
  assert.equal(mail.body, [
    'Có mặt 2/4 em.', '',
    'Vắng không phép: Đỗ Quang Dũng',
    'Nghỉ có phép: Phạm Minh Châu',
    'Đi trễ: Lê Thị Bình (7:41)', '',
    'Danh sách đầy đủ trong file đính kèm. Cần sửa thì bấm vào hình “Điểm danh” trên điện thoại.',
  ].join('\n'));
  const csv = mail.attachments[0];
  assert.equal(csv.name, 'AUTO-4A2-20261228-SANG.csv');
  assert.ok(csv.body.startsWith('\ufeff"Session ID","Student ID","Name","Class","Status","Reason","Timestamp","Event ID","Confidence"'));
  assert.match(csv.body, /"2","Lê Thị Bình","4A2","Đi trễ","","2026-12-28 07:41:00"/);
  assert.doesNotMatch(mail.body + csv.body, /https?:|#k=/);
});

test('everyone present', () => {
  const server = morning();
  server.batch([server.event(3, '2026-12-28T07:20:00'), server.event(4, '2026-12-28T07:21:00')], 0);
  at(server, '10:35:00', 0);
  assert.equal(server.mail[0].subject, '4A2 sáng 28/12: đủ cả lớp');
  assert.match(server.mail[0].body, /Vắng không phép: không có em nào/);
});

test('waits for a robot that is away or still sending, then goes out once', () => {
  const server = morning();
  at(server, '10:35:00');
  assert.equal(server.mail.length, 0, 'robot silent since 07:42');
  at(server, '10:50:00', 1);
  assert.equal(server.mail.length, 0, 'one check-in still waiting');
  server.batch([server.event(3, '2026-12-28T07:20:00')], 0);
  at(server, '10:55:00');
  assert.equal(server.mail[0].subject, '4A2 sáng 28/12: vắng 1 em');
  server.batch([server.event(4, '2026-12-28T07:25:00')], 0);
  at(server, '11:00:00', 0);
  assert.equal(server.mail.length, 1);
});

test('after two hours it goes out with a warning', () => {
  const server = morning();
  at(server, '12:29:00');
  assert.equal(server.mail.length, 0);
  at(server, '12:30:00');
  assert.match(server.mail[0].body, /^Lưu ý: không liên lạc được với robot từ 7:42, nên danh sách có thể còn thiếu\./);
});

test('robot lost before lessons: the missing are "chưa rõ"', () => {
  const server = classroom({ now: '2026-12-28T06:00:00' });
  server.job();
  server.setNow('2026-12-28T07:05:00');
  server.batch([server.event(1, '2026-12-28T07:04:00')], 0);
  at(server, '10:35:00');
  at(server, '12:30:00');
  assert.equal(server.mail[0].subject, '4A2 sáng 28/12: chưa rõ 3 em');
  assert.match(server.mail[0].body, /Chưa rõ: Lê Thị Bình, Phạm Minh Châu, Đỗ Quang Dũng/);
  // It stays unknown the next day, when somebody has plugged the robot in.
  server.setNow('2026-12-29T07:00:00');
  server.heartbeat(0, 60);
  const text = server.call('reportFor', server.book, 'AUTO-4A2-20261228-SANG', server.date('2026-12-29T07:00:00'));
  assert.match(text.subject, /chưa rõ 3 em/);
});

test('internet cut from before lessons: the late delivery settles who was missing', () => {
  const server = classroom({ now: '2026-12-28T06:00:00' });
  server.job();
  server.setNow('2026-12-28T07:05:00');
  server.batch([server.event(1, '2026-12-28T07:04:00')], 0);
  at(server, '10:35:00');
  server.setNow('2026-12-28T11:00:00');
  server.batch([server.event(2, '2026-12-28T07:20:00')], 1);
  server.heartbeat(1);
  at(server, '11:01:00');
  assert.equal(server.mail.length, 0);
  server.batch([server.event(3, '2026-12-28T07:50:00')], 0);
  at(server, '11:05:00');
  assert.equal(server.mail[0].subject, '4A2 sáng 28/12: vắng 1 em');
  assert.match(server.mail[0].body, /Đi trễ: Phạm Minh Châu \(7:50\)/);
});

test('a failed email is tried again later, an uncertain one is not', () => {
  const server = morning();
  server.state.mailFails = true;
  at(server, '10:35:00', 0);
  const row = server.session('SANG');
  assert.deepEqual([row[11], row[13]], ['FAILED', 'Temporary mail failure']);
  server.state.mailFails = false;
  at(server, '10:36:00', 0);
  assert.equal(server.mail.length, 0);
  at(server, '10:45:00', 0);
  assert.equal(server.mail.length, 1);
  row[11] = 'SENDING';
  at(server, '10:55:00', 0);
  assert.equal(server.mail.length, 1);
});

test('one timed job, also after an upgrade from three', () => {
  const server = classroom();
  for (const name of ['closeExpiredSessions', 'refreshDeviceStatuses', 'sendClosedSessionReports', 'closeExpiredSessions']) {
    server.state.triggers.push({ minutes: 1, getHandlerFunction: () => name });
  }
  server.call('installPhase2Automation');
  server.call('installPhase2Automation');
  assert.deepEqual(server.state.triggers.map((t) => [t.getHandlerFunction(), t.minutes]), [['closeExpiredSessions', 5]]);
});

test('the job marks a silent robot as offline', () => {
  const server = classroom();
  server.heartbeat();
  server.setNow('2026-12-28T06:13:00');
  server.job();
  assert.equal(server.rows('Devices')[0][13], 'ONLINE');
  server.setNow('2026-12-28T06:13:01');
  server.job();
  assert.equal(server.rows('Devices')[0][13], 'OFFLINE');
});
