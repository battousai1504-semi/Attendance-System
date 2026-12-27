/* Robots: who they are, how they are doing, and their secrets. */

const DEVICE_OFFLINE_AFTER_SECONDS = 180;

function authenticateDevice(payload, spreadsheet) {
  const deviceId = requiredText(payload, 'device_id', 40);
  if (!/^[A-Za-z0-9._:-]+$/.test(deviceId)) {
    throw new ApiError('invalid_schema', false);
  }
  const token = String(payload.token || '');
  if (token.length < 32 || token.length > 127) {
    throw new ApiError('unauthorized', false);
  }

  const devices = spreadsheet.getSheetByName('Devices');
  const rowNumber = findExactRow(devices, 1, deviceId);
  if (rowNumber) {
    const row = devices.getRange(rowNumber, 1, 1, V2_SCHEMAS.Devices.length)
      .getValues()[0];
    if (!enabledValue(row[1])) throw new ApiError('device_disabled', false);
    if (!constantTimeEqual(hashSecret(token), row[2])) {
      throw new ApiError('unauthorized', false);
    }
    return {device_id: deviceId, token: token, row: rowNumber};
  }

  const properties = PropertiesService.getScriptProperties();
  const legacyAllowed = properties.getProperty('ALLOW_LEGACY_TOKEN') !== 'false';
  const legacyToken = properties.getProperty('API_TOKEN') || '';
  if (!legacyAllowed || legacyToken.length < 32 ||
      !constantTimeEqual(token, legacyToken)) {
    throw new ApiError('unauthorized', false);
  }
  return {device_id: deviceId, token: token, row: 0};
}

function updateDevice(spreadsheet, auth, values) {
  const sheet = spreadsheet.getSheetByName('Devices');
  const now = new Date();
  let row;
  if (auth.row) {
    row = sheet.getRange(auth.row, 1, 1, V2_SCHEMAS.Devices.length)
      .getValues()[0];
  } else {
    row = [auth.device_id, true, hashSecret(auth.token), '', '', '', '', '', '',
      '', '', '', now, 'ONLINE', '', ''];
    sheet.appendRow(row);
    auth.row = sheet.getLastRow();
  }
  noteAbsence(spreadsheet, auth.device_id, row, values.uptime_seconds, now);
  row[3] = now;
  if (values.firmware_version !== undefined) row[4] = safeSheetText(values.firmware_version);
  if (values.rssi !== undefined) row[5] = values.rssi;
  if (values.free_heap !== undefined) row[6] = values.free_heap;
  if (values.free_psram !== undefined) row[7] = values.free_psram;
  if (values.pending_events !== undefined) row[8] = values.pending_events;
  if (values.uptime_seconds !== undefined) row[9] = values.uptime_seconds;
  if (values.last_error !== undefined) row[10] = safeSheetText(values.last_error);
  row[11] = now;
  row[13] = enabledValue(row[1]) ? 'ONLINE' : 'DISABLED';
  if (values.sync_latency_ms !== undefined) row[14] = values.sync_latency_ms;
  if (values.consecutive_failures !== undefined) {
    row[15] = values.consecutive_failures;
  }
  sheet.getRange(auth.row, 1, 1, V2_SCHEMAS.Devices.length).setValues([row]);
}

function secondsApart(from, to) {
  return (to - from) / 1000;
}

/** Records that a robot is back after a silence, and since when it has been
 * switched on: that tells a power cut from an internet cut. If its first
 * request does not say, the empty uptime makes the next heartbeat add it. */
function noteAbsence(book, deviceId, row, uptime, now) {
  const seen = asDate(row[3] || NaN);
  const back = !seen || secondsApart(seen, now) > DEVICE_OFFLINE_AFTER_SECONDS;
  const known = uptime !== undefined;
  if (!back && !(known && row[9] === '')) return;
  if (!known) row[9] = '';
  appendAuditRow(book.getSheetByName('AuditLog'), [
    now, deviceId, 'ROBOT_BACK', 'DEVICE', deviceId,
    JSON.stringify(back ? {last_seen: seen ? seen.toISOString() : null} : {}),
    JSON.stringify(known ? {on_since: new Date(now.getTime() - uptime * 1000).toISOString()} : {}), '',
  ]);
}

/** The silences of a robot: [{from, to, on_since}]. */
function robotAbsences(auditRows, deviceId) {
  const absences = [];
  auditRows.forEach((row) => {
    if (String(row[2]) !== 'ROBOT_BACK' || plainCell(row[4]) !== deviceId) return;
    let before = {};
    let after = {};
    try { [before, after] = [JSON.parse(row[5]), JSON.parse(row[6])]; } catch (error) { return; }
    if (before.last_seen !== undefined) {
      absences.push({from: new Date(before.last_seen || 0), to: asDate(row[0]), on_since: null});
    }
    const since = after.on_since && new Date(after.on_since);
    absences.forEach((absence) => {
      if (since && !absence.on_since && since <= absence.to) absence.on_since = since;
    });
  });
  return absences;
}

