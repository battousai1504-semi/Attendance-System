# The server

Google Apps Script on top of a Google Sheet. The code is in `src/`, the
installer's page in `pages/admin.html`; the teacher's page is separate, in
`web/teacher/`. What it does and why: `docs/SPECIFICATION.md`.

```bash
node backend/build.mjs     # writes build/backend/: the files to paste
scripts/test.sh            # all tests
```

Never put a password, robot secret, private link or real name in the
repository.

## Trying it out

Use a **new, empty** Google Sheet, so the real one is never touched, and
invented names.

1. In the new Sheet: **File → Settings**, time zone **(GMT+07:00) Ho Chi Minh**
   (Google may show it as Bangkok or Hanoi). In another time zone every child
   would be recorded at the wrong hour. Then **Extensions → Apps Script**.
2. Paste `build/backend/Code.gs` over `Code.gs`. Add an HTML file named exactly
   `Dashboard` and paste `build/backend/Dashboard.html`.
3. **Project Settings**: set the same time zone, then add these **Script
   Properties**:

   | Property | Value |
   |---|---|
   | `API_TOKEN` | any random text of 32 characters or more |
   | `BOOTSTRAP_DEVICE_ID` | the robot's code, e.g. `robot-01` |
   | `BOOTSTRAP_DEVICE_SECRET` | a new random text of 32 to 127 characters |
   | `BOOTSTRAP_TEACHER_USERNAME` | the installer's login name |
   | `BOOTSTRAP_TEACHER_PASSWORD` | the installer's password, 8 characters or more |

   Do not add `SPREADSHEET_ID`: without it the script uses the Sheet it was
   opened from.
4. Run these functions, one at a time, and give the permissions Google asks for:
   `migrateToV2`, `provisionDeviceFromProperties`,
   `provisionDashboardAccountFromProperties`, `installPhase2Automation`.
   The robot secret and the login are deleted from the properties once used.
   Then set `ALLOW_LEGACY_TOKEN` to `false`.
5. Fill the `Students` tab: number, name, class, a ticked box under `Active`,
   and today's date under `Created At`. The number must be the child's number on
   the robot. For a child who joins later, the date keeps them from being
   counted as missing in earlier sessions.
6. **Deploy → New deployment → Web app**, execute as **Me**, access **Anyone**.
7. Open the address ending in `/exec`. It must answer `"ok":true`.
8. Open the same address with `?view=dashboard` added, log in, enter the report
   email and the help name and number, and create a teacher's link. The link is
   shown once.

To connect a robot, open its setup page → **Dành cho người lắp đặt** → **Đổi
thông tin máy chủ**. The robot tests the new details before it saves them. Note
the old ones first: they are needed to connect it to the real server again.

## Updating the real server from v3

Do this outside school hours. The Sheet keeps its columns; only a `Links` tab
is added, with the first teacher's link.

1. Make a copy of the Sheet as a backup. Look at **File → Settings**: if the time
   zone is not GMT+07:00, stop. Changing it moves every time already stored.
2. Paste both files, as in step 2 above.
3. Run `installPhase2Automation` **straight away**. The timed jobs use the
   pasted code at once, and v3 had three of them where v4 has one.
4. **Deploy → Manage deployments → Edit → New version**. Do not make a new
   deployment: the address would change, and the robots only know the old one.
5. Check steps 7 and 8 above, then **Executions**: `closeExpiredSessions` must
   complete every five minutes.

A robot with v4 firmware starts sending in groups within an hour.

Later updates are the same.

## Going back to v3

1. Paste `Code.gs` and `Dashboard.html` from `legacy/google_apps_script/`.
2. Run `installPhase2Automation`, which brings back v3's three timed jobs.
3. **Manage deployments → Edit** and choose the previous version.

Check-ins, marks and sessions stay as they are, but a mark that a teacher had
taken back shows again: v3 does not know "Bấm nhầm, sửa lại". Teachers' links
stop working until v4 is back. A robot with v4 firmware works with either server.

## Settings kept in Script Properties

`REPORT_EMAIL`, `HELP_NAME` and `HELP_PHONE` are set on the installer's page.
The rest are set by hand:

| Property | Meaning |
|---|---|
| `SPREADSHEET_ID` | only when the script was not opened from the Sheet |
| `TEACHER_PAGE_URL` | another address for the teacher's page |
| `AUTO_SESSIONS` | `false` stops sessions opening by the timetable |
| `OTA_ENABLED`, `OTA_VERSION`, `OTA_URL`, `OTA_SIZE`, `OTA_SHA256` | robot update on offer |

School hours are in `src/timetable.js`.
