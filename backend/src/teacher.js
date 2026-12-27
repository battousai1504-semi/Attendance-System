/* What the teacher's page asks for. Looking never waits for the robots'
 * lock and changes nothing; only a mark takes the lock. */

const HISTORY_SESSIONS = 20;
const TROUBLE_BEFORE_MS = 30 * 60000;
const TEACHER_REQUESTS = {
  teacher_view: teacherView,
  teacher_history: teacherHistory,
  teacher_mark: teacherMark,
};

function handleTeacher(type, payload) {
  const book = getConfiguredSpreadsheet();
  const now = new Date();
  const link = requireLink(book, payload.key, now);
  return successResponse(TEACHER_REQUESTS[type](book, link, payload, now));
}

/** The session the page may show: the current one or a stored one of the class. */
function teacherSession(sessions, classId, sessionId, now) {
  const current = sessionForNow(sessions, classId, now);
  if (!sessionId || (current && current.id === sessionId)) return {session: current, current: true};
  const session = sessions.find((entry) => entry.id === sessionId && entry.class_id === classId);
  if (!session) throw new ApiError('unknown_session', false);
  return {session: session, current: false};
}

function robotView(device, session, now) {
  const seen = device && device.last_seen;
  const silent = !seen || now - seen > DEVICE_OFFLINE_AFTER_SECONDS * 1000;
  const expected = now >= session.late.getTime() - TROUBLE_BEFORE_MS && now <= session.ends;
  const sameDay = seen && schoolFormat(seen, 'yyyy-MM-dd') === schoolFormat(now, 'yyyy-MM-dd');
  return {
    trouble: expected && silent,
    last_contact: seen ? schoolFormat(seen, 'H:mm') + (sameDay ? '' : ' ngày ' + schoolFormat(seen, 'd/M')) : '',
    sending: (!silent && device.pending) || 0,
  };
}

function sessionView_(book, classId, chosen, now) {
  const properties = PropertiesService.getScriptProperties();
  const base = {
    class_id: classId, current: chosen.current, updated: schoolFormat(now, 'H:mm'), as_of: now.getTime(),
    help: {name: properties.getProperty('HELP_NAME') || '', phone: properties.getProperty('HELP_PHONE') || ''},
  };
  const session = chosen.session;
  if (!session) {
    const day = schoolFormat(now, 'yyyy-MM-dd');
    return Object.assign(base, {
      kind: 'weekend', title: dayTitle(day), next: WEEKDAY_NAMES[weekdayOf(nextSchoolDay(day))],
    });
  }
  const records = readRecords(book);
  Object.assign(base, {title: sessionTitle(session), session_id: session.id});
  if (session.status === 'CANCELLED' && !isDayOff(records.audit, session)) {
    return Object.assign(base, {kind: 'off'});
  }
  const result = judgeSession(book, records, session, now);
  return Object.assign(base, {
    kind: 'session',
    phase: now < session.late ? 'before' : now <= session.ends ? 'lessons' : 'over',
    starts: schoolFormat(session.late, 'H:mm'),
    robot: robotView(result.device, session, now),
    students: result.children.map((child) => ({
      id: child.id, name: child.name, status: child.status, seen: child.seen, marked: child.marked,
      time: child.at ? schoolFormat(child.at, 'H:mm') : '',
    })),
  });
}

function teacherView(book, link, payload, now) {
  const chosen = teacherSession(allSessions(book), link.class_id, optionalText(payload, 'session_id', 64), now);
  return {view: sessionView_(book, link.class_id, chosen, now)};
}

function teacherHistory(book, link, payload, now) {
  const sessions = allSessions(book);
  const current = sessionForNow(sessions, link.class_id, now);
  const records = readRecords(book);
  const students = classStudents(book, link.class_id);
  return {
    sessions: sessions.filter((session) => session.class_id === link.class_id && isOpenOrClosed(session) &&
        session.ends < now && !(current && current.id === session.id))
      .sort((left, right) => right.starts - left.starts).slice(0, HISTORY_SESSIONS)
      .map((session) => {
        const children = judgeSession(book, records, session, now, students).children;
        return {
          session_id: session.id, title: sessionTitle(session), total: children.length,
          missing: children.filter((child) => child.status === 'ABSENT' || child.status === 'EXCUSED')
            .map((child) => child.name),
          unknown: countStatuses(children).UNKNOWN,
        };
      }),
  };
}

function teacherMark(book, link, payload, now) {
  const status = requiredText(payload, 'status', 16);
  const ids = payload.student_ids;
  const asOf = Math.min(optionalIntegerField(payload, 'as_of', 0, 1e15) || now.getTime(), now.getTime());
  if (![...ATTENDANCE_STATUSES, 'CLEAR'].includes(status) ||
      !Array.isArray(ids) || ids.length < 1 || ids.length > 100) {
    throw new ApiError('invalid_schema', false);
  }
  const known = new Set(classStudents(book, link.class_id).map((student) => student.id));
  if (!ids.every((id) => known.has(String(id)))) throw new ApiError('unknown_student', false);
  const lock = LockService.getScriptLock();
  if (!lock.tryLock(15000)) throw new ApiError('busy', true);
  try {
    const sessions = allSessions(book);
    const chosen = teacherSession(sessions, link.class_id, requiredText(payload, 'session_id', 64), now);
    const session = chosen.session;
    if (session.status === 'CANCELLED') {
      if (!isDayOff(readRecords(book).audit, session)) throw new ApiError('session_cancelled', false);
      reopenDayOff(book, session, now, 'Giáo viên điểm danh');
    }
    if (!session.row) {
      session.email = defaultReportEmail_(sessions, link.class_id);
      if (session.ends <= now) {
        session.status = 'CLOSED';
        session.report_status = session.email ? 'PENDING' : '';
      }
      storeSession(book, session, now, link.name, 'Giáo viên điểm danh');
    }
    const sheet = book.getSheetByName('AuditLog');
    const first = sheet.getLastRow() + 1;
    sheet.getRange(first, 5, ids.length, 1).setNumberFormat('@');
    sheet.getRange(first, 1, ids.length, V2_SCHEMAS.AuditLog.length).setValues(ids.map((id) => [
      now, safeSheetText(link.name), 'ATTENDANCE_OVERRIDE', 'SESSION_STUDENT', session.id + ':' + id, '{}',
      JSON.stringify({status: status === 'CLEAR' ? null : status, as_of: asOf}), '',
    ]));
    SpreadsheetApp.flush();
    return {view: sessionView_(book, link.class_id, chosen, now)};
  } finally {
    lock.releaseLock();
  }
}
