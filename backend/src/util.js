/* Answers, input checks, hashing and dates. */

class ApiError extends Error {
  constructor(code, retryable) {
    super(code);
    this.code = code;
    this.retryable = Boolean(retryable);
  }
}

function jsonResponse(value) {
  return ContentService
    .createTextOutput(JSON.stringify(value))
    .setMimeType(ContentService.MimeType.JSON);
}

function successResponse(value) {
  return jsonResponse(Object.assign({
    ok: true,
    retryable: false,
    api_version: API_VERSION,
  }, value || {}));
}

function errorResponse(code, retryable) {
  return jsonResponse({
    ok: false,
    error: code,
    retryable: Boolean(retryable),
    api_version: API_VERSION,
  });
}

function requiredText(payload, key, maxLength) {
  const value = String(payload[key] == null ? '' : payload[key]).trim();
  if (!value || value.length > maxLength) throw new ApiError('invalid_schema', false);
  return value;
}

function optionalText(payload, key, maxLength) {
  const value = String(payload[key] == null ? '' : payload[key]).trim();
  if (value.length > maxLength) throw new ApiError('invalid_schema', false);
  return value;
}

function integerField(payload, key, minimum, maximum) {
  const value = Number(payload[key]);
  if (!Number.isInteger(value) || value < minimum || value > maximum) {
    throw new ApiError('invalid_schema', false);
  }
  return value;
}

function optionalIntegerField(payload, key, minimum, maximum) {
  if (payload[key] === undefined || payload[key] === null || payload[key] === '') {
    return undefined;
  }
  return integerField(payload, key, minimum, maximum);
}

function safeSheetText(value) {
  const text = String(value == null ? '' : value);
  return /^[=+\-@]/.test(text) ? "'" + text : text;
}

function hashSecret(secret) {
  const bytes = Utilities.computeDigest(
    Utilities.DigestAlgorithm.SHA_256,
    String(secret),
    Utilities.Charset.UTF_8,
  );
  return bytes.map((value) => {
    return ((value + 256) % 256).toString(16).padStart(2, '0');
  }).join('');
}

function constantTimeEqual(left, right) {
  const a = String(left || '');
  const b = String(right || '');
  let different = a.length ^ b.length;
  const length = Math.max(a.length, b.length);
  for (let index = 0; index < length; index++) {
    different |= (a.charCodeAt(index % Math.max(a.length, 1)) || 0) ^
      (b.charCodeAt(index % Math.max(b.length, 1)) || 0);
  }
  return different === 0;
}

function enabledValue(value) {
  return value === true || value === 1 || String(value).toUpperCase() === 'TRUE';
}

function parseDeviceTimestamp(text) {
  if (!/^\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}$/.test(text)) {
    throw new ApiError('invalid_schema', false);
  }
  const value = new Date(text.replace(' ', 'T') + '+07:00');
  if (isNaN(value.getTime())) throw new ApiError('invalid_schema', false);
  return value;
}

function normalizedDeviceTimestamp(value) {
  if (value instanceof Date) {
    return Utilities.formatDate(value, 'Asia/Ho_Chi_Minh', 'yyyy-MM-dd HH:mm:ss');
  }
  return String(value == null ? '' : value).trim();
}

function attendanceCellDate(value) {
  if (value instanceof Date) return value;
  return parseDeviceTimestamp(normalizedDeviceTimestamp(value));
}

function asDate(value) {
  if (value instanceof Date) return value;
  const date = new Date(value);
  return isNaN(date.getTime()) ? null : date;
}

function cellDateIso(value) {
  const date = asDate(value);
  return date ? date.toISOString() : '';
}
