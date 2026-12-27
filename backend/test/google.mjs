// A small stand-in for Google Apps Script that runs the built Code.gs with a
// movable clock. Like the real Sheets, it turns text that looks like a date
// into a date unless the cell is formatted as text.
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import vm from 'node:vm';
import { fileURLToPath } from 'node:url';
import { build } from '../build.mjs';

const OFFSETS = { 'Asia/Ho_Chi_Minh': '+07:00', 'Asia/Bangkok': '+07:00', 'America/Los_Angeles': '-08:00' };
export const vn = (text) => Date.parse(`${text}+07:00`);

class FakeSheet {
  constructor(name, google) {
    this.name = name;
    this.google = google;
    this.rows = [];
    this.textColumns = new Set();
    this.writes = 0;
  }
  getName() { return this.name; }
  getLastRow() { return this.rows.length; }
  getLastColumn() { return this.rows.reduce((most, row) => Math.max(most, row.length), 0); }
  setFrozenRows() {}
  appendRow(row) { this.getRange(this.rows.length + 1, 1, 1, row.length).setValues([row]); }
  store(row, column, value) {
    this.google.changed();
    while (this.rows.length < row) this.rows.push([]);
    let stored = value;
    if (typeof value === 'string' && !this.textColumns.has(column)) {
      if (value.startsWith("'")) stored = value.slice(1);
      const date = /^(\d{4}-\d{2}-\d{2})(?: (\d{2}:\d{2}:\d{2}))?$/.exec(stored);
      if (date && row > 1) stored = new this.google.Date(`${date[1]}T${date[2] || '00:00:00'}${OFFSETS[this.google.zone]}`);
    }
    this.rows[row - 1][column - 1] = stored;
  }
  getRange(row, column, rowCount = 1, columnCount = 1) {
    const sheet = this;
    if (rowCount < 1 || columnCount < 1) throw new Error('empty range');
    const range = {
      setFontWeight: () => range,
      setNumberFormat(format) {
        for (let i = 0; i < columnCount; i++) {
          if (format === '@') sheet.textColumns.add(column + i);
        }
        return range;
      },
      setValue(value) { sheet.writes++; sheet.store(row, column, value); return range; },
      setValues(values) {
        sheet.writes++;
        if (values.length !== rowCount || values.some((v) => v.length !== columnCount)) {
          throw new Error(`setValues size mismatch in ${sheet.name}`);
        }
        values.forEach((line, i) => line.forEach((value, j) => sheet.store(row + i, column + j, value)));
        return range;
      },
      getValues: () => Array.from({ length: rowCount }, (_, i) =>
        Array.from({ length: columnCount }, (_, j) => sheet.rows[row - 1 + i]?.[column - 1 + j] ?? '')),
      createTextFinder: (value) => ({
        matchEntireCell() { return this; },
        findNext() {
          for (let i = row - 1; i < row - 1 + rowCount; i++) {
            if (String(sheet.rows[i]?.[column - 1]) === String(value)) return { getRow: () => i + 1 };
          }
          return null;
        },
      }),
    };
    return range;
  }
}

const loaded = {};
function source() {
  if (!loaded.code) {
    const here = path.dirname(fileURLToPath(import.meta.url));
    loaded.code = fs.readFileSync(path.join(build(path.join(here, '../../build/backend')), 'Code.gs'), 'utf8');
  }
  return loaded.code;
}

