'use strict';
/* The teacher's page. It holds nothing about any class: the private link
 * carries, after the #, the address of the school's own Google server (s)
 * and a key (k). See docs/SPECIFICATION.md section 3. */

const REFRESH_MS = 60000;
const RETRY_MS = [1500, 4000];
const TIMEOUT_MS = 30000;
const HERE = ['PRESENT', 'LATE'];
const WORDS = {
  PRESENT: '✓ Có mặt', LATE: '✓ Đi trễ', EXCUSED: 'Nghỉ có phép', ABSENT: 'Vắng không phép',
  NOT_YET: 'Chưa đến', UNKNOWN: 'Chưa rõ',
};
const RECORDED = { PRESENT: 'em có mặt', LATE: 'em đi trễ', EXCUSED: 'nghỉ có phép', ABSENT: 'vắng không phép' };
const ANSWERS = [['PRESENT', 'Có mặt'], ['LATE', 'Đi trễ'], ['EXCUSED', 'Nghỉ có phép'], ['ABSENT', 'Vắng không phép']];

const $ = (id) => document.getElementById(id);
const store = {
  get(key) { try { return JSON.parse(localStorage.getItem(key)); } catch { return null; } },
  set(key, value) { try { localStorage.setItem(key, JSON.stringify(value)); } catch { /* private window */ } },
};

const link = readLink();
let tab = 'today';
let today = null;      // the current session as the server sees it
let past = null;       // a past session being looked at
let history = null;    // the list of past sessions
let problem = '';      // '', 'offline' or 'link'
let queue = [];        // marks not saved yet, oldest first
let failed = [];       // marks that could not be saved
let saving = false;
let changes = 0;       // counts marks made and saved; older answers are dropped

function readLink() {
  const given = new URLSearchParams(location.hash.slice(1));
  const found = { s: given.get('s'), k: given.get('k') };
  if (/^[\w-]{20,200}$/.test(found.s) && /^[0-9a-f]{64}$/.test(found.k)) {
    store.set('link', found);
    return found;
  }
  return store.get('link');
}

/* ---- talking to the server ---- */

async function ask(type, extra) {
  // AbortSignal.timeout would need iOS 16; teachers' phones may be older.
  const abort = new AbortController();
  const timer = setTimeout(() => abort.abort(), TIMEOUT_MS);
  try {
    return await send({ type, key: link.k, ...extra }, abort.signal);
  } finally {
    clearTimeout(timer);
  }
}

async function send(request, signal) {
  const response = await fetch(`https://script.google.com/macros/s/${link.s}/exec`, {
    method: 'POST',
    // text/plain needs no preflight, which Google does not answer.
    headers: { 'Content-Type': 'text/plain' },
    body: JSON.stringify(request),
    credentials: 'omit',
    signal,
  });
  const answer = await response.json();
  if (!answer.ok) throw Object.assign(new Error(answer.error), { code: answer.error, final: !answer.retryable });
  return answer;
}

function fail(error) {
  problem = error.code === 'link_invalid' ? 'link' : 'offline';
}

function show(view) {
  problem = '';
  if (view.current) {
    if (past && past.session_id === view.session_id) past = null;
    today = view;
    store.set('help', view.help);
  } else if (past && past.session_id === view.session_id) {
    past = view;
  }
}

async function refresh() {
  if (!link || saving || queue.length) return;
  if (tab === 'past' && !past && !history) {
    await loadHistory();
    return;
  }
  const started = changes;
  const session = past ? past.session_id : '';
  try {
    const { view } = await ask('teacher_view', session ? { session_id: session } : {});
    if (started !== changes) return; // a tap was made meanwhile; its own answer is newer
    show(view);
  } catch (error) {
    if (started === changes) fail(error);
  }
  draw();
}

async function loadHistory() {
  try {
    history = (await ask('teacher_history')).sessions;
    problem = '';
  } catch (error) {
    fail(error);
  }
  draw();
}

async function openPast(session) {
  past = { session_id: session.session_id, title: session.title, students: null };
  draw();
  scrollTo(0, 0);
  await refresh();
}

/* ---- marks ---- */

/* view: the list the teacher was looking at. It may have been replaced since. */
function mark(ids, status, view = shown()) {
  const session = view.session_id;
  const others = (item) => item.session !== session || !item.ids.some((id) => ids.includes(id));
  failed = failed.filter(others);
  queue.push({ session, ids, status, as_of: view.as_of });
  changes++;
  draw();
  save();
}

