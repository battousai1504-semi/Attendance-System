const assert = require('assert');
const fs = require('fs');
const path = require('path');
const vm = require('vm');

const sourcePath = path.join(__dirname, '..', '..', 'firmware', 'main',
                             'enroll_server.c');
const source = fs.readFileSync(sourcePath, 'utf8');
const html = fs.readFileSync(path.join(__dirname, '..', '..', 'firmware',
  'main', 'portal_config.html'), 'utf8');
const enrollHtml = fs.readFileSync(path.join(__dirname, '..', '..', 'firmware',
  'main', 'portal_enroll.html'), 'utf8');
// Regression: /done and /config/status overflowed the default 4 KiB stack.
const stackMatch = source.match(/cfg\.stack_size\s*=\s*(\d+)/);
assert(stackMatch && Number(stackMatch[1]) >= 8192,
  'maintenance httpd needs >= 8 KiB stack for device_config_load handlers');
assert(html.startsWith('<!DOCTYPE html>'));
assert(enrollHtml.startsWith('<!DOCTYPE html>'));
assert(enrollHtml.includes('/enroll'));
assert(enrollHtml.includes('student-voice-roster.json'));
assert(html.includes('/config/test-and-save'));
assert(html.includes('/config/job'));
assert(html.includes('/config/restart'));
assert(html.includes('/config/rollback'));
assert(html.includes('/config/reset'));
assert(html.includes('/audio/status'));
assert(html.includes('/audio/config'));
assert(html.includes('/audio/test'));
assert(!html.includes('audioVolume'));
assert(html.includes('Âm lượng mặc định 30/30'));
assert(html.includes('Cài đặt kỹ thuật'));
assert(html.includes('Quét Wi-Fi 2,4 GHz'));
assert(!html.includes('localStorage'));
assert(!html.includes('innerHTML'));
assert(!/fetch\([^)]*(password|secret)/i.test(html));

const scriptMatch = html.match(/<script>([\s\S]*?)<\/script>/);
assert(scriptMatch, 'inline portal script not found');
new vm.Script(scriptMatch[1], {filename: 'maintenance-portal-inline.js'});
const enrollScript = enrollHtml.match(/<script>([\s\S]*?)<\/script>/);
assert(enrollScript, 'enrollment portal script not found');
new vm.Script(enrollScript[1], {filename: 'enrollment-portal-inline.js'});
assert(source.includes('portal_config_html_start'));
assert(source.includes('portal_enroll_html_start'));

assert(source.includes('device_config_save(&s_config_job_candidate'));
assert(source.includes('test_candidate_config(&s_config_job_candidate)'));
assert(source.indexOf('test_candidate_config(&s_config_job_candidate)') <
       source.indexOf('device_config_save(&s_config_job_candidate'));
async function testConfigRequestRecovery() {
  const elements = new Map();
  const element = (id) => {
    if (!elements.has(id)) {
      elements.set(id, {
        textContent: '', className: '', value: '', disabled: false,
        checked: true, style: {}, open: false,
      });
    }
    return elements.get(id);
  };
  const timers = [];
  let jobState = 'idle';
  let postCount = 0;
  const browser = vm.createContext({
    TypeError,
    URLSearchParams,
    FormData: class { *[Symbol.iterator]() { yield ['ssid', 'HP coffee']; } },
    document: {
      getElementById: element,
      querySelector: () => element('password'),
      createElement: () => ({}),
    },
    setTimeout: (callback) => timers.push(callback),
    fetch: async (url) => {
      if (url === '/config/test-and-save') {
        postCount++;
        throw new TypeError('Failed to fetch');
      }
      const value = url === '/config/status'
        ? {ok: true, configured: true, ssid: 'old-network', device_id: 'robot-01'}
        : url === '/config/job'
          ? {ok: true, state: jobState, error: ''}
          : {ok: true, enabled: true, initialized: true,
             module_responding: true, dropped_events: 0};
      return {ok: true, json: async () => value};
    },
  });
  vm.runInContext(scriptMatch[1], browser);
  await new Promise(setImmediate);
  await element('configForm').onsubmit({preventDefault() {}, target: {}});
  assert.strictEqual(element('saveBtn').disabled, true);
  assert.match(element('status').textContent, /Đang kiểm tra robot đã nhận/);
  assert.strictEqual(postCount, 1);
  jobState = 'saved';
  timers.shift()();
  await new Promise(setImmediate);
  assert.strictEqual(element('saveBtn').disabled, false);
  assert.match(element('status').textContent, /Đã kiểm tra và lưu/);
  assert.strictEqual(element('restartBtn').style.display, 'block');
  assert.strictEqual(postCount, 1, 'lost response must not resubmit config');

  jobState = 'idle';
  await element('configForm').onsubmit({preventDefault() {}, target: {}});
  assert.strictEqual(element('restartBtn').style.display, 'none');
  for (let check = 0; check < 4; check++) {
    timers.shift()();
    await new Promise(setImmediate);
  }
  assert.strictEqual(element('saveBtn').disabled, false);
  assert.match(element('status').textContent, /Robot chưa nhận yêu cầu/);
  assert.strictEqual(postCount, 2, 'status polling must not resubmit config');
}

