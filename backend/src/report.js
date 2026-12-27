/* The email after each session. */

const REPORTS_PER_RUN = 5;
const REPORT_WAIT_MS = 2 * 3600000;
const REPORT_LABELS = {
  PRESENT: 'Có mặt', LATE: 'Đi trễ', ABSENT: 'Vắng không phép', EXCUSED: 'Nghỉ có phép',
  UNKNOWN: 'Chưa rõ', NOT_YET: 'Chưa đến',
};

function validReportEmail(value) {
  const email = String(value == null ? '' : value).trim();
  return email.length <= 254 &&
    /^[A-Za-z0-9.!#$%&'*+/=?^_`{|}~-]+@[A-Za-z0-9](?:[A-Za-z0-9-]*[A-Za-z0-9])?(?:\.[A-Za-z0-9](?:[A-Za-z0-9-]*[A-Za-z0-9])?)+$/.test(email);
}

/** "vắng 3 em (1 có phép)", counting everyone who is not in class. */
function reportHeadline(count) {
  const gone = count.ABSENT + count.EXCUSED;
  const unsure = count.UNKNOWN + count.NOT_YET;
  const parts = [];
  if (gone) parts.push('vắng ' + gone + ' em' + (count.EXCUSED ? ' (' + count.EXCUSED + ' có phép)' : ''));
  if (unsure) parts.push('chưa rõ ' + unsure + ' em');
  return parts.join(', ') || 'đủ cả lớp';
}

function reportText(result, robotReady) {
  const session = result.session;
  const count = countStatuses(result.children);
  const names = (statuses, time) => result.children.filter((child) => statuses.includes(child.status))
    .map((child) => child.name + (time && child.at ? ' (' + schoolFormat(child.at, 'H:mm') + ')' : ''))
    .join(', ') || 'không có em nào';
  const lines = [];
  if (!robotReady) {
    const seen = result.device && result.device.last_seen;
    lines.push(seen && seen <= session.ends
      ? 'Lưu ý: không liên lạc được với robot từ ' + schoolFormat(seen, 'H:mm') +
        (schoolFormat(seen, 'yyyy-MM-dd') === session.day ? '' : ' ngày ' + schoolFormat(seen, 'd/M')) +
        ', nên danh sách có thể còn thiếu.'
      : 'Lưu ý: robot chưa gửi hết, nên danh sách có thể còn thiếu.', '');
  }
  lines.push('Có mặt ' + (count.PRESENT + count.LATE) + '/' + result.children.length + ' em.', '',
    'Vắng không phép: ' + names(['ABSENT']),
    'Nghỉ có phép: ' + names(['EXCUSED']),
    'Đi trễ: ' + names(['LATE'], true));
  if (count.UNKNOWN + count.NOT_YET) lines.push('Chưa rõ: ' + names(['UNKNOWN', 'NOT_YET']));
  lines.push('', 'Danh sách đầy đủ trong file đính kèm. Cần sửa thì bấm vào hình “Điểm danh” trên điện thoại.');
  return {
    subject: session.class_id.replace(/[\r\n]/g, ' ') + ' ' + session.period.toLowerCase() + ' ' +
      schoolFormat(session.starts, 'd/M') + ': ' + reportHeadline(count),
    body: lines.join('\n'),
  };
}

function reportCsvCell(value) {
  const text = String(value == null ? '' : value);
  const safe = /^\s*[=+@-]/.test(text) ? "'" + text : text;
  return '"' + safe.replace(/"/g, '""') + '"';
}

function sessionCsv(result) {
  const rows = [['Session ID', 'Student ID', 'Name', 'Class', 'Status', 'Reason',
    'Timestamp', 'Event ID', 'Confidence']];
  result.children.forEach((child) => {
    const event = result.events.filter((entry) => entry.student_id === child.id)
      .sort((left, right) => left.at - right.at)[0];
    rows.push([
      result.session.id, child.id, child.name, result.session.class_id, REPORT_LABELS[child.status],
      child.marked ? result.marks[child.id].reason : '',
      event ? schoolFormat(event.at, 'yyyy-MM-dd HH:mm:ss') : '',
      event ? event.event_id : '', event ? event.confidence : '',
    ]);
  });
  return '\ufeff' + rows.map((row) => row.map(reportCsvCell).join(',')).join('\r\n');
}

/** True once the robot has said, after the session, that nothing is waiting. */
function robotDelivered(device, session) {
  return Boolean(device && device.last_seen && device.last_seen > session.ends && device.pending === 0);
}

function reportFor(book, sessionId, now) {
  const session = allSessions(book).find((entry) => entry.id === sessionId);
  const result = judgeSession(book, readRecords(book), session, now);
  return reportText(result, robotDelivered(result.device, session));
}

/** Sends the reports that are due. SENDING is never retried: a stop right
 * after MailApp accepted a message cannot tell whether it was sent. */
function sendDueReports(book, now) {
  const sheet = book.getSheetByName('Sessions');
  const open = allSessions(book).filter((session) => session.status === 'CLOSED' && session.email &&
    ['PENDING', 'FAILED'].includes(session.report_status));
  if (open.length === 0) return 0;
  const records = readRecords(book);
  let sent = 0;
  open.forEach((session) => {
    if (sent >= REPORTS_PER_RUN) return;
    if (session.report_status === 'FAILED' && session.report_retry && session.report_retry > now) return;
    const result = judgeSession(book, records, session, now);
    const ready = robotDelivered(result.device, session);
    const waitingSince = Math.max(session.ends.getTime(),
      session.report_status === 'PENDING' && session.report_retry ? session.report_retry.getTime() : 0);
    if (!ready && now.getTime() < waitingSince + REPORT_WAIT_MS) return;
    sent++;
    const attempts = session.report_attempts + 1;
    const save = (values) => {
      sheet.getRange(session.row, 12, 1, 5).setValues([values]);
      SpreadsheetApp.flush();
    };
    save(['SENDING', '', '', attempts, '']);
    try {
      if (MailApp.getRemainingDailyQuota() < 1) throw new Error('Email quota exhausted');
      const text = reportText(result, ready);
      MailApp.sendEmail({
        to: session.email, subject: text.subject, body: text.body, name: 'Hệ thống điểm danh',
        attachments: [Utilities.newBlob(sessionCsv(result), 'text/csv; charset=utf-8', session.id + '.csv')],
      });
    } catch (error) {
      const minutes = Math.min(360, 5 * Math.pow(2, Math.min(attempts - 1, 7)));
      save(['FAILED', '', String(error.message || error).slice(0, 200), attempts,
        new Date(now.getTime() + minutes * 60000)]);
      console.error('Report email failed for ' + session.id + ': ' + error);
      return;
    }
    save(['SENT', now, '', attempts, '']);
    appendAuditRow(book.getSheetByName('AuditLog'), [
      now, 'SYSTEM', 'SESSION_REPORT_SENT', 'SESSION', session.id, '{}',
      JSON.stringify({to: session.email}), ready ? '' : 'Sent without the robot',
    ]);
  });
  return sent;
}