async function save() {
  if (saving) return;
  saving = true;
  while (queue.length) {
    const item = queue[0];
    let answer = null;
    for (let attempt = 0; !answer; attempt++) {
      try {
        answer = await ask('teacher_mark', { session_id: item.session, student_ids: item.ids, status: item.status, as_of: item.as_of });
      } catch (error) {
        if (error.code === 'link_invalid') problem = 'link';
        if (error.final || attempt >= RETRY_MS.length) break;
        await new Promise((resolve) => setTimeout(resolve, RETRY_MS[attempt]));
      }
    }
    queue.shift();
    changes++;
    if (answer) {
      history = null;
      show(answer.view);
    } else if (!queue.some((later) => later.session === item.session && item.ids.every((id) => later.ids.includes(id)))) {
      failed.push(item);
    }
    draw();
  }
  saving = false;
  if (past && !past.students) refresh(); // opened meanwhile
}

function retry(item) {
  failed = failed.filter((other) => other !== item);
  queue.push(item);
  changes++;
  draw();
  save();
}

/* The view with the taps that are still on their way to the server. */
function children(view) {
  return view.students.map((child) => {
    const mine = (item) => item.session === view.session_id && item.ids.includes(child.id);
    const item = queue.filter(mine).pop() || failed.find(mine);
    if (!item) return child;
    const cleared = item.status === 'CLEAR';
    return {
      ...child, status: cleared ? child.seen : item.status, marked: !cleared,
      failed: failed.includes(item) ? item : null,
    };
  });
}

const shown = () => past || today;

/* ---- building the screen ---- */

function el(tag, className, ...content) {
  const node = document.createElement(tag);
  if (className) node.className = className;
  node.append(...content.filter((part) => part !== null && part !== undefined && part !== false));
  return node;
}

/* replaceChildren would need iOS 14. */
function fill(node, ...parts) {
  node.textContent = '';
  node.append(...parts);
}

function button(text, onclick, className = '') {
  const node = el('button', `btn ${className}`.trim(), text);
  node.type = 'button';
  node.onclick = onclick;
  return node;
}

function callButton() {
  const help = (today && today.help) || store.get('help');
  if (!help || !help.phone) return null;
  const node = el('a', 'btn', `Gọi ${help.name || 'người giúp'}: ${help.phone}`);
  node.href = `tel:${help.phone.replace(/[^\d+]/g, '')}`;
  return node;
}

function answer(headline, waiting, ...lines) {
  return el('div', waiting ? 'answer wait' : 'answer', el('strong', '', headline),
    ...lines.filter(Boolean).map((line) => el('p', '', line)));
}

function childCard(child, ...content) {
  const node = el('li', 'card', ...content);
  node.dataset.child = child.id;
  return node;
}

function notSaved(child) {
  return [el('p', 'note', 'Chưa lưu được. Xem điện thoại có mạng không.'),
    button('Thử lại', () => retry(child.failed), 'main')];
}

/* A child the robot has not seen. After a tap the card stays in its place
 * and says what was recorded. */
function missingCard(child, phase) {
  const name = el('p', 'name', child.name);
  if (child.failed) {
    const node = childCard(child, name, ...notSaved(child));
    node.classList.add('failed');
    return node;
  }
  if (child.marked) {
    const node = childCard(child, name, el('p', 'note', `✓ Đã ghi: ${RECORDED[child.status]}`),
      button('Bấm nhầm, sửa lại', () => mark([child.id], 'CLEAR')));
    node.classList.add('saved');
    if (HERE.includes(child.status)) node.classList.add('here');
    return node;
  }
  if (phase === 'before') return childCard(child, name, button('Nghỉ có phép', () => mark([child.id], 'EXCUSED')));
  const away = child.status === 'UNKNOWN'
    ? button('Em vắng', () => question(child)) : button('Nghỉ có phép', () => mark([child.id], 'EXCUSED'));
  return childCard(child, name, el('div', 'pair', away, button('Em có mặt', () => mark([child.id], 'PRESENT'))));
}

function robotAlarm(view, unknown) {
  const help = view.help.name || 'người lắp robot';
  const since = view.robot.last_contact;
  return el('div', 'alarm',
    el('b', '', since ? `Không liên lạc được với robot từ ${since}` : 'Chưa liên lạc được với robot'),
    el('ol', '', el('li', '', '1. Xem robot còn cắm điện không.'), el('li', '', '2. Xem Wi-Fi của trường có chạy không.'),
      el('li', '', `3. Vẫn không được thì gọi ${help}.`)),
    unknown > 0 && el('p', '', 'Thầy cô ghi các em vắng, rồi bấm “Các em còn lại đều có mặt”.'),
    callButton());
}