export function loadServer({ now = '2026-12-28T06:10:00', properties = {}, sheets = {}, zone = 'Asia/Ho_Chi_Minh' } = {}) {
  let clock = vn(now);
  class ServerDate extends Date {
    constructor(...args) { super(...(args.length ? args : [clock])); }
    static now() { return clock; }
  }
  const google = { Date: ServerDate, zone };
  const state = {
    sheets, mail: [], triggers: [], cache: new Map(), properties: { ...properties },
    lockFree: true, locks: 0, mailFails: false, unsaved: 0, savedAtRelease: true,
    url: 'https://script.google.com/macros/s/AKfycbTESTdeployment_id-0123456789/exec',
  };
  const book = {
    getSheetByName: (name) => state.sheets[name] || null,
    getSpreadsheetTimeZone: () => google.zone,
    setSpreadsheetTimeZone(name) { google.zone = name; },
    insertSheet: (name) => (state.sheets[name] = new FakeSheet(name, google)),
  };
  google.changed = () => { state.unsaved++; };
  const propertiesApi = {
    getProperty: (key) => state.properties[key] ?? null,
    setProperty(key, value) { state.properties[key] = String(value); return this; },
    deleteProperty(key) { delete state.properties[key]; return this; },
  };
  const context = vm.createContext({
    console: { log() {}, error() {} },
    Date: ServerDate,
    ContentService: {
      MimeType: { JSON: 'application/json' },
      createTextOutput: (text) => ({ text, setMimeType() { return this; } }),
    },
    HtmlService: {
      createHtmlOutputFromFile: (fileName) => ({
        fileName, setTitle() { return this; }, addMetaTag() { return this; },
      }),
    },
    ScriptApp: {
      getProjectTriggers: () => state.triggers.slice(),
      deleteTrigger: (trigger) => { state.triggers = state.triggers.filter((t) => t !== trigger); },
      newTrigger: (handler) => ({
        timeBased() { return this; },
        everyMinutes(minutes) { this.minutes = minutes; return this; },
        create() { state.triggers.push({ minutes: this.minutes, getHandlerFunction: () => handler }); },
      }),
      getService: () => ({ getUrl: () => state.url }),
    },
    MailApp: {
      getRemainingDailyQuota: () => 100,
      sendEmail(message) {
        if (state.mailFails) throw new Error('Temporary mail failure');
        state.mail.push(message);
      },
    },
    PropertiesService: { getScriptProperties: () => propertiesApi },
    CacheService: {
      getScriptCache: () => ({
        get: (key) => state.cache.get(key) || null,
        put: (key, value) => state.cache.set(key, String(value)),
        remove: (key) => state.cache.delete(key),
      }),
    },
    SpreadsheetApp: {
      getActiveSpreadsheet: () => book,
      openById: () => book,
      flush() { state.unsaved = 0; },
    },
    LockService: {
      getScriptLock: () => ({
        tryLock() { state.locks++; return state.lockFree; },
        releaseLock() { state.savedAtRelease = state.unsaved === 0; },
      }),
    },
    Utilities: {
      DigestAlgorithm: { SHA_256: 'sha256' },
      Charset: { UTF_8: 'utf8' },
      newBlob: (body, contentType, name) => ({ body, contentType, name }),
      getUuid: () => crypto.randomUUID(),
      computeDigest: (algorithm, value) => [...crypto.createHash(algorithm).update(String(value)).digest()]
        .map((byte) => (byte > 127 ? byte - 256 : byte)),
      formatDate(value, timeZone, format) {
        const part = Object.fromEntries(new Intl.DateTimeFormat('en-CA', {
          timeZone, year: 'numeric', month: '2-digit', day: '2-digit', hour: '2-digit',
          minute: '2-digit', second: '2-digit', hourCycle: 'h23',
        }).formatToParts(value).map((p) => [p.type, p.value]));
        const fields = { yyyy: part.year, MM: part.month, M: +part.month, dd: part.day, d: +part.day,
          HH: part.hour, H: +part.hour, mm: part.minute, ss: part.second };
        return format.replace(/yyyy|MM|M|dd|d|HH|H|mm|ss/g, (key) => fields[key]);
      },
    },
  });
  vm.runInContext(source(), context, { filename: 'Code.gs' });

  const plain = (value) => (value === undefined ? undefined : JSON.parse(JSON.stringify(value)));
  const server = {
    state,
    context,
    book,
    get sheets() { return state.sheets; },
    get mail() { return state.mail; },
    setNow(text) { clock = vn(text); },
    now: () => clock,
    date: (text) => new ServerDate(vn(text)),
    call: (name, ...args) => plain(vm.runInContext(name, context)(...args)),
    raw: (name, ...args) => vm.runInContext(name, context)(...args),
    post: (payload) => JSON.parse(context.doPost({
      postData: { contents: typeof payload === 'string' ? payload : JSON.stringify(payload) },
    }).text),
    get: (parameter) => context.doGet({ parameter }),
    rows: (name) => state.sheets[name].rows.slice(1),
  };
  return server;
}

export const SECRET = 'abcdef0123456789abcdef0123456789';
const PUPILS = ['Trần Văn An', 'Lê Thị Bình', 'Phạm Minh Châu', 'Đỗ Quang Dũng'];

/** A migrated Sheet with one robot and class 4A2, ready at the given time. */
export function classroom({ now, zone, pupils = PUPILS, properties = {} } = {}) {
  const server = loadServer({ now, zone, properties: { REPORT_EMAIL: 'gv@example.com', ...properties } });
  server.call('migrateToV2');
  server.state.properties.ALLOW_LEGACY_TOKEN = 'false';
  server.state.properties.BOOTSTRAP_DEVICE_ID = 'robot-01';
  server.state.properties.BOOTSTRAP_DEVICE_SECRET = SECRET;
  server.call('provisionDeviceFromProperties');
  pupils.forEach((name, i) => server.sheets.Students.appendRow([i + 1, name, '4A2', true, '', '']));

  let next = 1;
  server.event = (student, at, extra = {}) => ({
    event_id: `${vn(at) / 1000}-${student}-${String(next++).padStart(8, '0')}`,
    student_id: student, name: pupils[student - 1] || 'Khác', class: '4A2',
    timestamp: at.replace('T', ' '), confidence_milli: 720, method: 'FACE', ...extra,
  });
  const identity = { api_version: 2, device_id: 'robot-01', token: SECRET, firmware_version: '4.0.0' };
  server.checkIn = (student, at, extra) => server.post({
    ...identity, type: 'attendance', session_id: '', ...server.event(student, at, extra),
  });
  server.batch = (events, pending = 0) => server.post({
    ...identity, type: 'attendance_batch', events, pending_events: pending,
  });
  // By default the robot has been switched on for days.
  server.heartbeat = (pending = 0, uptime = 1000000) => server.post({
    ...identity, type: 'heartbeat', uptime_seconds: uptime, rssi: -50, free_heap: 1, free_psram: 1,
    pending_events: pending, last_error: '',
  });
  server.link = (classId = '4A2') => server.call('createTeacherLink', server.book, classId, 'Điện thoại cô Lan',
    server.date('2026-12-01T08:00:00')).split('&k=')[1];
  server.teacher = (type, key, extra = {}) => server.post({ type: `teacher_${type}`, key, ...extra });
  server.job = () => server.call('closeExpiredSessions');
  server.session = (code, day = '20261228') =>
    server.rows('Sessions').find((row) => row[0] === `AUTO-4A2-${day}-${code}`);
  return server;
}
