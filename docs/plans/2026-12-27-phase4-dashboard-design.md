# Phase 4 design: the teacher's page

Status: waiting for approval. The screens were approved as a mock-up on 2026-12-27.

## Why

The class teacher is older and not used to computers. After a glance at the
phone they should know who is missing, fix a mistake with one tap, and never
wonder what to press. Today's page has five sections and technical terms.

## What the teacher sees

| Moment | Screen |
|---|---|
| Before lessons (from 06:00 and 12:30) | "Đã đến 5/29", then **Chưa đến**. Nobody is called absent yet |
| From 07:30 and 14:00 | "Có mặt 27/29", then **Vắng**, **Có phép**, **Đi muộn** |
| After the session | The same screen, marked "Đã kết thúc", still correctable |
| Weekend | "Hôm nay không có buổi học", and when the next session is |
| Robot silent for 3 minutes | Red banner: check the power, then the Wi-Fi |

- Each missing child has two buttons, **Có phép** and **Có mặt**. One tap
  saves. A reason (Bị ốm, Việc gia đình) is optional, and **Hoàn tác** undoes it.
- **Xem cả lớp** lists everyone, to correct a child the robot got wrong.
- **Xem buổi trước** opens earlier sessions.
- **Quản trị** holds everything technical: manual sessions, CSV, report
  email, robot details, and making or cancelling the teacher's link. It asks
  for the password.
- The end-of-session email lists the names of absent, excused and late
  children. The CSV stays attached.

## Rules

1. The robot wins over an earlier excuse. A child marked **Có phép** who then
   checks in becomes present or late. Today the excuse would hide them.
2. **Hoàn tác** returns the child to what the robot saw. It does not write
   "Vắng" by hand, which would hide a later check-in.
3. A tap shows at once and saves in the background. If saving fails, the
   screen goes back and says "Chưa lưu được, bấm lại".
4. A session with teacher corrections but no check-ins (a broken robot) is
   kept and emailed. Today it is cancelled as if it were a holiday.
5. The open page refreshes itself every minute.
6. Every change is still recorded in `AuditLog`; the Sheet layout is unchanged.

## Signing in

The plan promised a login remembered for 90 days. The page runs inside a
Google frame, and Safari on iPhone does not keep what such a frame stores
after the browser closes, so the teacher would have to log in again and again.

| Way | For | Against |
|---|---|---|
| **A. Private link** (recommended) | Opens straight to the class from a home-screen icon, on any phone. Nothing to type or remember | Whoever has the link can see and correct this class's attendance |
| B. Password, remembered | No secret in a link | Works on Android, not reliably on iPhone |
| C. Google account | Strongest | Needs a Google login for each teacher; adds screens and warnings |

With A, the installer opens the link once on the teacher's phone and adds it
to the home screen. The link is long and random, only its hash is stored, it
gives no access to **Quản trị**, and **Quản trị** can cancel it at once. It
expires after 180 days without use, so it survives the summer holiday. Emails
never contain it, because emails get forwarded.

## How it is built

| Way | Verdict |
|---|---|
| **New page, backend split into small files** | Chosen: matches the rewrite plan, and each rule gets its own test |
| Hide parts of the old page | Less work, but keeps the 900-line page and its mixed logic |
| Host the page outside Google | Better icon and login, but one more service to run and pay for |

- `backend/src/*.js` as in `REWRITE_PLAN.md`. The robot's API and the timetable
  behave exactly as now.
- A script joins the sources into the same two files as today (`Code.gs`,
  `Dashboard.html`), so installing remains two copy-and-pastes.
- Tests: the current backend tests are carried over, each rule above gets
  one, and the page is walked through in a real browser against a fake server.
- It is tried first on a copy of the Sheet with invented names. The real one is
  switched only after your go; going back means selecting the old version.

## Not included

Several schools, messages to parents, editing the class list on the page
(it stays in the Sheet), charts and statistics.

## Done when

- All tests pass, and the same Sheet works without changes.
- On a real iPhone and a real Android phone, the icon still opens the class
  after the phone was restarted.
- Someone who has not seen the page marks a child **Có phép** without help.
