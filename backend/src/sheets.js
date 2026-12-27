/* The spreadsheet: its tabs, columns and migration. Columns never change:
 * robots and Sheets already in use depend on them. */

const SHEET_NAME = 'Attendance';
const SCHEMA_VERSION = '2';
const HEADERS = [
  'Received At',
  'Event ID',
  'Device ID',
  'Student ID',
  'Name',
  'Class',
  'Device Timestamp',
  'Confidence (milli)',
  'Method',
];
const V2_SCHEMAS = {
  Attendance: HEADERS.concat([
    'Session ID', 'Firmware Version', 'API Version',
  ]),
  Students: [
    'Student ID', 'Name', 'Class', 'Active', 'Created At', 'Updated At',
  ],
  Classes: [
    'Class ID', 'Display Name', 'Active', 'Created At', 'Updated At',
  ],
  Sessions: [
    'Session ID', 'Class ID', 'Date', 'Period', 'Starts At', 'Late After',
    'Ends At', 'Status', 'Device ID', 'Created At', 'Report Email',
    'Report Status', 'Report Sent At', 'Report Error', 'Report Attempts',
    'Report Next Retry At',
  ],
  Devices: [
    'Device ID', 'Enabled', 'Secret Hash', 'Last Seen', 'Firmware Version',
    'RSSI', 'Free Heap', 'Free PSRAM', 'Pending Events', 'Uptime (s)',
    'Last Error', 'Updated At', 'Secret Rotated At', 'Status',
    'Sync Latency (ms)', 'Consecutive Failures',
  ],
  AuditLog: [
    'Timestamp', 'Actor', 'Action', 'Entity Type', 'Entity ID', 'Before JSON',
    'After JSON', 'Reason',
  ],
};

function getConfiguredSpreadsheet() {
  const properties = PropertiesService.getScriptProperties();
  const spreadsheetId = properties.getProperty('SPREADSHEET_ID');
  const spreadsheet = spreadsheetId
    ? SpreadsheetApp.openById(spreadsheetId)
    : SpreadsheetApp.getActiveSpreadsheet();
  if (!spreadsheet) throw new Error('Set SPREADSHEET_ID in Script Properties');
  return spreadsheet;
}

function getAttendanceSheet() {
  const spreadsheet = getConfiguredSpreadsheet();
  let sheet = spreadsheet.getSheetByName(SHEET_NAME);
  if (!sheet) sheet = spreadsheet.insertSheet(SHEET_NAME);
  if (sheet.getLastRow() === 0) {
    sheet.appendRow(HEADERS);
    sheet.setFrozenRows(1);
    sheet.getRange(1, 1, 1, HEADERS.length).setFontWeight('bold');
  } else {
    const actual = sheet.getRange(1, 1, 1, HEADERS.length).getValues()[0];
    if (HEADERS.some((header, index) => actual[index] !== header)) {
      throw new Error('Attendance sheet headers do not match the expected schema');
    }
  }
  return sheet;
}

function planV2Sheet(spreadsheet, sheetName, expectedHeaders) {
  const sheet = spreadsheet.getSheetByName(sheetName);
  if (!sheet) return {sheet_name: sheetName, action: 'create', prefix: 0};
  if (sheet.getLastRow() === 0) {
    return {sheet_name: sheetName, action: 'initialize', prefix: 0};
  }

  const lastColumn = sheet.getLastColumn();
  const actual = sheet.getRange(1, 1, 1, lastColumn).getValues()[0];
  const allowedPrefixLengths = sheetName === SHEET_NAME ? [HEADERS.length] :
    (sheetName === 'Devices' ? [12, 13] :
      (sheetName === 'Sessions' ? [10] : []));
  const allowedPrefixLength = allowedPrefixLengths.find((length) => {
    return lastColumn === length && expectedHeaders.slice(0, length)
      .every((header, index) => actual[index] === header);
  });
  if (allowedPrefixLength !== undefined) {
    return {
      sheet_name: sheetName,
      action: 'append_headers',
      prefix: allowedPrefixLength,
    };
  }
  if (lastColumn !== expectedHeaders.length ||
      expectedHeaders.some((header, index) => actual[index] !== header)) {
    throw new Error('Schema mismatch in sheet ' + sheetName);
  }
  return {sheet_name: sheetName, action: 'ready', prefix: lastColumn};
}