function footer(...lines) {
  const call = callButton();
  return el('div', 'foot', ...lines.map((line) => el('p', '', line)), call && el('p', '', 'Cần giúp, xin gọi:'), call);
}

function drawToday(view) {
  if (view.kind === 'weekend') {
    return [answer('Hôm nay nghỉ', false, `Sáng ${view.next} robot tự điểm danh từ 6:00. Thầy cô không cần bấm gì.`), footer()];
  }
  if (view.kind === 'off') {
    return [answer('Buổi này nghỉ', false, 'Robot không điểm danh buổi này.'), footer('Nếu các em vẫn đi học, xin gọi để được giúp.')];
  }
  const all = children(view);
  const count = (...statuses) => all.filter((child) => statuses.includes(child.status)).length;
  const here = count(...HERE);
  const unknown = count('UNKNOWN');
  const gone = count('ABSENT', 'EXCUSED');
  const excused = count('EXCUSED') ? ` Nghỉ có phép ${count('EXCUSED')} em.` : '';
  const over = view.phase === 'over' && 'Buổi học đã kết thúc.';
  const sending = view.robot.sending > 0 && `Robot còn đang gửi ${view.robot.sending} em. Xin chờ vài phút.`;
  const parts = [];
  if (view.robot.trouble) parts.push(robotAlarm(view, unknown));
  if (view.phase === 'before') {
    parts.push(answer(`Đã đến ${here} em`, false,
      `Còn ${count('NOT_YET')} em chưa đến.${excused} Vào học lúc ${view.starts}.`, sending));
  } else if (unknown === all.length) {
    parts.push(answer('Chưa có em nào điểm danh', true, 'Nếu hôm nay nghỉ học thì không cần làm gì.', over, sending));
  } else {
    const headline = [gone && `vắng ${gone} em`, unknown && `chưa rõ ${unknown} em`].filter(Boolean).join(', ') || 'đủ cả lớp';
    parts.push(answer(headline[0].toUpperCase() + headline.slice(1), gone + unknown > 0,
      `Có mặt ${here}/${all.length} em.${excused}`, over, sending));
  }
  const missing = all.filter((child) => !HERE.includes(child.status) || !HERE.includes(child.seen));
  if (missing.length) {
    parts.push(el('h2', '', view.phase === 'before' ? 'Các em chưa đến' : unknown ? 'Các em chưa rõ' : 'Các em vắng'),
      el('ul', '', ...missing.map((child) => missingCard(child, view.phase))));
  }
  if (unknown) {
    parts.push(button('Các em còn lại đều có mặt', () =>
      mark(all.filter((child) => child.status === 'UNKNOWN').map((child) => child.id), 'PRESENT'), 'main'));
  }
  const late = all.filter((child) => child.status === 'LATE' && child.seen === 'LATE');
  if (late.length) {
    parts.push(el('h2', '', 'Các em đi trễ'), el('ul', '', ...late.map((child) => {
      const node = childCard(child, el('p', 'name', child.name), el('span', '', child.time));
      node.classList.add('row');
      return node;
    })));
  }
  parts.push(footer('Robot ghi sai em nào thì bấm “Cả lớp” ở dưới để sửa.',
    `Danh sách tự cập nhật. Lần cuối lúc ${view.updated}.`));
  return parts;
}

function drawClass(view) {
  if (view.kind !== 'session') return drawToday(view);
  return [el('p', '', 'Bấm “Sửa” nếu robot ghi sai.'), el('ul', 'list', ...children(view).map((child) => {
    if (child.failed) {
      const node = childCard(child, el('p', 'name', child.name), ...notSaved(child));
      node.classList.add('failed');
      return node;
    }
    const time = child.status === 'LATE' && child.time ? `, ${child.time}` : '';
    const node = childCard(child, el('div', '', el('p', 'name', child.name),
      el('p', `status ${child.status}`, WORDS[child.status] + time)), button('Sửa', () => question(child)));
    node.classList.add('row');
    return node;
  }))];
}