assert(source.includes('handler_roster_upload'));
assert(source.includes('roster_locked_faces_enrolled'));
assert(source.indexOf('face_engine_get_enrolled_count() != 0') <
       source.indexOf('class_roster_replace(body'),
       'roster replacement must be refused while faces are enrolled');
assert(!enrollHtml.includes('innerHTML'));

async function testRosterEnrollment() {
  const elements = new Map();
  const element = (id) => {
    if (!elements.has(id)) {
      elements.set(id, {
        textContent: '', className: '', value: '', disabled: false,
        style: {}, open: false, files: [], children: [],
        appendChild(child) { this.children.push(child); },
        set textContent(value) { this._text = value; if (value === '') this.children = []; },
        get textContent() { return this._text || ''; },
      });
    }
    return elements.get(id);
  };
  const roster = [
    {id: 1, name: 'Lý Văn Tèo', class: '5A1', enrolled: false},
    {id: 2, name: 'Vũ Đình Mẫu', class: '5A1', enrolled: false},
    {id: 3, name: 'Nguyễn Thị Ánh', class: '5A1', enrolled: false},
  ];
  const enrollBodies = [];
  let undoCount = 0;
  const browser = vm.createContext({
    Set, Promise, encodeURIComponent,
    confirm: () => true,
    prompt: () => null,
    document: {
      getElementById: element,
      createElement: () => ({textContent: '', className: ''}),
    },
    fetch: async (url, options) => {
      let value;
      if (url === '/students') {
        const enrolled = roster.filter((s) => s.enrolled);
        value = {ok: true, students: enrolled, count: enrolled.length,
                 face_count: enrolled.length, consistent: true, capacity: 50};
      } else if (url === '/roster') {
        const done = roster.filter((s) => s.enrolled).length;
        value = {ok: true, students: roster.map((s) => Object.assign({}, s)),
                 count: roster.length, enrolled_count: done,
                 face_count: done, locked: done > 0};
      } else if (url === '/enroll') {
        enrollBodies.push(options.body);
        const id = Number(/student_id=(\d+)/.exec(options.body)[1]);
        roster.find((s) => s.id === id).enrolled = true;
        value = {ok: true, face_id: enrollBodies.length, student_id: id};
      } else if (url === '/undo') {
        undoCount++;
        roster.find((s) => s.id === 3).enrolled = false;
        value = {ok: true, removed_id: 2, count: 1};
      }
      return {ok: true, json: async () => value};
    },
  });
  vm.runInContext(enrollScript[1], browser);
  await new Promise(setImmediate);
  await new Promise(setImmediate);
  assert.strictEqual(element('rosterMode').style.display, 'block');
  assert.strictEqual(element('manualMode').style.display, 'none');
  assert.match(element('nextName').textContent, /STT 1 · Lý Văn Tèo/);

  // STT 1 absent: skip to STT 2, enroll it, then STT 3.
  vm.runInContext('skipSelected()', browser);
  assert.match(element('nextName').textContent, /STT 2/);
  await vm.runInContext('enrollSelected()', browser);
  assert.deepStrictEqual(enrollBodies, ['student_id=2']);
  assert.match(element('nextName').textContent, /STT 3/);
  await vm.runInContext('enrollSelected()', browser);
  assert.deepStrictEqual(enrollBodies, ['student_id=2', 'student_id=3']);
  assert.match(element('nextLabel').textContent, /bỏ qua/);
  assert.strictEqual(element('rosterEnrollBtn').disabled, true);

  // Undo re-selects the student whose face was just removed.
  await vm.runInContext('undoLast()', browser);
  assert.strictEqual(undoCount, 1);
  assert.match(element('nextName').textContent, /STT 3/);
  await vm.runInContext('enrollSelected()', browser);

  // The skipped student can be enrolled later from the list.
  const items = element('rosterList').children;
  assert.strictEqual(items.length, 3);
  items[0].onclick();
  assert.match(element('nextName').textContent, /STT 1/);
  await vm.runInContext('enrollSelected()', browser);
  assert.strictEqual(enrollBodies[enrollBodies.length - 1], 'student_id=1');
  assert.match(element('nextName').textContent, /đủ cả lớp/);
  assert.strictEqual(element('count').textContent, 3);
}

testConfigRequestRecovery()
  .then(testRosterEnrollment)
  .then(() => console.log('Maintenance portal HTML tests: PASS'))
  .catch((error) => { console.error(error); process.exitCode = 1; });