function applyV2SheetPlan(spreadsheet, plan, expectedHeaders) {
  let sheet = spreadsheet.getSheetByName(plan.sheet_name);
  if (plan.action === 'create') sheet = spreadsheet.insertSheet(plan.sheet_name);
  if (plan.action === 'create' || plan.action === 'initialize') {
    sheet.appendRow(expectedHeaders);
    sheet.setFrozenRows(1);
    sheet.getRange(1, 1, 1, expectedHeaders.length).setFontWeight('bold');
  } else if (plan.action === 'append_headers') {
    const appended = expectedHeaders.slice(plan.prefix);
    sheet.getRange(1, plan.prefix + 1, 1, appended.length)
      .setValues([appended])
      .setFontWeight('bold');
  }
}

/** The Sheet reads the times it is given in its own time zone. Changing that
 * later would move every time already stored, so only an unused Sheet is. */
function requireSchoolTimeZone(spreadsheet) {
  // Google has several names for the same clock, such as Asia/Bangkok.
  const clock = (zone) => Utilities.formatDate(new Date(), zone, 'yyyy-MM-dd HH:mm');
  if (clock(spreadsheet.getSpreadsheetTimeZone()) === clock(SCHOOL_TIME_ZONE)) return;
  const used = Object.keys(V2_SCHEMAS).some((name) => {
    const sheet = spreadsheet.getSheetByName(name);
    return sheet && sheet.getLastRow() > 1;
  });
  if (used) throw new Error('The Sheet has another time zone than the school; see backend/README.md');
  spreadsheet.setSpreadsheetTimeZone(SCHOOL_TIME_ZONE);
}

function migrateToV2() {
  const lock = LockService.getScriptLock();
  if (!lock.tryLock(30000)) throw new Error('Could not acquire migration lock');
  try {
    const spreadsheet = getConfiguredSpreadsheet();
    requireSchoolTimeZone(spreadsheet);
    const plans = Object.keys(V2_SCHEMAS).map((sheetName) => {
      return planV2Sheet(spreadsheet, sheetName, V2_SCHEMAS[sheetName]);
    });
    plans.forEach((plan) => {
      applyV2SheetPlan(spreadsheet, plan, V2_SCHEMAS[plan.sheet_name]);
    });
    const repairedSessionIds = normalizeSessionIdColumn(
      spreadsheet.getSheetByName('Sessions'),
    );
    const repairedAttendanceSessionIds = normalizeAttendanceSessionIds(
      spreadsheet.getSheetByName('Attendance'),
    );
    const properties = PropertiesService.getScriptProperties();
    properties.setProperty('SCHEMA_VERSION', SCHEMA_VERSION);
    if (!properties.getProperty('ALLOW_LEGACY_TOKEN')) {
      properties.setProperty('ALLOW_LEGACY_TOKEN', 'true');
    }
    SpreadsheetApp.flush();
    const result = {
      ok: true,
      schema_version: SCHEMA_VERSION,
      sheets: Object.keys(V2_SCHEMAS),
      repaired_session_ids: repairedSessionIds,
      repaired_attendance_session_ids: repairedAttendanceSessionIds,
    };
    console.log(JSON.stringify(result));
    return result;
  } finally {
    lock.releaseLock();
  }
}

function v2SheetsReady() {
  if (PropertiesService.getScriptProperties().getProperty('SCHEMA_VERSION') !==
      SCHEMA_VERSION) return false;
  const spreadsheet = getConfiguredSpreadsheet();
  return Object.keys(V2_SCHEMAS).every((sheetName) => {
    try {
      return planV2Sheet(spreadsheet, sheetName, V2_SCHEMAS[sheetName]).action === 'ready';
    } catch (error) {
      return false;
    }
  });
}

