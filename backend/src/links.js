/* Private links for teachers. The Links tab keeps only a fingerprint of the
 * key, so nobody who can read the Sheet can open a teacher's page. */

const LINKS_SHEET = 'Links';
const LINK_COLUMNS = ['Link ID', 'Class', 'Name', 'Key Hash', 'Created At', 'Last Used', 'Cancelled At'];
const LINK_UNUSED_DAYS = 180;
const DAY_MS = 86400000;
const DEFAULT_PAGE_URL = 'https://battousai1504-semi.github.io/Attendance-System/';

function readLinks(book) {
  return allDataRows(book.getSheetByName(LINKS_SHEET), LINK_COLUMNS.length).map((row, index) => ({
    id: String(row[0]), class_id: plainCell(row[1]), name: plainCell(row[2]), hash: String(row[3]),
    created: asDate(row[4] || NaN), used: asDate(row[5] || NaN), cancelled: Boolean(row[6]),
    row: index + 2,
  }));
}

function linkWorks(link, now) {
  const last = link.used || link.created;
  return !link.cancelled && Boolean(last) && now - last <= LINK_UNUSED_DAYS * DAY_MS;
}

/** Returns the link once; it cannot be shown again. The part after # holds
 * this server's address and the key, and is never sent to the page's host. */
function createTeacherLink(book, classId, name, now) {
  // Only /exec opens for teachers; /dev is the owner's test address.
  const server = /\/s\/([A-Za-z0-9_-]+)\/exec$/.exec(ScriptApp.getService().getUrl() || '');
  if (!server) throw new Error('Deploy the web app first');
  let sheet = book.getSheetByName(LINKS_SHEET);
  if (!sheet) {
    sheet = book.insertSheet(LINKS_SHEET);
    sheet.appendRow(LINK_COLUMNS);
    sheet.setFrozenRows(1);
  }
  const key = (Utilities.getUuid() + Utilities.getUuid()).replace(/-/g, '');
  const row = sheet.getLastRow() + 1;
  sheet.getRange(row, 1, 1, 4).setNumberFormat('@');
  sheet.getRange(row, 1, 1, LINK_COLUMNS.length).setValues([[
    Utilities.getUuid().slice(0, 8), safeSheetText(classId), safeSheetText(name), hashSecret(key), now, '', '',
  ]]);
  const page = PropertiesService.getScriptProperties().getProperty('TEACHER_PAGE_URL') || DEFAULT_PAGE_URL;
  return page + '#s=' + server[1] + '&k=' + key;
}

function cancelTeacherLink(book, linkId, now) {
  const link = readLinks(book).find((entry) => entry.id === String(linkId));
  if (!link) throw new Error('unknown_link');
  if (!link.cancelled) book.getSheetByName(LINKS_SHEET).getRange(link.row, 7).setValue(now);
}

function requireLink(book, key, now) {
  const text = String(key || '');
  const hash = /^[0-9a-f]{64}$/.test(text) ? hashSecret(text) : '';
  const link = hash && readLinks(book).find((entry) => constantTimeEqual(entry.hash, hash));
  if (!link || !linkWorks(link, now)) throw new ApiError('link_invalid', false);
  if (!link.used || now - link.used > DAY_MS) {
    book.getSheetByName(LINKS_SHEET).getRange(link.row, 6).setValue(now);
  }
  return link;
}
