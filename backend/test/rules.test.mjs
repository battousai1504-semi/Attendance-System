// The rules of docs/SPECIFICATION.md section 4, on the one function that
// decides the status of every child.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { loadServer, vn } from './google.mjs';

const server = loadServer();
const at = (time) => server.date(`2026-12-28T${time}`);
const session = { late: at('07:30:00'), ends: at('10:30:00') };
const seen = (student, time, received = time) => ({ student_id: String(student), at: at(time), received: at(received) });
const statuses = ({ now = '08:10:00', events = [seen(9, '07:00:00')], marks = {}, lost = false, students } = {}) =>
  Object.fromEntries(server.raw('childStatuses', {
    students: students || [{ id: '1', name: 'An' }, { id: '9', name: 'Khác' }],
    events, marks, session, lost, now: at(now),
  }).map((child) => [child.id, child.status]));
const mark = (status, time) => ({ 1: { status, at: at(time) } });

test('R1: missing is "not yet" until lessons start, then absent', () => {
  assert.equal(statuses({ now: '07:29:59' })[1], 'NOT_YET');
  assert.equal(statuses({ now: '07:30:00' })[1], 'ABSENT');
});

test('R2: present until 07:30 exactly, late after; the first check-in counts', () => {
  assert.equal(statuses({ events: [seen(1, '07:30:00')] })[1], 'PRESENT');
  assert.equal(statuses({ events: [seen(1, '07:30:01')] })[1], 'LATE');
  assert.equal(statuses({ events: [seen(1, '08:00:00', '08:00:05'), seen(1, '07:10:00', '08:01:00')] })[1], 'PRESENT');
});

test('R3: a check-in that reaches the server after the mark replaces absent and excused', () => {
  const events = [seen(9, '07:00:00'), seen(1, '07:41:00', '07:41:20')];
  assert.equal(statuses({ events, marks: mark('EXCUSED', '07:35:00') })[1], 'LATE');
  assert.equal(statuses({ events, marks: mark('ABSENT', '07:35:00') })[1], 'LATE');
  // Recorded early, but delivered only after the mark (internet cut).
  assert.equal(statuses({ events: [seen(1, '07:10:00', '09:00:00')], marks: mark('ABSENT', '08:00:00') })[1], 'PRESENT');
});

test('R4: other marks stay, and a repeated check-in changes nothing', () => {
  const twice = [seen(1, '07:10:00'), seen(1, '09:00:00')];
  assert.equal(statuses({ events: twice, marks: mark('ABSENT', '08:00:00') })[1], 'ABSENT');
  assert.equal(statuses({ events: twice, marks: mark('EXCUSED', '08:00:00') })[1], 'EXCUSED');
  for (const status of ['PRESENT', 'LATE']) {
    assert.equal(statuses({ events: [seen(1, '09:00:00')], marks: mark(status, '08:00:00') })[1], status);
    assert.equal(statuses({ marks: mark(status, '08:00:00') })[1], status);
  }
});

test('R10: unknown when the robot was lost before lessons or nobody checked in', () => {
  assert.equal(statuses({ lost: true })[1], 'UNKNOWN');
  assert.equal(statuses({ lost: true })[9], 'PRESENT');
  assert.equal(statuses({ events: [] })[1], 'UNKNOWN');
  assert.equal(statuses({ lost: true, now: '07:10:00' })[1], 'NOT_YET');
  assert.equal(statuses({ lost: true, marks: mark('ABSENT', '08:00:00') })[1], 'ABSENT');
});

test('a child added after the session is not counted in it', () => {
  const students = [{ id: '1', name: 'Mới', created: at('11:00:00') }, { id: '9', name: 'Khác', created: null }];
  assert.deepEqual(Object.keys(statuses({ students })), ['9']);
});

test('keeps what the robot saw beside the mark, for "Bấm nhầm, sửa lại"', () => {
  const [child] = server.raw('childStatuses', {
    students: [{ id: '1', name: 'An' }], events: [seen(1, '07:41:00')], marks: mark('EXCUSED', '08:00:00'),
    session, lost: false, now: at('08:10:00'),
  });
  assert.deepEqual([child.status, child.seen, child.marked, child.at.getTime()],
    ['EXCUSED', 'LATE', true, vn('2026-12-28T07:41:00')]);
});
