import assert from 'node:assert/strict';
import { test } from 'node:test';
import { classroom } from './google.mjs';

function office(now = '2026-12-28T08:10:00') {
  const server = classroom({ now: '2026-12-28T06:00:00' });
  server.job();
  Object.assign(server.state.properties, { BOOTSTRAP_TEACHER_USERNAME: 'quantri', BOOTSTRAP_TEACHER_PASSWORD: 'test-only-password' });
  server.call('provisionDashboardAccountFromProperties');
  server.token = server.call('loginDashboard', 'quantri', 'test-only-password').token;
  server.setNow('2026-12-28T07:42:00');
  server.batch([server.event(1, '2026-12-28T07:10:00'), server.event(2, '2026-12-28T07:41:00')], 0);
  server.heartbeat(0);
  server.setNow(now);
  server.admin = (name, ...args) => server.call(name, server.token, ...args);
  return server;
}
const SANG = 'AUTO-4A2-20261228-SANG';

test('every call needs the login', () => {
  const server = office();
  for (const name of ['adminLoad', 'adminCreateLink', 'adminCancelLink', 'adminSaveSettings', 'adminStartSession',
    'adminSetSession', 'adminCsv']) {
    assert.throws(() => server.call(name, 'x'.repeat(72), {}), /dashboard_unauthorized/, name);
  }
});

test('overview: classes, robots, sessions, settings, and no secrets', () => {
  const data = office().admin('adminLoad');
  assert.deepEqual(data.classes, ['4A2']);
  assert.deepEqual(data.robots.map((r) => [r.id, r.online, r.pending, r.version]), [['robot-01', false, 0, '4.0.0']]);
  assert.deepEqual(data.sessions.map((s) => [s.id, s.title, s.status, s.class_id]), [[SANG, 'Sáng thứ Hai, 28/12', 'ACTIVE', '4A2']]);
  assert.deepEqual(data.settings, { email: 'gv@example.com', help_name: '', help_phone: '' });
  assert.doesNotMatch(JSON.stringify(data), /[0-9a-f]{64}/);
});

test('links: shown once, listed by name, cancelled', () => {
  const server = office();
  const made = server.admin('adminCreateLink', { class_id: '4A2', name: 'Điện thoại cô Lan' });
  const key = made.link.split('&k=')[1];
  assert.equal(server.teacher('view', key).ok, true);
  const [listed] = server.admin('adminLoad').links;
  assert.deepEqual([listed.name, listed.class_id, listed.works], ['Điện thoại cô Lan', '4A2', true]);
  assert.equal(server.admin('adminCancelLink', listed.id).links[0].works, false);
  assert.equal(server.teacher('view', key).error, 'link_invalid');
  assert.throws(() => server.admin('adminCreateLink', { class_id: '9Z', name: 'x' }), /class_without_students/);
  assert.throws(() => server.admin('adminCreateLink', { class_id: '4A2', name: '' }), /invalid_schema/);
});

test('settings reach the teacher and the next session', () => {
  const server = office();
  server.admin('adminSaveSettings', { email: 'moi@example.com', help_name: 'anh Hải', help_phone: '0900 000 000' });
  assert.deepEqual(server.teacher('view', server.link()).view.help, { name: 'anh Hải', phone: '0900 000 000' });
  server.setNow('2026-12-28T13:00:00');
  server.job();
  assert.equal(server.session('CHIEU')[10], 'moi@example.com');
  assert.throws(() => server.admin('adminSaveSettings', { email: 'a@b.vn, c@d.vn', help_name: '', help_phone: '' }), /invalid_email/);
  assert.throws(() => server.admin('adminSaveSettings', { email: '', help_name: '', help_phone: 'gọi tôi' }), /invalid_phone/);
  server.admin('adminSaveSettings', { email: '', help_name: '', help_phone: '' });
  assert.equal(server.admin('adminLoad').settings.email, '');
});

test('close and cancel by hand', () => {
  const server = office();
  server.admin('adminSetSession', { id: SANG, status: 'CLOSED' });
  assert.deepEqual([server.session('SANG')[7], server.session('SANG')[11]], ['CLOSED', 'PENDING']);
  assert.throws(() => server.admin('adminSetSession', { id: SANG, status: 'CANCELLED' }), /session_not_active/);
  const other = office();
  other.admin('adminSetSession', { id: SANG, status: 'CANCELLED' });
  other.job();
  assert.equal(other.session('SANG')[7], 'CANCELLED');
  assert.equal(other.teacher('view', other.link()).view.kind, 'off');
});

test('an extra session, for example on a Saturday', () => {
  const server = office('2026-12-26T07:30:00');
  const input = { class_id: '4A2', day: '2026-12-26', period: 'Sáng', starts: '07:00', late: '08:00', ends: '10:00' };
  const { sessions } = server.admin('adminStartSession', input);
  assert.ok(sessions.some((s) => s.title === 'Sáng thứ Bảy, 26/12' && s.status === 'ACTIVE'));
  assert.equal(server.teacher('view', server.link()).view.kind, 'session');
  assert.throws(() => server.admin('adminStartSession', { ...input, starts: '09:00', late: '09:30', ends: '11:00' }), /session_overlap/);
  assert.throws(() => server.admin('adminStartSession', { ...input, late: '06:00' }), /invalid_session_time/);
  assert.throws(() => server.admin('adminStartSession', { ...input, class_id: '9Z' }), /class_without_students/);
});

test('CSV: formulas are harmless', () => {
  const server = office();
  server.sheets.Students.appendRow([5, "'=2+2", '4A2', true, '', '']);
  const { name, csv } = server.admin('adminCsv', SANG);
  assert.equal(name, `${SANG}.csv`);
  assert.match(csv, /"5","'=2\+2","4A2","Vắng không phép"/);
});
