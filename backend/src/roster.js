/* Who is in class. childStatuses() is the one place that decides it; the
 * teacher's page, the email and the CSV file all use its result. */

const ATTENDANCE_STATUSES = ['PRESENT', 'LATE', 'ABSENT', 'EXCUSED'];
/* shortcut: pages read only the newest rows. 20 sessions of 50 children seen
 * twice are 2000; the installer's CSV reads everything. Raise it if one Sheet
 * ever serves many classes. */
const RECENT_ROWS = 6000;

/**
 * students: [{id, name, created}]   events: [{student_id, at, received}]
 * marks: {id: {status, at}}         lost: robot away since before lessons
 * Returns [{id, name, status, seen, marked, at}]; "seen" is the status
 * without the teacher's mark. Rules R1-R5 and R10 of the specification.
 */
function childStatuses(input) {
  const session = input.session;
  const before = input.now < session.late;
  const unsure = input.lost || input.events.length === 0;
  const first = {};
  input.events.forEach((event) => {
    const known = first[event.student_id];
    first[event.student_id] = !known ? {at: event.at, received: event.received} : {
      at: event.at < known.at ? event.at : known.at,
      received: event.received < known.received ? event.received : known.received,
    };
  });
  return input.students.filter((student) => !student.created || student.created <= session.ends)
    .map((student) => {
      const checkIn = first[student.id];
      let seen = 'ABSENT';
      if (checkIn) seen = checkIn.at > session.late ? 'LATE' : 'PRESENT';
      else if (before) seen = 'NOT_YET';
      else if (unsure) seen = 'UNKNOWN';
      const mark = input.marks[student.id];
      const replaced = mark && checkIn && checkIn.received > mark.at &&
        (mark.status === 'ABSENT' || mark.status === 'EXCUSED');
      const marked = Boolean(mark) && !replaced;
      return {
        id: student.id, name: student.name, status: marked ? mark.status : seen, seen: seen,
        marked: marked, at: checkIn ? checkIn.at : null,
      };
    });
}

function countStatuses(children) {
  const count = {PRESENT: 0, LATE: 0, ABSENT: 0, EXCUSED: 0, NOT_YET: 0, UNKNOWN: 0};
  children.forEach((child) => { count[child.status]++; });
  return count;
}

function plainCell(value) {
  return String(value == null ? '' : value).replace(/^'/, '').trim();
}

function classStudents(book, classId) {
  return allDataRows(book.getSheetByName('Students'), V2_SCHEMAS.Students.length)
    .filter((row) => plainCell(row[2]) === classId && enabledValue(row[3]) && plainCell(row[0]))
    .map((row) => ({id: plainCell(row[0]), name: plainCell(row[1]), created: asDate(row[4] || NaN)}))
    .sort((left, right) => Number(left.id) - Number(right.id) || left.name.localeCompare(right.name));
}

function availableRosterClasses(book) {
  const disabled = new Set(allDataRows(book.getSheetByName('Classes'), V2_SCHEMAS.Classes.length)
    .filter((row) => !enabledValue(row[2])).map((row) => plainCell(row[0])));
  return [...new Set(allDataRows(book.getSheetByName('Students'), V2_SCHEMAS.Students.length)
    .filter((row) => enabledValue(row[3])).map((row) => plainCell(row[2]))
    .filter((classId) => classId && !disabled.has(classId)))].sort();
}

/** Everything needed to judge sessions, read once. */
function readRecords(book, all) {
  const read = (name) => {
    const sheet = book.getSheetByName(name);
    const width = V2_SCHEMAS[name].length;
    const last = sheet ? sheet.getLastRow() : 0;
    const first = all ? 2 : Math.max(2, last - RECENT_ROWS + 1);
    return last < first ? [] : sheet.getRange(first, 1, last - first + 1, width).getValues();
  };
  return {events: read('Attendance'), audit: read('AuditLog'), devices: readDevices(book)};
}

function sessionEvents(eventRows, session) {
  const events = [];
  eventRows.forEach((row) => {
    if (plainCell(row[5]) !== session.class_id) return;
    const stored = canonicalSessionId(row[9]);
    if (stored && stored !== session.id) return;
    let at;
    try { at = attendanceCellDate(row[6]); } catch (error) { return; }
    // Without a stored session the time decides, so a session that was
    // created after the children arrived loses nobody.
    if (!stored && !(isOpenOrClosed(session) &&
        sessionCovers(session, session.class_id, String(row[2]), at))) return;
    events.push({
      student_id: plainCell(row[3]), at: at, received: asDate(row[0]) || at,
      event_id: String(row[1]), device_id: String(row[2]), confidence: Number(row[7]),
    });
  });
  return events;
}

/** The newest mark per child; undoing one removes it. */
function latestMarks(auditRows, sessionId) {
  const marks = {};
  const prefix = sessionId + ':';
  auditRows.forEach((row) => {
    const entity = plainCell(row[4]);
    if (String(row[2]) !== 'ATTENDANCE_OVERRIDE' || !entity.startsWith(prefix)) return;
    let status;
    try { status = JSON.parse(String(row[6] || '{}')).status; } catch (error) { return; }
    const id = entity.slice(prefix.length);
    if (ATTENDANCE_STATUSES.includes(status)) {
      marks[id] = {status: status, at: asDate(row[0]), reason: plainCell(row[7])};
    } else {
      delete marks[id];
    }
  });
  return marks;
}

/** The robot of a class: the one that sent its latest check-in. */
function deviceForSession(records, session) {
  const enabled = records.devices.filter((device) => device.enabled);
  if (session.device_id) return enabled.find((device) => device.id === session.device_id) || null;
  for (let index = records.events.length - 1; index >= 0; index--) {
    if (plainCell(records.events[index][5]) !== session.class_id) continue;
    const device = enabled.find((entry) => entry.id === String(records.events[index][2]));
    if (device) return device;
  }
  return enabled.filter((device) => device.last_seen)
    .sort((left, right) => right.last_seen - left.last_seen)[0] || null;
}

/** True when the robot was out of contact since before lessons started. */
function robotWasLost(records, session, now) {
  if (now < session.late) return false;
  const device = deviceForSession(records, session);
  if (session.status === 'ACTIVE') {
    return !device || !device.last_seen || device.last_seen < session.late;
  }
  const change = lastStatusChange(records.audit, session.id);
  if (!change || !change.robot_lost) return false;
  // Back since, and everything it had recorded has arrived.
  const delivered = sessionEvents(records.events, session).some((event) => event.received >= change.at);
  return !(delivered && device && device.pending === 0);
}

/** The class in one session: children with their status, and the robot. */
function judgeSession(book, records, session, now, students) {
  const events = sessionEvents(records.events, session);
  const marks = latestMarks(records.audit, session.id);
  return {
    session: session, events: events, marks: marks,
    device: deviceForSession(records, session),
    children: childStatuses({
      students: students || classStudents(book, session.class_id), events: events, marks: marks,
      session: session, lost: robotWasLost(records, session, now), now: now,
    }),
  };
}
