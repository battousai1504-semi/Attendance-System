/* Sessions open and close by themselves. A session nobody checked in to is
 * a day off: cancelled without an email, and reopened if a delayed check-in
 * or a teacher's mark arrives after all. */

function readSession(row, rowNumber) {
  const starts = asDate(row[4]);
  return {
    id: canonicalSessionId(row[0]),
    class_id: String(row[1] || ''),
    day: starts ? schoolFormat(starts, 'yyyy-MM-dd') : '',
    period: String(row[3] || ''),
    starts: starts, late: asDate(row[5]), ends: asDate(row[6]),
    status: String(row[7] || '').toUpperCase(),
    device_id: String(row[8] || ''),
    email: validReportEmail(row[10]) ? String(row[10]).trim() : '',
    report_status: String(row[11] || ''),
    report_attempts: Number(row[14] || 0),
    report_retry: asDate(row[15]),
    row: rowNumber,
  };
}

function allSessions(book) {
  return allDataRows(book.getSheetByName('Sessions'), V2_SCHEMAS.Sessions.length)
    .map((row, index) => readSession(row, index + 2))
    .filter((session) => session.id && session.starts && session.late && session.ends);
}

function isOpenOrClosed(session) {
  return session.status === 'ACTIVE' || session.status === 'CLOSED';
}

function isTimetableSession(session) {
  return session.id.startsWith(AUTO_SESSION_PREFIX) && !session.device_id;
}

function sessionCovers(session, classId, deviceId, time) {
  return session.class_id === classId && (!session.device_id || session.device_id === deviceId) &&
    time >= session.starts && time <= session.ends;
}

function sessionOverlaps(session, classId, starts, ends) {
  return session.class_id === classId && isOpenOrClosed(session) &&
    session.starts < ends && session.ends > starts;
}

/** The session the teacher's page shows now, or null on a free day. */
function sessionForNow(sessions, classId, now) {
  const running = sessions.find((session) => session.status === 'ACTIVE' &&
    session.class_id === classId && session.starts <= now && now <= session.ends);
  if (running) return running;
  const day = schoolFormat(now, 'yyyy-MM-dd');
  if (!isSchoolDay(day) || !autoSessionsEnabled()) return null;
  const planned = timetableSession(classId, day, periodForNow(now));
  return sessions.find((session) => session.id === planned.id) ||
    sessions.find((session) => sessionOverlaps(session, classId, planned.starts, planned.ends)) ||
    planned;
}

/** Installer-configured REPORT_EMAIL, else the class's most recent recipient. */
function defaultReportEmail(sessions, classId) {
  const configured = PropertiesService.getScriptProperties().getProperty('REPORT_EMAIL');
  if (validReportEmail(configured)) return String(configured).trim();
  const last = sessions.filter((session) => session.class_id === classId && session.email).pop();
  return last ? last.email : '';
}

function storeSession(book, session, now, actor, reason) {
  session.row = appendSessionRow(book.getSheetByName('Sessions'), [
    session.id, safeSheetText(session.class_id), session.day, safeSheetText(session.period),
    session.starts, session.late, session.ends, session.status, safeSheetText(session.device_id),
    now, session.email, session.report_status, '', '', 0, '',
  ]);
  appendAuditRow(book.getSheetByName('AuditLog'), [
    now, safeSheetText(actor), 'SESSION_CREATE', 'SESSION', session.id, '{}',
    JSON.stringify({class_id: session.class_id, period: session.period, device_id: session.device_id,
      starts_at: session.starts.toISOString(), late_after: session.late.toISOString(),
      ends_at: session.ends.toISOString(), report_email: session.email}), reason,
  ]);
}

/** robotLost is remembered with the session: later the robot's own row only
 * says when it was last seen, not that it was away during these lessons. */
