/* What the installer's page asks for. Every function checks the login. */

const ADMIN_SESSIONS = 40;

function adminData(book, now) {
  const properties = PropertiesService.getScriptProperties();
  const sessions = allSessions(book);
  const address = reportAddress_();
  return {
    classes: availableRosterClasses(book),
    links: readLinks(book).map((link) => ({
      id: link.id, class_id: link.class_id, name: link.name, works: linkWorks(link, now),
      used: link.used ? schoolFormat(link.used, 'd/M/yyyy') : '',
    })),
    settings: {
      email: address !== null ? address : (sessions.filter((session) => session.email).pop() || {email: ''}).email,
      help_name: properties.getProperty('HELP_NAME') || '',
      help_phone: properties.getProperty('HELP_PHONE') || '',
    },
    robots: readDevices(book).map((device) => ({
      id: device.id, enabled: device.enabled, version: device.version, rssi: device.rssi,
      pending: device.pending, last_error: device.last_error,
      online: Boolean(device.last_seen) && now - device.last_seen <= DEVICE_OFFLINE_AFTER_SECONDS * 1000,
      last_seen: device.last_seen ? schoolFormat(device.last_seen, 'H:mm d/M/yyyy') : '',
    })),
    sessions: sessions.sort((left, right) => right.starts - left.starts).slice(0, ADMIN_SESSIONS)
      .map((session) => ({
        id: session.id, class_id: session.class_id, title: sessionTitle(session),
        status: session.status, report: session.report_status,
      })),
  };
}

function adminCall(token, change) {
  const actor = requireDashboardAccess(token);
  requireV2Schema();
  const book = getConfiguredSpreadsheet();
  const now = new Date();
  if (!change) return adminData(book, now);
  const lock = LockService.getScriptLock();
  if (!lock.tryLock(15000)) throw new Error('busy');
  try {
    const extra = change(book, now, actor);
    SpreadsheetApp.flush();
    return Object.assign(adminData(book, now), extra);
  } finally {
    lock.releaseLock();
  }
}

function adminLoad(token) {
  return adminCall(token);
}

function requireClass(book, classId) {
  if (!availableRosterClasses(book).includes(classId)) throw new Error('class_without_students');
}

/** The link is in this answer only. */
function adminCreateLink(token, input) {
  return adminCall(token, (book, now) => {
    const classId = requiredText(input, 'class_id', 32);
    const name = requiredText(input, 'name', 60);
    requireClass(book, classId);
    return {link: createTeacherLink(book, classId, name, now)};
  });
}

function adminCancelLink(token, linkId) {
  return adminCall(token, (book, now) => { cancelTeacherLink(book, linkId, now); });
}

function adminSaveSettings(token, input) {
  return adminCall(token, () => {
    const email = optionalText(input, 'email', 254);
    const phone = optionalText(input, 'help_phone', 20);
    if (email && !validReportEmail(email)) throw new Error('invalid_email');
    if (phone && !/^\+?[\d .]{6,19}$/.test(phone)) throw new Error('invalid_phone');
    const properties = PropertiesService.getScriptProperties();
    properties.setProperty('REPORT_EMAIL', email);
    properties.setProperty('HELP_NAME', optionalText(input, 'help_name', 40));
    properties.setProperty('HELP_PHONE', phone);
  });
}

function adminStartSession(token, input) {
  return adminCall(token, (book, now, actor) => {
    const classId = requiredText(input, 'class_id', 32);
    requireClass(book, classId);
    const day = requiredText(input, 'day', 10);
    const time = (key) => {
      const text = requiredText(input, key, 5);
      return /^\d{4}-\d{2}-\d{2}$/.test(day) && /^\d{2}:\d{2}$/.test(text) ? schoolDateTime(day, text) : new Date(NaN);
    };
    const [starts, late, ends] = [time('starts'), time('late'), time('ends')];
    if (!(starts <= late && late < ends)) throw new Error('invalid_session_time');
    const sessions = allSessions(book);
    if (sessions.some((other) => sessionOverlaps(other, classId, starts, ends))) throw new Error('session_overlap');
    storeSession(book, {
      id: autoSessionId(classId, day, schoolFormat(starts, 'HHmm') + '-' + schoolFormat(now, 'HHmmss'))
        .replace(AUTO_SESSION_PREFIX, 'TAY-'),
      class_id: classId, day: day, period: requiredText(input, 'period', 24), starts: starts, late: late,
      ends: ends, status: 'ACTIVE', device_id: '', email: defaultReportEmail_(sessions, classId), report_status: '',
    }, now, actor, 'Mở buổi bằng tay');
  });
}

function adminSetSession(token, input) {
  return adminCall(token, (book, now, actor) => {
    const status = requiredText(input, 'status', 16);
    if (!['CLOSED', 'CANCELLED'].includes(status)) throw new Error('invalid_session_status');
    const session = allSessions(book).find((entry) => entry.id === requiredText(input, 'id', 64));
    if (!session) throw new Error('unknown_session');
    if (session.status !== 'ACTIVE') throw new Error('session_not_active');
    setSessionStatus(book, session, status, now, actor, '');
  });
}

function adminCsv(token, sessionId) {
  requireDashboardAccess(token);
  const book = getConfiguredSpreadsheet();
  const session = allSessions(book).find((entry) => entry.id === String(sessionId));
  if (!session) throw new Error('unknown_session');
  return {name: session.id + '.csv', csv: sessionCsv(judgeSession(book, readRecords(book, true), session, new Date()))};
}
