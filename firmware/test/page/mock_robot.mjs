// A pretend robot that speaks the setup page's API (components/portal/src/api.c).
import http from 'node:http';
import fs from 'node:fs';

const page = fs.readFileSync(new URL('../../components/portal/www/setup.html', import.meta.url));

export function startRobot(options = {}) {
  const robot = {
    configured: true, online: false, ssid: '', connect: 'idle', audio: true, finished: false,
    password: 'truonghoc1', twins: [2, 3], requests: [],
    students: ['Lý Văn Tèo', 'Nguyễn Thị Minh Ánh', 'Vũ Đình Mẫu', 'Trần Dũng']
      .map((name, i) => ({ id: i + 1, name, class: '5A1', photos: 0 })),
    capture: { state: 'idle', hint: '', id: 0, photos: 0, countdown: 0, lookalike: 0 },
    ...options,
  };
  const later = (ms, action) => setTimeout(action, ms);

  function connect(form) {
    robot.connect = 'joining';
    later(600, () => {
      if (form.get('password') !== robot.password) { robot.connect = 'wrong_password'; return; }
      robot.connect = 'checking';
      later(600, () => { robot.connect = 'saved'; robot.online = true; robot.ssid = form.get('ssid'); });
    });
  }
  function capture(form) {
    const id = Number(form.get('id'));
    if (id === 0) { robot.capture = { ...robot.capture, state: 'idle', id: 0 }; return; }
    const set = (state, extra = {}) => {
      robot.capture = { state, hint: '', id, photos: 0, countdown: 0, lookalike: 0, ...extra };
    };
    set('countdown', { countdown: 3 });
    later(500, () => set('countdown', { countdown: 1 }));
    later(1000, () => set('taking', { hint: 'too_far' }));
    const other = robot.twins.includes(id) && robot.twins.find((t) => t !== id);
    if (other && robot.students[other - 1].photos && form.get('force') !== '1') {
      later(1500, () => set('lookalike', { lookalike: other }));
      return;
    }
    later(1500, () => set('taking', { photos: 2 }));
    later(2000, () => { robot.students[id - 1].photos = 3; set('done', { photos: 3 }); });
  }
  const handlers = {
    'GET /api/state': () => ({
      ok: true, configured: robot.configured, online: robot.online, rssi: -50, ssid: robot.ssid,
      connect: robot.connect, students: robot.students.length,
      enrolled: robot.students.filter((s) => s.photos).length, audio: robot.audio,
      device: 'robot-01', speaker: true, version: '4.0.0-dev', capture: robot.capture,
    }),
    'GET /api/students': () => ({ ok: true, students: robot.students }),
    'GET /api/networks': () => ({ ok: true, networks: [
      { ssid: 'Truong TH Kim Dong', rssi: -48, open: false },
      { ssid: 'Phòng Giáo Viên', rssi: -70, open: false }, { ssid: 'Quan net', rssi: -84, open: true }] }),
    'POST /api/connect': (form) => { connect(form); return { ok: true }; },
    'POST /api/capture': (form) => { capture(form); return { ok: true }; },
    'POST /api/audio': () => ({ ok: true }),
    'POST /api/finish': () => { robot.finished = true; return { ok: true }; },
  };
  const server = http.createServer((request, response) => {
    let body = '';
    request.on('data', (chunk) => { body += chunk; });
    request.on('end', () => {
      if (request.url === '/') {
        response.setHeader('Content-Type', 'text/html; charset=utf-8');
        response.end(page);
        return;
      }
      const key = request.method + ' ' + request.url;
      if (!handlers[key]) { response.statusCode = 302; response.setHeader('Location', '/'); response.end(); return; }
      if (request.method === 'POST') robot.requests.push(key + ' ' + body);
      response.setHeader('Content-Type', 'application/json');
      response.end(JSON.stringify(handlers[key](new URLSearchParams(body))));
    });
  });
  return new Promise((resolve) => server.listen(0, '127.0.0.1', () => {
    resolve({ robot, url: `http://127.0.0.1:${server.address().port}/`, close: () => server.close() });
  }));
}