function requireV2Schema() {
  const version = PropertiesService.getScriptProperties().getProperty('SCHEMA_VERSION');
  if (version !== SCHEMA_VERSION) throw new ApiError('server_not_configured', false);
}

function setup() {
  const token = PropertiesService.getScriptProperties().getProperty('API_TOKEN') || '';
  if (token.length < 32) {
    throw new Error('Set API_TOKEN in Script Properties (at least 32 characters)');
  }
  getAttendanceSheet();
  SpreadsheetApp.flush();
  const result = {ok: true, api_version: API_VERSION, sheet: SHEET_NAME};
  console.log(JSON.stringify(result));
  return result;
}

function findExactRow(sheet, column, value) {
  if (!sheet || sheet.getLastRow() < 2) return 0;
  const match = sheet.getRange(2, column, sheet.getLastRow() - 1, 1)
    .createTextFinder(String(value))
    .matchEntireCell(true)
    .findNext();
  return match ? match.getRow() : 0;
}

function allDataRows(sheet, width) {
  if (!sheet || sheet.getLastRow() < 2) return [];
  return sheet.getRange(2, 1, sheet.getLastRow() - 1, width).getValues();
}

function canonicalSessionId(value) {
  if (value instanceof Date && !isNaN(value.getTime())) {
    return Utilities.formatDate(value, 'Asia/Ho_Chi_Minh', 'ddMMyyyy');
  }
  return String(value == null ? '' : value).replace(/^'/, '').trim();
}

function findSessionRow(sheet, sessionId) {
  if (!sheet || sheet.getLastRow() < 2) return 0;
  const expected = canonicalSessionId(sessionId);
  const values = sheet.getRange(2, 1, sheet.getLastRow() - 1, 1).getValues();
  for (let index = 0; index < values.length; index++) {
    if (canonicalSessionId(values[index][0]) === expected) return index + 2;
  }
  return 0;
}

function normalizeSessionIdColumn(sheet) {
  if (!sheet || sheet.getLastRow() < 2) return 0;
  const range = sheet.getRange(2, 1, sheet.getLastRow() - 1, 1);
  const values = range.getValues();
  const seen = {};
  let repaired = 0;
  values.forEach((row) => {
    const original = row[0];
    const sessionId = canonicalSessionId(original);
    if (!sessionId || !/^[A-Za-z0-9._:-]+$/.test(sessionId)) {
      throw new Error('Invalid Session ID in Sessions sheet: ' + String(original));
    }
    if (seen[sessionId]) throw new Error('Duplicate Session ID: ' + sessionId);
    seen[sessionId] = true;
    if (original instanceof Date || String(original) !== sessionId) repaired++;
    row[0] = sessionId;
  });
  range.setNumberFormat('@').setValues(values);
  return repaired;
}

function normalizeAttendanceSessionIds(sheet) {
  if (!sheet || sheet.getLastRow() < 2) return 0;
  const range = sheet.getRange(2, 10, sheet.getLastRow() - 1, 1);
  const values = range.getValues();
  let repaired = 0;
  values.forEach((row) => {
    if (row[0] === '') return;
    const original = row[0];
    const sessionId = canonicalSessionId(original);
    if (original instanceof Date || String(original) !== sessionId) repaired++;
    row[0] = sessionId;
  });
  range.setNumberFormat('@').setValues(values);
  return repaired;
}

function appendSessionRow(sheet, values) {
  const rowNumber = sheet.getLastRow() + 1;
  const sessionId = canonicalSessionId(values[0]);
  sheet.getRange(rowNumber, 1).setNumberFormat('@').setValue(sessionId);
  sheet.getRange(rowNumber, 2, 1, values.length - 1)
    .setValues([values.slice(1)]);
  return rowNumber;
}

function appendAuditRow(sheet, values) {
  const rowNumber = sheet.getLastRow() + 1;
  sheet.getRange(rowNumber, 5).setNumberFormat('@');
  sheet.getRange(rowNumber, 1, 1, values.length).setValues([values]);
  return rowNumber;
}
