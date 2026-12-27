/* The installer's login. Teachers use a private link instead (links.js). */

const DASHBOARD_SESSION_SECONDS = 21600;
const DASHBOARD_LOGIN_WINDOW_SECONDS = 900;

function dashboardPasswordHash(salt, password) {
  // Iteration slows offline guessing if Script Properties are ever disclosed.
  let digest = String(salt) + ':' + String(password);
  for (let index = 0; index < 512; index++) digest = hashSecret(digest);
  return digest;
}

function loginDashboard(username, password) {
  const properties = PropertiesService.getScriptProperties();
  const name = String(username || '').trim();
  const secret = String(password || '');
  const cache = CacheService.getScriptCache();
  const limitKey = 'dashboard-login:' + hashSecret(name.toLowerCase()).slice(0, 32);
  const failures = Number(cache.get(limitKey) || 0);
  if (failures >= 5) throw new Error('dashboard_login_limited');
  const configuredName = properties.getProperty('DASHBOARD_USERNAME') || '';
  const salt = properties.getProperty('DASHBOARD_PASSWORD_SALT') || '';
  const expected = properties.getProperty('DASHBOARD_PASSWORD_HASH') || '';
  const valid = name.length <= 80 && name === configuredName && salt && expected &&
    secret.length >= 8 && secret.length <= 127 &&
    constantTimeEqual(dashboardPasswordHash(salt, secret), expected);
  if (!valid) {
    cache.put(limitKey, String(failures + 1), DASHBOARD_LOGIN_WINDOW_SECONDS);
    throw new Error('dashboard_login_failed');
  }
  cache.remove(limitKey);
  const token = Utilities.getUuid() + Utilities.getUuid();
  cache.put('dashboard-session:' + hashSecret(token),
    JSON.stringify({name: name,
      credential_version: properties.getProperty('DASHBOARD_CREDENTIAL_VERSION')}),
    DASHBOARD_SESSION_SECONDS);
  return {token: token, teacher_name: name, expires_in: DASHBOARD_SESSION_SECONDS};
}

function logoutDashboard(token) {
  const value = String(token || '');
  if (value.length === 72) {
    CacheService.getScriptCache().remove('dashboard-session:' + hashSecret(value));
  }
  return {ok: true};
}

function requireDashboardAccess(token) {
  const value = String(token || '');
  const session = value.length === 72
    ? CacheService.getScriptCache().get('dashboard-session:' + hashSecret(value))
    : null;
  let account = null;
  try { account = JSON.parse(session || 'null'); } catch (error) {}
  const properties = PropertiesService.getScriptProperties();
  if (!account || !account.name ||
      account.name !== properties.getProperty('DASHBOARD_USERNAME') ||
      !account.credential_version ||
      account.credential_version !==
        properties.getProperty('DASHBOARD_CREDENTIAL_VERSION')) {
    throw new Error('dashboard_unauthorized');
  }
  return account.name;
}

/** Installs the teacher account from one-time Script Properties. */
function provisionDashboardAccountFromProperties() {
  const properties = PropertiesService.getScriptProperties();
  const name = String(properties.getProperty('BOOTSTRAP_TEACHER_USERNAME') || '').trim();
  const password = String(properties.getProperty('BOOTSTRAP_TEACHER_PASSWORD') || '');
  if (!name || name.length > 80 || password.length < 8 || password.length > 127) {
    throw new Error('Set BOOTSTRAP_TEACHER_USERNAME and BOOTSTRAP_TEACHER_PASSWORD');
  }
  const salt = Utilities.getUuid();
  properties.setProperty('DASHBOARD_USERNAME', name);
  properties.setProperty('DASHBOARD_PASSWORD_SALT', salt);
  properties.setProperty('DASHBOARD_PASSWORD_HASH', dashboardPasswordHash(salt, password));
  properties.setProperty('DASHBOARD_CREDENTIAL_VERSION', Utilities.getUuid());
  properties.deleteProperty('BOOTSTRAP_TEACHER_USERNAME');
  properties.deleteProperty('BOOTSTRAP_TEACHER_PASSWORD');
  properties.deleteProperty('DASHBOARD_ACCESS_HASH');
  properties.deleteProperty('BOOTSTRAP_DASHBOARD_KEY');
  return {ok: true, teacher_name: name};
}
