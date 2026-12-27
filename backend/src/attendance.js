/* Check-ins from the robots, one at a time (v3) or in groups (v4). */

const BATCH_MAX = 20;

function readEvent(payload) {
  if (!payload || typeof payload !== 'object') throw new ApiError('invalid_schema', false);
  const event = {
    event_id: requiredText(payload, 'event_id', 64),
    student_id: integerField(payload, 'student_id', 1, 65535),
    name: requiredText(payload, 'name', 64),
    class_id: optionalText(payload, 'class', 32),
    timestamp: requiredText(payload, 'timestamp', 32),
    confidence: integerField(payload, 'confidence_milli', 0, 1000),
    method: requiredText(payload, 'method', 16),
  };
  if (!/^[A-Za-z0-9._:-]+$/.test(event.event_id) || event.method !== 'FACE') {
    throw new ApiError('invalid_schema', false);
  }
  event.at = parseDeviceTimestamp(event.timestamp);
  return event;
}

function isSameEvent(row, event, deviceId) {
  return String(row[2]) === deviceId && Number(row[3]) === event.student_id &&
    plainCell(row[4]) === event.name && plainCell(row[5]) === event.class_id &&
    normalizedDeviceTimestamp(row[6]) === event.timestamp && String(row[8]) === event.method;
}

/** Finds the session of a check-in and reopens it if it was taken for a day
 * off. Without a match the check-in is stored without a session. */
function sessionOfEvent(book, sessions, event, deviceId, now) {
  if (!event.class_id) return '';
  const covering = sessions.filter((session) =>
    sessionCovers(session, event.class_id, deviceId, event.at));
  const matches = covering.filter(isOpenOrClosed);
  if (matches.length > 1) throw new ApiError('session_conflict', false);
  if (matches.length === 1) return matches[0].id;
  const cancelled = covering.filter((session) => session.status === 'CANCELLED');
  if (cancelled.length === 0) return '';
  const audit = allDataRows(book.getSheetByName('AuditLog'), V2_SCHEMAS.AuditLog.length);
  const dayOff = cancelled.find((session) => isDayOff(audit, session));
  if (!dayOff) return '';
  reopenDayOff(book, dayOff, now, 'Điểm danh đến trễ do mất mạng');
  return dayOff.id;
}

function attendanceRow(event, auth, sessionId, firmwareVersion, requestVersion, now) {
  return [
    now, event.event_id, auth.device_id, event.student_id, safeSheetText(event.name),
    safeSheetText(event.class_id), event.timestamp, event.confidence, event.method,
    safeSheetText(sessionId), safeSheetText(firmwareVersion), requestVersion,
  ];
}

function appendAttendance(sheet, rows) {
  const first = sheet.getLastRow() + 1;
  sheet.getRange(first, 10, rows.length, 1).setNumberFormat('@');
  sheet.getRange(first, 1, rows.length, rows[0].length).setValues(rows);
}

function handleAttendance(payload, auth, book, requestVersion) {
  const event = readEvent(payload);
  const firmwareVersion = optionalText(payload, 'firmware_version', 32);
  const requestedSession = optionalText(payload, 'session_id', 64);
  // How many more are waiting is unknown until the next heartbeat.
  const deviceValues = {pending_events: ''};
  if (firmwareVersion) deviceValues.firmware_version = firmwareVersion;
  const sheet = book.getSheetByName(SHEET_NAME);
  const existingRow = findExactRow(sheet, 2, event.event_id);
  if (existingRow) {
    const existing = sheet.getRange(existingRow, 1, 1, V2_SCHEMAS.Attendance.length).getValues()[0];
    if (!isSameEvent(existing, event, auth.device_id)) throw new ApiError('event_conflict', false);
    updateDevice(book, auth, deviceValues);
    return successResponse({
      duplicate: true, event_id: event.event_id, session_id: canonicalSessionId(existing[9]),
    });
  }
  const now = new Date();
  const sessions = allSessions(book);
  let sessionId;
  if (requestedSession) {
    const session = sessions.find((entry) => entry.id === canonicalSessionId(requestedSession));
    if (!session || !isOpenOrClosed(session) ||
        !sessionCovers(session, event.class_id, auth.device_id, event.at)) {
      throw new ApiError('invalid_session', false);
    }
    sessionId = session.id;
  } else {
    sessionId = sessionOfEvent(book, sessions, event, auth.device_id, now);
  }
  appendAttendance(sheet, [attendanceRow(event, auth, sessionId, firmwareVersion, requestVersion, now)]);
  updateDevice(book, auth, deviceValues);
  SpreadsheetApp.flush();
  return successResponse({duplicate: false, event_id: event.event_id, session_id: sessionId});
}

/** Stores a group. An invalid check-in goes to AuditLog instead of being
 * refused: the robot sends in order, so refusing it would hold up all others. */
function handleAttendanceBatch(payload, auth, book, requestVersion) {
  const list = payload.events;
  if (!Array.isArray(list) || list.length < 1 || list.length > BATCH_MAX) {
    throw new ApiError('invalid_schema', false);
  }
  const pending = integerField(payload, 'pending_events', 0, 1000000);
  const firmwareVersion = optionalText(payload, 'firmware_version', 32);
  const now = new Date();
  const sheet = book.getSheetByName(SHEET_NAME);
  const known = new Map();
  if (sheet.getLastRow() > 1) {
    sheet.getRange(2, 2, sheet.getLastRow() - 1, 1).getValues()
      .forEach((row, index) => known.set(String(row[0]), index + 2));
  }
  const sessions = allSessions(book);
  const rows = [];
  const added = new Map();
  list.forEach((item) => {
    try {
      const event = readEvent(item);
      const stored = added.get(event.event_id) || (known.has(event.event_id) &&
        sheet.getRange(known.get(event.event_id), 1, 1, V2_SCHEMAS.Attendance.length).getValues()[0]);
      if (stored) {
        if (!isSameEvent(stored, event, auth.device_id)) throw new ApiError('event_conflict', false);
        return;
      }
      const row = attendanceRow(event, auth,
        sessionOfEvent(book, sessions, event, auth.device_id, now), firmwareVersion, requestVersion, now);
      rows.push(row);
      added.set(event.event_id, row);
    } catch (error) {
      if (!(error instanceof ApiError)) throw error;
      appendAuditRow(book.getSheetByName('AuditLog'), [
        now, auth.device_id, 'EVENT_REJECTED', 'EVENT',
        safeSheetText(String((item && item.event_id) || '').slice(0, 64)), '{}',
        JSON.stringify(item).slice(0, 2000), error.code,
      ]);
    }
  });
  if (rows.length > 0) appendAttendance(sheet, rows);
  const deviceValues = {pending_events: pending};
  if (firmwareVersion) deviceValues.firmware_version = firmwareVersion;
  updateDevice(book, auth, deviceValues);
  SpreadsheetApp.flush();
  const last = list[list.length - 1];
  return successResponse({
    accepted: list.length, last_event_id: String((last && last.event_id) || '').slice(0, 64),
  });
}
