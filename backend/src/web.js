/* The web address: robots and the teacher's page send POST requests, the
 * installer opens ?view=dashboard. */

const API_VERSION = 2;
const LEGACY_API_VERSION = 'phase1-v2';
const ROBOT_REQUESTS = {
  attendance: handleAttendance,
  attendance_batch: handleAttendanceBatch,
  heartbeat: handleHeartbeat,
  session_sync: handleSessionSync,
  ota_manifest: handleOtaManifest,
};

function normalizedApiVersion(payload) {
  const value = payload.api_version;
  if (value == null || value === '' || value === LEGACY_API_VERSION || value === 1) return 1;
  if (String(value) === String(API_VERSION)) return API_VERSION;
  throw new ApiError('unsupported_api_version', false);
}

function doPost(e) {
  try {
    if (!e || !e.postData || !e.postData.contents) return errorResponse('missing_body', false);
    let payload;
    try {
      payload = JSON.parse(e.postData.contents);
    } catch (error) {
      return errorResponse('invalid_json', false);
    }
    if (!payload || Array.isArray(payload) || typeof payload !== 'object') {
      return errorResponse('invalid_body', false);
    }
    requireV2Schema();
    const requestVersion = normalizedApiVersion(payload);
    const type = String(payload.type || 'attendance');
    if (Object.keys(TEACHER_REQUESTS).includes(type)) return handleTeacher(type, payload);
    if (!Object.keys(ROBOT_REQUESTS).includes(type)) {
      throw new ApiError('unknown_request_type', false);
    }
    const lock = LockService.getScriptLock();
    if (!lock.tryLock(10000)) return errorResponse('busy', true);
    try {
      const book = getConfiguredSpreadsheet();
      return ROBOT_REQUESTS[type](payload, authenticateDevice(payload, book), book, requestVersion);
    } finally {
      lock.releaseLock();
    }
  } catch (error) {
    if (error instanceof ApiError) return errorResponse(error.code, error.retryable);
    console.error(error);
    return errorResponse('internal_error', true);
  }
}

function doGet(e) {
  if (e && e.parameter && e.parameter.view === 'dashboard') {
    return HtmlService.createHtmlOutputFromFile('Dashboard')
      .setTitle('Quản trị điểm danh')
      .addMetaTag('viewport', 'width=device-width, initial-scale=1');
  }
  const token = PropertiesService.getScriptProperties().getProperty('API_TOKEN') || '';
  let sheetReady = false;
  try {
    sheetReady = v2SheetsReady();
  } catch (error) {
    console.error(error);
  }
  const configured = token.length >= 32 && sheetReady;
  return jsonResponse({
    ok: configured,
    service: 'robot-attendance',
    api_version: API_VERSION,
    schema_version: SCHEMA_VERSION,
    configured: configured,
    sheet_ready: sheetReady,
  });
}