function setSessionStatus(book, session, status, now, actor, reason, robotLost) {
  const sheet = book.getSheetByName('Sessions');
  const before = session.status;
  sheet.getRange(session.row, 8).setValue(status);
  session.status = status;
  if (status === 'CLOSED' && session.email && !session.report_status) {
    session.report_status = 'PENDING';
    sheet.getRange(session.row, 12).setValue('PENDING');
  }
  const after = {status: status};
  if (robotLost) after.robot_lost = true;
  appendAuditRow(book.getSheetByName('AuditLog'), [
    now, safeSheetText(actor), 'SESSION_STATUS_CHANGE', 'SESSION', session.id,
    JSON.stringify({status: before}), JSON.stringify(after), safeSheetText(reason),
  ]);
}

/** Opens today's timetable session for every class while its window is open. */
function openTimetableSessions(book, now) {
  const day = schoolFormat(now, 'yyyy-MM-dd');
  if (!autoSessionsEnabled() || !isSchoolDay(day)) return [];
  const sessions = allSessions(book);
  const opened = [];
  SCHOOL_PERIODS.forEach((period) => {
    availableRosterClasses(book).forEach((classId) => {
      const session = timetableSession(classId, day, period);
      // A cancelled session is never recreated; one started by hand wins.
      if (now < session.starts || now >= session.ends ||
          sessions.some((other) => other.id === session.id ||
            sessionOverlaps(other, classId, session.starts, session.ends))) return;
      session.email = defaultReportEmail(sessions, classId);
      storeSession(book, session, now, 'SYSTEM', 'Created from school timetable');
      opened.push(session.id);
    });
  });
  return opened;
}

function closeEndedSessions(book, now) {
  const ended = allSessions(book).filter((session) => session.status === 'ACTIVE' && session.ends <= now);
  if (ended.length === 0) return [];
  const records = readRecords(book);
  ended.forEach((session) => {
    const nobody = sessionEvents(records.events, session).length === 0 &&
      Object.keys(latestMarks(records.audit, session.id)).length === 0;
    if (nobody && isTimetableSession(session)) {
      setSessionStatus(book, session, 'CANCELLED', now, 'SYSTEM',
        'Không có lượt điểm danh nào (ngày nghỉ?)');
    } else {
      setSessionStatus(book, session, 'CLOSED', now, 'SYSTEM', 'Automatically closed at Ends At',
        robotWasLost(records, session, now));
    }
  });
  return ended.map((session) => session.id);
}

function lastStatusChange(auditRows, sessionId) {
  const row = auditRows.filter((entry) => String(entry[2]) === 'SESSION_STATUS_CHANGE' &&
    canonicalSessionId(entry[4]) === sessionId).pop();
  if (!row) return null;
  let after = {};
  try { after = JSON.parse(String(row[6] || '{}')); } catch (error) {}
  return {actor: String(row[1] || ''), at: asDate(row[0]), robot_lost: Boolean(after.robot_lost)};
}

function isDayOff(auditRows, session) {
  if (session.status !== 'CANCELLED') return false;
  const change = lastStatusChange(auditRows, session.id);
  return Boolean(change) && change.actor === 'SYSTEM';
}

/** Turns an automatically cancelled session back into a normal one. */
function reopenDayOff(book, session, now, reason) {
  setSessionStatus(book, session, session.ends <= now ? 'CLOSED' : 'ACTIVE', now, 'SYSTEM', reason, true);
  // The two hours the email may wait for the robot start again.
  session.report_retry = now;
  book.getSheetByName('Sessions').getRange(session.row, 16).setValue(now);
}

/** Answers session_sync from v3 robots. */
function handleSessionSync(payload, auth, book) {
  const classId = optionalText(payload, 'class', 32);
  const now = new Date();
  const matches = allSessions(book).filter((session) => session.status === 'ACTIVE' &&
    sessionCovers(session, classId || session.class_id, auth.device_id, now));
  if (matches.length > 1) throw new ApiError('session_conflict', false);
  updateDevice(book, auth, {});
  SpreadsheetApp.flush();
  if (matches.length === 0) return successResponse({active: false});
  const session = matches[0];
  return successResponse({
    active: true,
    session: {
      session_id: session.id,
      class: session.class_id,
      starts_at: session.starts.toISOString(),
      late_after: session.late.toISOString(),
      ends_at: session.ends.toISOString(),
    },
  });
}
