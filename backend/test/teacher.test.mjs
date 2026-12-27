import assert from 'node:assert/strict';
import { test } from 'node:test';
import { classroom } from './google.mjs';

const SANG = 'AUTO-4A2-20261228-SANG';
function lessons(now = '2026-12-28T08:10:00') {
  const server = classroom({ now: '2026-12-28T06:00:00', properties: { HELP_NAME: 'anh Hải', HELP_PHONE: '0900 000 000' } });
  server.key = server.link();
  server.job();
  server.setNow('2026-12-28T07:42:00');
  server.batch([server.event(1, '2026-12-28T07:10:00'), server.event(2, '2026-12-28T07:41:00')], 0);
  server.setNow(now);
  server.heartbeat(0);
  server.view = (extra) => server.teacher('view', server.key, extra);
  server.mark = (ids, status, session = SANG, key = server.key) =>
    server.teacher('mark', key, { session_id: session, student_ids: ids, status });
  return server;
}
const statuses = (answer) => answer.view.students.map((child) => child.status);

test('a link holds the server address and a key; the Sheet holds only a fingerprint', () => {
  const server = classroom();
  const link = server.call('createTeacherLink', server.book, '4A2', 'Điện thoại cô Lan', server.date('2026-12-28T06:00:00'));
  assert.match(link, /^https:\/\/battousai1504-semi\.github\.io\/Attendance-System\/#s=AKfycb[\w-]+&k=[0-9a-f]{64}$/);
  const key = link.split('&k=')[1];
  assert.doesNotMatch(JSON.stringify(server.sheets.Links.rows), new RegExp(key));
  assert.equal(server.teacher('view', key).ok, true);
});

test('wrong, cancelled and long unused links are refused', () => {
  const server = lessons();
  for (const key of [undefined, '', 'x', 'a'.repeat(64)]) assert.equal(server.teacher('view', key).error, 'link_invalid');
  assert.equal(server.view().ok, true);
  server.setNow('2027-06-26T08:00:00');
  assert.equal(server.view().ok, true, '180 days after its last use');
  server.setNow('2027-12-24T08:00:00');
  assert.equal(server.view().error, 'link_invalid', '181 days');
  const other = lessons();
  other.call('cancelTeacherLink', other.book, other.sheets.Links.rows[1][0], other.date('2026-12-28T08:10:00'));
  assert.equal(other.view().error, 'link_invalid');
});

test('the page during lessons', () => {
  const { view } = lessons().view();
  assert.deepEqual({ ...view, students: undefined }, {
    class_id: '4A2', kind: 'session', current: true, title: 'Sáng thứ Hai, 28/12', phase: 'lessons',
    session_id: SANG, starts: '7:30', students: undefined, as_of: Date.parse('2026-12-28T08:10:00+07:00'),
    robot: { trouble: false, last_contact: '8:10', sending: 0 },
    help: { name: 'anh Hải', phone: '0900 000 000' }, updated: '8:10',
  });
  assert.deepEqual(view.students, [
    { id: '1', name: 'Trần Văn An', status: 'PRESENT', seen: 'PRESENT', marked: false, time: '7:10' },
    { id: '2', name: 'Lê Thị Bình', status: 'LATE', seen: 'LATE', marked: false, time: '7:41' },
    { id: '3', name: 'Phạm Minh Châu', status: 'ABSENT', seen: 'ABSENT', marked: false, time: '' },
    { id: '4', name: 'Đỗ Quang Dũng', status: 'ABSENT', seen: 'ABSENT', marked: false, time: '' },
  ]);
});

test('looking takes no lock and writes only "last used", once a day', () => {
  const server = lessons();
  server.view();
  const writes = () => Object.values(server.sheets).reduce((sum, sheet) => sum + sheet.writes, 0);
  const [locks, before] = [server.state.locks, writes()];
  server.view();
  server.teacher('history', server.key);
  assert.deepEqual([server.state.locks, writes()], [locks, before]);
});

test('mark and undo', () => {
  const server = lessons();
  assert.deepEqual(statuses(server.mark(['3'], 'EXCUSED')), ['PRESENT', 'LATE', 'EXCUSED', 'ABSENT']);
  assert.deepEqual(statuses(server.mark(['3'], 'CLEAR')), ['PRESENT', 'LATE', 'ABSENT', 'ABSENT']);
  const row = server.rows('AuditLog').at(-1);
  assert.deepEqual([row[1], row[2], row[4]], ['Điện thoại cô Lan', 'ATTENDANCE_OVERRIDE', `${SANG}:3`]);
  assert.equal(server.rows('Attendance').length, 2, 'nothing the robot recorded changes');
});

test('two phones: the last mark wins and both see it', () => {
  const server = lessons();
  const second = server.link();
  server.mark(['3'], 'EXCUSED');
  server.setNow('2026-12-28T08:11:00');
  server.mark(['3'], 'PRESENT', SANG, second);
  assert.equal(statuses(server.view())[2], 'PRESENT');
  assert.equal(statuses(server.teacher('view', second))[2], 'PRESENT');
});

test('the rest of the class at once, in one write', () => {
  const server = lessons();
  const writes = server.sheets.AuditLog.writes;
  assert.deepEqual(statuses(server.mark(['3', '4'], 'PRESENT')), ['PRESENT', 'LATE', 'PRESENT', 'PRESENT']);
  assert.equal(server.sheets.AuditLog.writes - writes, 1);
});

test('a link reaches only its own class', () => {
  const server = lessons();
  server.sheets.Students.appendRow([3, 'Em Lớp Khác', '5B', true, '', '']);
  server.setNow('2026-12-28T08:15:00');
  server.job();
  const other = server.link('5B');
  assert.equal(server.mark(['3'], 'EXCUSED', SANG, other).error, 'unknown_session');
  assert.equal(server.teacher('view', other, { session_id: SANG }).error, 'unknown_session');
  assert.equal(server.mark(['99'], 'EXCUSED').error, 'unknown_student');
  assert.equal(server.mark(['3'], 'GONE').error, 'invalid_schema');
  assert.equal(server.mark([], 'EXCUSED').error, 'invalid_schema');
  // Number 3 exists in both classes: a mark stays in one.
  server.mark(['3'], 'EXCUSED');
  const view = server.teacher('view', other).view;
  assert.deepEqual(view.students.map((child) => [child.name, child.status]), [['Em Lớp Khác', 'UNKNOWN']]);
});

test('05:45: a parent has called; the first mark creates the session', () => {
  const server = classroom({ now: '2026-12-28T05:45:00' });
  const key = server.link();
  const { view } = server.teacher('view', key);
  assert.deepEqual([view.phase, view.session_id, view.students[0].status], ['before', SANG, 'NOT_YET']);
  assert.equal(server.rows('Sessions').length, 0);
  server.teacher('mark', key, { session_id: SANG, student_ids: ['1'], status: 'EXCUSED' });
  assert.deepEqual([server.session('SANG')[7], server.session('SANG')[10]], ['ACTIVE', 'gv@example.com']);
  server.setNow('2026-12-28T06:00:00');
  server.job();
  assert.equal(server.rows('Sessions').length, 1);
  assert.equal(statuses(server.teacher('view', key))[0], 'EXCUSED');
  server.setNow('2026-12-28T13:00:00');
  assert.equal(statuses(server.teacher('view', key))[0], 'NOT_YET', 'the afternoon starts without marks');
});

test('red box only from 07:00 to 10:30, after 3 minutes of silence', () => {
  const trouble = (time) => {
    const server = classroom({ now: '2026-12-28T06:30:00' });
    const key = server.link();
    server.heartbeat(0);
    server.setNow(`2026-12-28T${time}`);
    return server.teacher('view', key).view.robot;
  };
  assert.equal(trouble('06:59:59').trouble, false);
  assert.deepEqual(trouble('07:00:00'), { trouble: true, last_contact: '6:30', sending: 0 });
  assert.equal(trouble('10:30:00').trouble, true);
  assert.equal(trouble('10:30:01').trouble, false);
  assert.equal(trouble('13:00:00').trouble, false);
  const server = lessons('2026-12-28T08:10:00');
  server.setNow('2026-12-28T08:13:00');
  assert.equal(server.view().view.robot.trouble, false);
  server.setNow('2026-12-28T08:13:01');
  assert.equal(server.view().view.robot.trouble, true);
});

test('last contact on another day says the day; sending is counted', () => {
  const server = lessons();
  server.batch([server.event(3, '2026-12-28T08:05:00')], 2);
  assert.equal(server.view().view.robot.sending, 2);
  server.setNow('2026-12-29T07:10:00');
  assert.equal(server.view().view.robot.last_contact, '8:10 ngày 28/12');
});

test('the whole morning by hand when the robot is dead, and the report is right', () => {
  const server = classroom({ now: '2026-12-28T06:00:00' });
  const key = server.link();
  server.job();
  server.setNow('2026-12-28T08:00:00');
  assert.deepEqual(statuses(server.teacher('view', key)), Array(4).fill('UNKNOWN'));
  server.teacher('mark', key, { session_id: SANG, student_ids: ['4'], status: 'ABSENT' });
  server.teacher('mark', key, { session_id: SANG, student_ids: ['1', '2', '3'], status: 'PRESENT' });
  server.setNow('2026-12-28T10:35:00');
  server.job();
  server.setNow('2026-12-28T12:35:00');
  server.job();
  assert.equal(server.mail[0].subject, '4A2 sáng 28/12: vắng 1 em');
});

test('a mark reopens a day off; a session the installer cancelled shows as off', () => {
  const server = classroom({ now: '2026-12-28T06:00:00' });
  const key = server.link();
  server.job();
  server.setNow('2026-12-28T10:35:00');
  server.job();
  assert.equal(server.teacher('view', key).view.kind, 'session');
  server.teacher('mark', key, { session_id: SANG, student_ids: ['1'], status: 'PRESENT' });
  assert.deepEqual([server.session('SANG')[7], server.session('SANG')[11]], ['CLOSED', 'PENDING']);

  server.raw('setSessionStatus', server.book, server.raw('allSessions', server.book)[0], 'CANCELLED',
    server.date('2026-12-28T10:40:00'), 'Quản trị', '');
  const { view } = server.teacher('view', key);
  assert.deepEqual([view.kind, view.title], ['off', 'Sáng thứ Hai, 28/12']);
  assert.equal(server.teacher('mark', key, { session_id: SANG, student_ids: ['1'], status: 'PRESENT' }).error,
    'session_cancelled');
});

test('weekend', () => {
  const server = classroom({ now: '2026-12-26T09:00:00' });
  const { view } = server.teacher('view', server.link());
  assert.deepEqual([view.kind, view.title, view.next], ['weekend', 'Thứ Bảy, 26/12', 'thứ Hai']);
});

test('past sessions: newest first, with the names, and correctable', () => {
  const server = lessons();
  server.setNow('2026-12-28T10:35:00');
  server.heartbeat(0);
  server.job();
  assert.deepEqual(server.teacher('history', server.key).sessions, [], 'this morning is still "today"');
  server.setNow('2026-12-28T13:00:00');
  assert.deepEqual(server.teacher('history', server.key).sessions, [
    { session_id: SANG, title: 'Sáng thứ Hai, 28/12', total: 4, missing: ['Phạm Minh Châu', 'Đỗ Quang Dũng'], unknown: 0 }]);
  const { view } = server.mark(['3'], 'PRESENT');
  assert.deepEqual([view.session_id, view.current, view.phase], [SANG, false, 'over']);
  assert.deepEqual(server.teacher('history', server.key).sessions[0].missing, ['Đỗ Quang Dũng']);
});

test('at most 20 past sessions; a new child is not missing before they were added', () => {
  const server = classroom({ now: '2026-12-01T06:00:00' });
  const key = server.link();
  for (let day = 1; day <= 18; day++) {
    if ([5, 6, 12, 13].includes(day)) continue;
    const date = `2026-12-${String(day).padStart(2, '0')}`;
    for (const [open, close] of [['06:30:00', '10:35:00'], ['13:00:00', '16:25:00']]) {
      server.setNow(`${date}T${open}`);
      server.job();
      server.batch([1, 2, 3, 4].map((id) => server.event(id, `${date}T${open}`)), 0);
      server.setNow(`${date}T${close}`);
      server.heartbeat(0);
      server.job();
    }
  }
  server.sheets.Students.appendRow([5, 'Em Mới', '4A2', true, server.date('2026-12-18T11:00:00'), '']);
  server.setNow('2026-12-19T08:00:00');
  const { sessions } = server.teacher('history', key);
  assert.equal(sessions.length, 20);
  assert.deepEqual(sessions.slice(0, 2).map((s) => [s.title, s.total, s.missing]),
    [['Chiều thứ Sáu, 18/12', 5, ['Em Mới']], ['Sáng thứ Sáu, 18/12', 4, []]]);
});

test('a busy server says so and can be asked again', () => {
  const server = lessons();
  server.state.lockFree = false;
  assert.deepEqual([server.mark(['3'], 'EXCUSED').error, server.mark(['3'], 'EXCUSED').retryable], ['busy', true]);
  assert.equal(server.view().ok, true);
});