function handleHeartbeat(payload, auth, spreadsheet) {
  const firmwareVersion = requiredText(payload, 'firmware_version', 32);
  const values = {
    firmware_version: firmwareVersion,
    uptime_seconds: integerField(payload, 'uptime_seconds', 0, 2147483647),
    rssi: integerField(payload, 'rssi', -127, 0),
    free_heap: integerField(payload, 'free_heap', 0, 2147483647),
    free_psram: integerField(payload, 'free_psram', 0, 2147483647),
    pending_events: integerField(payload, 'pending_events', 0, 1000000),
    sync_latency_ms: optionalIntegerField(
      payload, 'sync_latency_ms', 0, 3600000,
    ),
    consecutive_failures: optionalIntegerField(
      payload, 'consecutive_failures', 0, 2147483647,
    ),
    last_error: optionalText(payload, 'last_error', 160),
  };
  updateDevice(spreadsheet, auth, values);
  SpreadsheetApp.flush();
  return successResponse({
    device_id: auth.device_id,
    server_time: new Date().toISOString(),
  });
}

function calculatedDeviceStatus(row, now) {
  if (!enabledValue(row[1])) return 'DISABLED';
  const lastSeen = asDate(row[3]);
  if (!lastSeen) return 'OFFLINE';
  const ageSeconds = Math.max(0, (now.getTime() - lastSeen.getTime()) / 1000);
  return ageSeconds <= DEVICE_OFFLINE_AFTER_SECONDS ? 'ONLINE' : 'OFFLINE';
}

function refreshDeviceStatusesInSpreadsheet(spreadsheet, now, existingRows) {
  const sheet = spreadsheet.getSheetByName('Devices');
  const rows = existingRows || allDataRows(sheet, V2_SCHEMAS.Devices.length);
  let changed = 0;
  rows.forEach((row, index) => {
    const status = calculatedDeviceStatus(row, now);
    if (String(row[13] || '') === status) return;
    sheet.getRange(index + 2, 14).setValue(status);
    row[13] = status;
    changed++;
  });
  return changed;
}

/**
 * Creates or rotates one device secret without storing the plaintext in a
 * sheet. Set BOOTSTRAP_DEVICE_ID and BOOTSTRAP_DEVICE_SECRET in Script
 * Properties, run this function once, then the plaintext property is deleted.
 */
function provisionDeviceFromProperties() {
  requireV2Schema();
  const properties = PropertiesService.getScriptProperties();
  const deviceId = String(properties.getProperty('BOOTSTRAP_DEVICE_ID') || '').trim();
  const secret = String(properties.getProperty('BOOTSTRAP_DEVICE_SECRET') || '');
  if (!/^[A-Za-z0-9._:-]{1,40}$/.test(deviceId) ||
      secret.length < 32 || secret.length > 127) {
    throw new Error('Set valid BOOTSTRAP_DEVICE_ID and 32-127 char BOOTSTRAP_DEVICE_SECRET');
  }

  const lock = LockService.getScriptLock();
  if (!lock.tryLock(30000)) throw new Error('Could not acquire device lock');
  try {
    const spreadsheet = getConfiguredSpreadsheet();
    const sheet = spreadsheet.getSheetByName('Devices');
    let rowNumber = findExactRow(sheet, 1, deviceId);
    const now = new Date();
    let row;
    if (rowNumber) {
      row = sheet.getRange(rowNumber, 1, 1, V2_SCHEMAS.Devices.length)
        .getValues()[0];
    } else {
      row = [deviceId, true, '', '', '', '', '', '', '', '', '', now, now,
        'OFFLINE', '', ''];
      sheet.appendRow(row);
      rowNumber = sheet.getLastRow();
    }
    row[1] = true;
    row[2] = hashSecret(secret);
    row[11] = now;
    row[12] = now;
    sheet.getRange(rowNumber, 1, 1, V2_SCHEMAS.Devices.length).setValues([row]);
    properties.deleteProperty('BOOTSTRAP_DEVICE_SECRET');
    SpreadsheetApp.flush();
    return {ok: true, device_id: deviceId, secret_rotated: true};
  } finally {
    lock.releaseLock();
  }
}

function readDevices(book) {
  return allDataRows(book.getSheetByName('Devices'), V2_SCHEMAS.Devices.length)
    .filter((row) => String(row[0] || ''))
    .map((row) => ({
      id: String(row[0]), enabled: enabledValue(row[1]), last_seen: asDate(row[3] || NaN),
      version: String(row[4] || ''), rssi: row[5] === '' ? null : Number(row[5]),
      pending: row[8] === '' ? null : Number(row[8]), last_error: plainCell(row[10]),
    }));
}