function drawPast() {
  if (past) {
    return [el('div', 'card', el('p', '', 'Đang xem buổi trước:'), el('p', 'name', past.title),
      button('Về hôm nay', () => go('today'), 'main')), ...(past.students ? drawClass(past) : [waiting()])];
  }
  if (!history) return [waiting()];
  if (!history.length) return [el('p', '', 'Chưa có buổi nào trước đây.')];
  return [el('ul', '', ...history.map((session) => {
    const words = [session.missing.length && `Vắng: ${session.missing.join(', ')}`,
      session.unknown && `Chưa rõ ${session.unknown} em`].filter(Boolean).join('. ') || 'Đủ cả lớp';
    return el('li', 'card', el('p', 'name', session.title), el('p', 'note', words),
      button('Xem và sửa', () => openPast(session)));
  }))];
}

const waiting = () => (problem ? null : el('p', '', 'Đang mở danh sách…'));

function problemCard() {
  if (problem === 'link') {
    return el('div', 'alarm', el('b', '', 'Đường dẫn này không còn dùng được'),
      el('p', '', 'Xin gọi để được gửi đường dẫn mới.'), callButton());
  }
  const again = button('Thử lại', refresh, 'main');
  return shown()
    ? el('div', 'alarm', el('b', '', 'Chưa cập nhật được danh sách'), el('p', '', 'Xem điện thoại có mạng không.'), again)
    : el('div', 'alarm', el('b', '', 'Không mở được danh sách'), el('p', '', 'Xem điện thoại có mạng không, rồi bấm “Thử lại”.'), again);
}

function draw() {
  const main = $('view');
  const place = remember();
  const locked = !link || problem === 'link';
  const view = shown();
  $('tabs').hidden = locked || !today;
  $('class').textContent = today ? `Lớp ${today.class_id}` : 'Điểm danh';
  $('when').textContent = locked ? '' : tab === 'past' && !past ? 'Các buổi trước' : view ? view.title : '';
  document.querySelectorAll('nav button').forEach((node) => {
    if (node.dataset.tab === tab) node.setAttribute('aria-current', 'page');
    else node.removeAttribute('aria-current');
  });
  let parts;
  if (!link) {
    parts = [answer('Điểm danh', false, 'Thầy cô mở trang này bằng đường dẫn riêng đã được gửi cho thầy cô.')];
  } else if (locked) {
    parts = [problemCard()];
  } else {
    parts = [problem && problemCard()];
    if (tab === 'past') parts.push(...drawPast());
    else if (!today) parts.push(waiting());
    else parts.push(...(tab === 'class' ? drawClass(today) : drawToday(today)));
  }
  if (locked) $('ask').hidden = true;
  fill(main, ...parts.filter(Boolean));
  restore(place);
}

/* An update must not move what the teacher is reading: the first visible
 * card that is still there keeps its place, and a tapped card its focus. */
function remember() {
  const focused = document.activeElement && document.activeElement.closest('[data-child]');
  return {
    focus: focused && focused.dataset.child,
    cards: scrollY < 10 ? [] : [...document.querySelectorAll('[data-child]')]
      .map((node) => ({ id: node.dataset.child, top: node.getBoundingClientRect().top }))
      .filter((card) => card.top > -40),
  };
}

function restore(place) {
  const find = (id) => document.querySelector(`[data-child="${CSS.escape(id)}"]`);
  const card = place.cards.find(({ id }) => find(id));
  if (card) scrollBy(0, find(card.id).getBoundingClientRect().top - card.top);
  const target = place.focus && find(place.focus);
  if (target && target.querySelector('button')) target.querySelector('button').focus({ preventScroll: true });
}

function question(child) {
  const box = $('ask');
  const close = () => { box.hidden = true; };
  const name = el('p', 'name', child.name);
  name.id = 'ask-name';
  const view = shown();
  const title = view.title;
  const body = el('div', '', el('p', '', `Sửa điểm danh, ${title[0].toLowerCase()}${title.slice(1)}`), name,
    ...ANSWERS.map(([status, words]) => {
      const node = button((child.status === status ? '✓ ' : '') + words, () => { close(); mark([child.id], status, view); });
      node.setAttribute('aria-pressed', child.status === status);
      return node;
    }), button('Không sửa gì, quay lại', close, 'close'));
  fill(box, body);
  box.hidden = false;
  box.scrollTop = 0;
  body.querySelector('button').focus();
}

function go(next) {
  tab = next;
  past = null;
  if (tab === 'past') loadHistory();
  draw();
  scrollTo(0, 0);
}

document.querySelectorAll('nav button').forEach((node) => { node.onclick = () => go(node.dataset.tab); });
document.addEventListener('visibilitychange', () => { if (!document.hidden) refresh(); });
window.addEventListener('hashchange', () => location.reload()); // another link in the same tab
setInterval(() => { if (!document.hidden) refresh(); }, REFRESH_MS);
draw();
refresh();
