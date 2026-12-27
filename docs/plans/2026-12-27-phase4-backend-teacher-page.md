# Phase 4: server and teacher's page. Implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: superpowers:executing-plans, inline
> (the user's working method: one approval per phase, no subagents). Steps use
> checkbox (`- [ ]`) syntax for tracking.

**Goal:** a teacher opens an icon and sees who is missing; the server and robot
make that answer correct, also after an internet cut.

**Architecture:** the server is split into `backend/src/*.js`, joined into one
`Code.gs`. One pure function turns students, check-ins, marks and robot contact
into the status of each child; the page, the email and the CSV all use it. The
teacher's page is static (`web/teacher/`) and talks to `doPost`.

**Tech stack:** Apps Script V8, plain JavaScript, Node for tests and build,
headless Chrome for page tests, ESP-IDF 6.0.2 for the robot. No new dependency.

**Spec:** `docs/SPECIFICATION.md`

## Global constraints

- Existing Sheet tabs keep their exact columns. The only new tab is `Links`.
- v3 requests (`attendance`, `heartbeat`, `session_sync`, `ota_manifest`) keep
  their exact answers.
- Trigger handler `closeExpiredSessions` and installer function
  `installPhase2Automation` keep their names, so going back to the old files works.
- Teacher texts are Vietnamese, southern: "Đi trễ", "Nghỉ có phép", "Vắng không phép".
- Text at least 20 px, names 26 px, buttons 64 px high with 12 px between them,
  contrast at least 7:1, usable at 320 px and with text at 180 %.
- Link parameters are after `#`. Google reserves `c` and `sid` as query names.
- No names, keys, addresses or passwords in the repository.
- Nothing is pushed, published or written to the real Sheet without the user's yes.

## Review focus

1. A slow answer to an old request arrives after a newer tap: the newer tap stays. (Task 7)
2. Two phones mark the same child: the last mark wins and both pages show it. (Task 6)
3. The same student number exists in two classes: marks and check-ins stay apart. (Task 2)
4. Sheets turned a timestamp or an all-digit session ID into a date: still matched. (Tasks 1, 2)
5. One damaged check-in in a group must not block the others for ever. (Task 4)

---

### Task 1: Split the server and carry the v3 contract over

**Files:** create `backend/src/{config,util,sheets,devices,ota,attendance,sessions,web,access}.js`,
`backend/build.mjs`, `backend/test/{google.mjs,contract.test.mjs}`; modify `scripts/test.sh`.

**Produces:** `node backend/build.mjs` writes `build/backend/{Code.gs,Dashboard.html,appsscript.json}`;
`loadServer({now, properties}) -> {call, sheets, mail, properties, triggers, post(payload), setNow(iso)}`
in `google.mjs`, a fake Google that runs the *built* file with a movable clock.

- [ ] Port the assertions of `legacy/tests/apps_script/test_code.js` that describe
      requests, migration, provisioning and login to `contract.test.mjs`; run: fails, no build
- [ ] Move the functions, unchanged where the spec does not change them; run: passes
- [ ] Commit

### Task 2: The status of each child (R1–R5, R10)

**Files:** create `backend/src/roster.js`, `backend/test/rules.test.mjs`.

**Produces:** `childStatuses({students, events, marks, session, lost, now}) -> [{id, name, status,
seen, marked, at}]`, status one of `NOT_YET PRESENT LATE ABSENT EXCUSED UNKNOWN`.
`events` are `{student_id, at, received}`, `marks` are `{[id]: {status, at}}`.

- [ ] One failing test per rule: missing at 07:29 `NOT_YET`, at 07:31 `ABSENT`; check-in at
      07:30:00 `PRESENT`, 07:30:01 `LATE`; the first check-in counts; `EXCUSED` then an arrival
      gives `LATE`; `ABSENT` given after the arrival stays, also after a repeat; `PRESENT` and
      `LATE` marks always stay; a cleared mark returns to what the robot saw; `lost` or no
      check-in at all gives `UNKNOWN`; a child created after the session is not counted
- [ ] Implement; run: passes; commit

### Task 3: Sessions (section 3.2 times, R8)

**Files:** create `backend/src/timetable.js`; modify `sessions.js`; create `backend/test/sessions.test.mjs`.

**Produces:** `sessionForNow(rows, classId, now) -> {session, exists} | null` (weekend);
`closeEndedSessions(book, now)`, `openTimetableSessions(book, now)`, `reopenIfDayOff(book, sessionId, now) -> bool`.

- [ ] Failing tests: 05:45 morning, not yet stored; 10:29 and 12:29 morning; 12:30 and 23:59
      afternoon; Saturday null; a session started by hand wins while it runs; an empty session is
      cancelled at the end without email; one with marks only is closed; a late check-in or a mark
      reopens it with the report `PENDING`; one cancelled by the installer stays cancelled
- [ ] Implement; run: passes; commit

### Task 4: Check-ins in groups

**Files:** modify `backend/src/attendance.js`; create `backend/test/batch.test.mjs`.

**Produces:** request `{type: "attendance_batch", events: [1..20], pending_events}`; answer
`{ok, accepted, last_event_id}`. All events are stored, already stored, or, if invalid, written to
`AuditLog` as `EVENT_REJECTED`, so the robot may drop the whole group.

- [ ] Failing tests: 20 events in one write; the same group twice adds nothing; a damaged event is
      logged and the others stored; `pending_events` reaches `Devices`; a single v3 event leaves
      "pending" unknown until the next heartbeat
- [ ] Implement; run: passes; commit

### Task 5: The email and one timed job

**Files:** create `backend/src/{report,jobs}.js`, `backend/test/report.test.mjs`.

**Produces:** `reportText(view) -> {subject, body}`; `closeExpiredSessions()` closes, opens, refreshes
robot status and sends up to 5 reports; `installPhase2Automation()` leaves exactly one 5-minute trigger.

- [ ] Failing tests: subject `4A2 sáng 28/12: vắng 3 em (1 có phép)` and `… : đủ cả lớp`; waits while the
      robot is away or still sending; sends after an empty queue; sends after 2 hours with the warning;
      one email per session; no link in it; mail failure is retried
- [ ] Implement; run: passes; commit

### Task 6: Private links and the page's requests

**Files:** create `backend/src/{links,teacher}.js`, `backend/test/teacher.test.mjs`.

**Produces:** requests with `key`: `teacher_view {session_id?}`, `teacher_history`, `teacher_mark
{session_id, student_ids, status}` with status `PRESENT LATE EXCUSED ABSENT CLEAR`; errors
`link_invalid`, `busy`. View: `{class_id, kind: session|weekend|off, title, phase: before|lessons|over,
session_id, starts, students, robot: {trouble, last_contact, sending}, help: {name, phone}, updated, next}`.

- [ ] Failing tests: only the hash is stored; wrong, cancelled and 181-day-old keys are refused; a link
      cannot reach another class's session or student; viewing takes no lock and writes nothing but
      "last used" once a day; the first mark creates the session; marks on two phones; red box 07:00–10:30 only,
      after 180 s; history of 20 with names
- [ ] Implement; run: passes; commit

### Task 7: The teacher's page

**Files:** create `web/teacher/{index.html,app.js,style.css,icon.png}`, `web/test/teacher.test.mjs`.

**Consumes:** Task 6. The test serves the page and runs the built server behind it.

- [ ] Failing browser tests for every row of the table in 3.2, undo, the bulk button, Sửa, Buổi trước,
      no internet, a cancelled link, a slow old answer, an update while a question is open, and the
      size and contrast audit from the mock-up
- [ ] Build it from the mock-up; run: passes; commit

### Task 8: The installer's page

**Files:** create `backend/src/admin.js`, `backend/pages/admin.html`, `backend/test/admin.test.mjs`.

- [ ] Failing tests: login needed for every call; create and cancel a link; save email, help name and
      phone; robot details; start, end, cancel a session; CSV with formula-safe cells
- [ ] Implement; run: passes; commit

### Task 9: The robot sends groups

**Files:** modify `firmware/components/storage/{include/storage/outbox.h,src/outbox.c}`,
`firmware/components/net/{include/net/protocol.h,src/protocol.c,src/uploader.c}` and their host tests.

**Produces:** `int outbox_peek_many(const outbox_t *, outbox_event_t *, int max)`;
`esp_err_t outbox_pop_many(outbox_t *, int count, const char *last_event_id)`;
`int cloud_build_batch(identity, events, count, pending, out, size)`, returns how many fitted.
An old server answers `unknown_request_type`; the robot then sends one at a time until it restarts.

- [ ] Failing host tests: peek/pop of 0, 1, 20 and more than stored; wrong last ID removes nothing;
      batch JSON; a buffer that holds only some events
- [ ] Implement; host tests and image build pass; commit

### Task 10: Setup page in the same look

**Files:** modify `firmware/components/portal/www/setup.html`; test `firmware/test/page/test_page.mjs`.

- [ ] Add the size and contrast audit to the page test; run: fails
- [ ] Restyle, same steps; run: passes; commit

### Task 11: Hand-over for the trial

**Files:** create `backend/README.md` (install, update, go back); modify `scripts/test.sh`, `docs/REWRITE_PLAN.md`.

- [ ] All tests, ponytail-review once, fix what it finds, commit
- [ ] Ask the user: publish the empty page; paste the server into a **copy** of the Sheet; then try the
      icon on an iPhone and an Android phone, and flash the robot
