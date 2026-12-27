/* The school timetable. Check-in opens before lessons so early arrivals
 * count; an arrival after late_after is late. */

const SCHOOL_TIME_ZONE = 'Asia/Ho_Chi_Minh';
const SCHOOL_DAYS = [1, 2, 3, 4, 5]; // Monday = 1 … Friday = 5
const SCHOOL_PERIODS = [
  {code: 'SANG', period: 'Sáng', opens: '06:00', late_after: '07:30', ends: '10:30'},
  {code: 'CHIEU', period: 'Chiều', opens: '12:30', late_after: '14:00', ends: '16:20'},
];
const AUTO_SESSION_PREFIX = 'AUTO-';
const WEEKDAY_NAMES = ['Chủ nhật', 'thứ Hai', 'thứ Ba', 'thứ Tư', 'thứ Năm', 'thứ Sáu', 'thứ Bảy'];

function schoolFormat(date, format) {
  return Utilities.formatDate(date, SCHOOL_TIME_ZONE, format);
}

function schoolDateTime(day, hhmm) {
  return new Date(day + 'T' + hhmm + ':00+07:00');
}

function weekdayOf(day) {
  return new Date(day + 'T12:00:00+07:00').getUTCDay();
}

function isSchoolDay(day) {
  return SCHOOL_DAYS.includes(weekdayOf(day) || 7);
}

function autoSessionsEnabled() {
  const value = PropertiesService.getScriptProperties().getProperty('AUTO_SESSIONS');
  return String(value || 'true').trim().toLowerCase() !== 'false';
}

function autoSessionId(classId, day, code) {
  const slug = String(classId).normalize('NFD').replace(/[\u0300-\u036f]/g, '')
    .replace(/đ/g, 'd').replace(/Đ/g, 'D').replace(/[^A-Za-z0-9._:-]+/g, '_');
  return AUTO_SESSION_PREFIX + slug + '-' + day.replace(/-/g, '') + '-' + code;
}

/** A timetable session that may not be in the Sheet yet (row 0). */
function timetableSession(classId, day, period) {
  return {
    id: autoSessionId(classId, day, period.code), class_id: classId, day: day,
    period: period.period, starts: schoolDateTime(day, period.opens),
    late: schoolDateTime(day, period.late_after), ends: schoolDateTime(day, period.ends),
    status: 'ACTIVE', device_id: '', email: '', report_status: '', report_retry: null,
    report_attempts: 0, row: 0,
  };
}

/** The period to show: the coming or running one, kept until the next opens. */
function periodForNow(now) {
  const time = schoolFormat(now, 'HH:mm');
  return SCHOOL_PERIODS.filter((period) => period.opens <= time).pop() || SCHOOL_PERIODS[0];
}

/** "Sáng thứ Hai, 28/12" */
function sessionTitle(session) {
  return session.period + ' ' + WEEKDAY_NAMES[weekdayOf(session.day)] + ', ' +
    schoolFormat(session.starts, 'd/M');
}

function dayTitle(day) {
  const name = WEEKDAY_NAMES[weekdayOf(day)];
  return name.charAt(0).toUpperCase() + name.slice(1) + ', ' +
    schoolFormat(schoolDateTime(day, '12:00'), 'd/M');
}

function nextSchoolDay(day) {
  let next = day;
  do {
    next = schoolFormat(new Date(schoolDateTime(next, '12:00').getTime() + 86400000), 'yyyy-MM-dd');
  } while (!isSchoolDay(next));
  return next;
}
