// What robots with older software and existing Sheets rely on (v3 behaviour).
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { SECRET, classroom, loadServer } from './google.mjs';

const TOKEN = '0123456789abcdef0123456789abcdef';
const v1Event = {
  event_id: '1760000000-1-12345678', device_id: 'robot-01', token: TOKEN, student_id: 1,
  name: '=Nguyen Van A', class: '10A1', timestamp: '2026-09-15 08:30:00',
  confidence_milli: 720, method: 'FACE',
};
const migrated = () => {
  const server = loadServer({ now: '2026-09-15T08:31:00', properties: { API_TOKEN: TOKEN } });
  server.call('setup');
  server.call('migrateToV2');
  return server;
};

test('a server without a Sheet says so', () => {
  const server = loadServer();
  assert.deepEqual(server.post(v1Event),
    { ok: false, error: 'server_not_configured', retryable: false, api_version: 2 });
  assert.equal(server.post('{broken').error, 'invalid_json');
  assert.equal(server.post('[]').error, 'invalid_body');
  assert.throws(() => server.call('setup'), /Set API_TOKEN/);
});

test('migration creates the six tabs and is repeatable', () => {
  const server = migrated();
  assert.deepEqual(Object.keys(server.sheets),
    ['Attendance', 'Students', 'Classes', 'Sessions', 'Devices', 'AuditLog']);
  assert.deepEqual(['Attendance', 'Sessions', 'Devices'].map((n) => server.sheets[n].rows[0].length),
    [12, 16, 16]);
  assert.equal(JSON.parse(server.get({}).text).configured, true);
  const before = JSON.stringify(server.sheets.Devices.rows);
  server.call('migrateToV2');
  assert.equal(JSON.stringify(server.sheets.Devices.rows), before);
});

test('migration completes older tabs and refuses unknown headers', () => {
  const server = migrated();
  server.sheets.Devices.rows.forEach((row) => row.splice(12));
  server.sheets.Sessions.rows.forEach((row) => row.splice(10));
  server.call('migrateToV2');
  assert.equal(server.sheets.Devices.rows[0][15], 'Consecutive Failures');
  assert.equal(server.sheets.Sessions.rows[0][10], 'Report Email');
  server.sheets.Students.rows[0][0] = 'Unexpected';
  assert.throws(() => server.call('migrateToV2'), /Schema mismatch in sheet Students/);
});

test('v1 check-in: stored once, conflicts refused, formulas made harmless', () => {
  const server = migrated();
  assert.equal(server.post({ ...v1Event, token: 'wrong-token-that-is-long-enough-000' }).error, 'unauthorized');
  assert.deepEqual(server.post(v1Event),
    { ok: true, retryable: false, api_version: 2, duplicate: false, event_id: v1Event.event_id, session_id: '' });
  assert.equal(server.post(v1Event).duplicate, true);
  assert.equal(server.rows('Attendance').length, 1);
  assert.equal(server.rows('Attendance')[0].length, 12);
  assert.equal(server.post({ ...v1Event, student_id: 2 }).error, 'event_conflict');
  assert.equal(server.post({ ...v1Event, event_id: '=x' }).error, 'invalid_schema');
  assert.equal(server.post({ ...v1Event, api_version: 99 }).error, 'unsupported_api_version');
  assert.equal(server.post({ ...v1Event, api_version: 2, type: 'nope' }).error, 'unknown_request_type');
});

test('a busy server asks the robot to try again', () => {
  const server = classroom();
  server.state.lockFree = false;
  const answer = server.heartbeat();
  assert.deepEqual([answer.error, answer.retryable], ['busy', true]);
});

test('heartbeat fills the robot row and echoes its name', () => {
  const server = classroom();
  assert.equal(server.heartbeat(3).device_id, 'robot-01');
  const row = server.rows('Devices')[0];
  assert.deepEqual([row[4], row[5], row[8], row[13]], ['4.0.0', -50, 3, 'ONLINE']);
  assert.notEqual(row[2], SECRET);
  row[1] = false;
  assert.equal(server.heartbeat().error, 'device_disabled');
});

test('a rotated secret replaces the shared one', () => {
  const server = migrated();
  server.post(v1Event);
  Object.assign(server.state.properties, { BOOTSTRAP_DEVICE_ID: 'robot-01', BOOTSTRAP_DEVICE_SECRET: SECRET });
  server.call('provisionDeviceFromProperties');
  assert.equal(server.state.properties.BOOTSTRAP_DEVICE_SECRET, undefined);
  assert.equal(server.post(v1Event).error, 'unauthorized');
  assert.equal(server.post({ ...v1Event, token: SECRET }).duplicate, true);
});

test('session_sync names the running session', () => {
  const server = classroom({ now: '2026-12-28T08:00:00' });
  const ask = { api_version: 2, type: 'session_sync', device_id: 'robot-01', token: SECRET, class: '4A2' };
  assert.equal(server.post(ask).active, false);
  server.job();
  assert.deepEqual(server.post(ask).session, {
    session_id: 'AUTO-4A2-20261228-SANG', class: '4A2', starts_at: '2026-12-27T23:00:00.000Z',
    late_after: '2026-12-28T00:30:00.000Z', ends_at: '2026-12-28T03:30:00.000Z',
  });
});

test('update manifest', () => {
  const server = classroom();
  const ask = { api_version: 2, type: 'ota_manifest', device_id: 'robot-01', token: SECRET, firmware_version: '4.0.0' };
  assert.equal(server.post(ask).available, false);
  Object.assign(server.state.properties, {
    OTA_ENABLED: 'true', OTA_VERSION: '4.0.1', OTA_URL: 'https://example.com/a.bin', OTA_SIZE: '4718592',
    OTA_SHA256: 'ab'.repeat(32),
  });
  const { version, size, sha256 } = server.post(ask);
  assert.deepEqual([version, size, sha256], ['4.0.1', 4718592, 'ab'.repeat(32)]);
  assert.equal(server.post({ ...ask, firmware_version: '4.0.1' }).available, false);
  server.state.properties.OTA_URL = 'http://example.com/a.bin';
  assert.equal(server.post(ask).error, 'ota_manifest_invalid');
});

test('installer login: limited attempts, ends when the password changes', () => {
  const server = classroom();
  const provision = (password) => {
    Object.assign(server.state.properties, { BOOTSTRAP_TEACHER_USERNAME: 'Quản trị', BOOTSTRAP_TEACHER_PASSWORD: password });
    server.call('provisionDashboardAccountFromProperties');
  };
  provision('test-only-password');
  assert.equal(server.state.properties.BOOTSTRAP_TEACHER_PASSWORD, undefined);
  const { token } = server.call('loginDashboard', 'Quản trị', 'test-only-password');
  assert.equal(server.call('requireDashboardAccess', token), 'Quản trị');
  provision('another-password');
  assert.throws(() => server.call('requireDashboardAccess', token), /dashboard_unauthorized/);
  for (let i = 0; i < 5; i++) {
    assert.throws(() => server.call('loginDashboard', 'Quản trị', 'wrong-password'), /login_failed/);
  }
  assert.throws(() => server.call('loginDashboard', 'Quản trị', 'another-password'), /login_limited/);
});
