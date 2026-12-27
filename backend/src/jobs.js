/* The one timed job, every five minutes. It keeps its v3 name, and so does
 * the function that installs it, so that going back to the v3 files only
 * needs that function to be run again. */

function closeExpiredSessions() {
  requireV2Schema();
  const lock = LockService.getScriptLock();
  if (!lock.tryLock(30000)) throw new Error('busy');
  try {
    const book = getConfiguredSpreadsheet();
    const now = new Date();
    refreshDeviceStatusesInSpreadsheet(book, now);
    const closed = closeEndedSessions(book, now);
    const opened = openTimetableSessions(book, now);
    SpreadsheetApp.flush();
    const reports = sendDueReports(book, now);
    SpreadsheetApp.flush();
    return {ok: true, closed: closed, opened: opened, reports: reports};
  } finally {
    lock.releaseLock();
  }
}

/** Run once after installing or updating: one job instead of three. */
function installPhase2Automation() {
  requireV2Schema();
  MailApp.getRemainingDailyQuota(); // asks for permission to send email now
  const handlers = ['closeExpiredSessions', 'refreshDeviceStatuses', 'sendClosedSessionReports'];
  ScriptApp.getProjectTriggers()
    .filter((trigger) => handlers.includes(trigger.getHandlerFunction()))
    .forEach((trigger) => ScriptApp.deleteTrigger(trigger));
  ScriptApp.newTrigger('closeExpiredSessions').timeBased().everyMinutes(5).create();
  return {ok: true};
}
