/* Software updates for the robot. */

function handleOtaManifest(payload, auth, spreadsheet) {
  const firmwareVersion = requiredText(payload, 'firmware_version', 32);
  updateDevice(spreadsheet, auth, {firmware_version: firmwareVersion});
  SpreadsheetApp.flush();

  const properties = PropertiesService.getScriptProperties();
  const enabled = String(properties.getProperty('OTA_ENABLED') || '')
    .toLowerCase() === 'true';
  if (!enabled) {
    return successResponse({
      available: false,
      current_version: firmwareVersion,
    });
  }

  const version = String(properties.getProperty('OTA_VERSION') || '').trim();
  const url = String(properties.getProperty('OTA_URL') || '').trim();
  const sizeText = String(properties.getProperty('OTA_SIZE') || '').trim();
  const sha256 = String(properties.getProperty('OTA_SHA256') || '')
    .trim().toLowerCase();
  const size = Number(sizeText);
  if (!/^[A-Za-z0-9._+-]{1,31}$/.test(version) ||
      !/^https:\/\/[^\s"\\]+$/.test(url) || url.length > 511 ||
      !/^\d+$/.test(sizeText) || !Number.isSafeInteger(size) ||
      size < 1 || size > 0x600000 || !/^[0-9a-f]{64}$/.test(sha256)) {
    throw new ApiError('ota_manifest_invalid', false);
  }
  if (version === firmwareVersion) {
    return successResponse({
      available: false,
      current_version: firmwareVersion,
      target_version: version,
    });
  }
  return successResponse({
    available: true,
    version: version,
    url: url,
    size: size,
    sha256: sha256,
  });
}
