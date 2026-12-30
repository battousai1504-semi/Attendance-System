# Attendance System v4 — rewrite plan

Branch: `rewrite/v4` (forked from `035ca61` on `feature/personalized-audio-teacher-ux`).

## Goal

A clean codebase for the same product: an ESP32-S3 robot recognises
students on-device, greets them by name, and reports attendance to Google
Sheets, where teachers read the result. The rewrite is driven by two
problems with v3:

1. **Code structure.** Single files carry many responsibilities
   (`enroll_server.c` 1.2k lines, `Code.gs` 1.5k lines, `http_upload.c`
   0.9k lines), helpers are duplicated (CRC32 ×3, URL decoding ×2), tests
   assert on source text with regexes, and names/docs follow old
   project phases (P2.4, P3…).
2. **Teacher experience.** The users are older, non-technical teachers.
   Every step they take must be obvious, and daily use must need no steps.

## What v4 must keep working (compatibility contract)

A v4 image is flashed over a deployed v3 robot **without erasing flash**,
and the v4 backend serves the existing Google Sheet. Therefore v4 reads
and writes these formats unchanged:

| Data | Where | Format kept |
|---|---|---|
| Partition table | flash | `nvs 0x9000`, `ota_0/ota_1 6 MB`, `faces` SPIFFS 2 MB, `otadata` |
| Runtime config | NVS `device_cfg` | A/B `device_config_record_t` (magic `0x43445032`, schema 1, CRC32) |
| Face ↔ student map | NVS `student_db`, key `s%03u` | read once and imported; v4 keeps the STT inside `faces.db` |
| Enrollment done flag | NVS `student_db/enroll_done` | `u8` |
| Maintenance request | NVS `maintenance/enroll_once` | `u8` |
| Audio settings | NVS `audio_cfg/settings` | `audio_config_record_t` magic `0x41554433` |
| Face embeddings | SPIFFS file opened as `/spiffs` | ESP-DL `DataBase` file, imported on the first v4 boot into `/spiffs/faces.db` (embedding + STT, CRC per record). The v3 copy stays until all faces are erased, so going back to v3 still works; faces added or removed in v4 are not visible to v3 |
| Upload outbox | `/spiffs/upload_outbox.bin` | magic `0x4154544E`, v2 records with CRC32 (v1 readable) |
| Local history | `/spiffs/attendance.csv` (+`.previous.csv`) | `event_id,timestamp,student_id,method` |
| Class roster | `/spiffs/class_roster.txt` | `STT\|name\|class` per line |
| Cloud API | Apps Script `/exec` | API v2 JSON (`attendance`, `heartbeat`, `ota_manifest`) |
| Sheets | Google Sheet | schema v2: Attendance, Students, Classes, Sessions, Devices, AuditLog |
| SD card | DFPlayer | `/mp3/0001–0006` system, `/mp3/1001–1050` greeting = 1000 + STT |

Each row gets a host test that decodes a fixture captured from v3.

## Repository layout

```
firmware/                      ESP-IDF 6.0.2 project
  main/app_main.c              boot sequence only
  components/
    platform/                  crc32, url/form codec, json escape, clock (wall + monotonic), led
    storage/                   config A/B, identity map, roster, outbox, history  (pure codecs + NVS/SPIFFS adapters)
    attendance/                cooldown, pre-NTP queue, persist pipeline (outbox first, then history)
    vision/                    camera + face engine wrapper
    audio/                     DFPlayer protocol + feedback queue
    net/                       Wi-Fi station, SNTP, cloud client, heartbeat
    setup/                     class list + faces, hands-free capture, when the setup page opens  (pure logic)
    portal/                    SoftAP, captive DNS, HTTP API, embedded setup page
    ota/                       manifest check, HTTPS OTA, boot health gate
    human_face_recognition/    vendored ESP-DL component (unchanged)
  test/host/                   host build (CMake, ASan/UBSan, no external deps) of every pure module and file store
backend/                       Google Apps Script, clasp layout (.js locally)
  src/{Api,Auth,Sessions,Reports,Devices,Schema,Config}.js
  src/ui/Dashboard.html        teacher page
  test/                        Node tests that load src/*.js into a VM
tools/attendance_tools/        Python CLI: roster build, SD check, OTA package
docs/                          setup, handover, teacher guide, API, architecture, testing, ADRs
legacy/                        v3 sources, read-only reference until parity, then deleted
```

Rules: one responsibility per file, target < 400 lines; every module with
logic has a pure core tested on the host; English for code and comments,
Vietnamese for everything a teacher sees.

## Teacher-facing behaviour in v4

| Flow | v3 | v4 |
|---|---|---|
| First setup | join AP by typing a password, type `192.168.4.1/config`, save, restart, rejoin, type `192.168.4.1` | scan the QR sticker → phone opens the setup page by itself (captive portal) → ① Wi-Fi ② capture faces ③ Done; no restart in between |
| Enrollment | press Capture at the right moment, one photo | page shows the next student; robot counts "3-2-1" and captures 3 photos automatically; Skip for absent students |
| Daily use | (fixed in v3.2) sessions open themselves | unchanged: Mon–Fri timetable, no teacher action |
| Seeing results | long dashboard full of technical terms | one screen that opens with "Vắng 3 em" and their names; one tap for **Nghỉ có phép** or **Em có mặt** (`docs/SPECIFICATION.md`, 3); technical panels on a separate installer page |
| Login | lost when the browser closes, 6 h max | none: a private link behind a home-screen icon (`docs/SPECIFICATION.md`, 3.5) |
| End-of-session email | "CSV attached" | body lists absent / late / excused names; CSV attached |
| Robot status | one small LED | spoken status at boot ("đã sẵn sàng", "chưa có mạng, vẫn điểm danh") + red/green banner on the dashboard |
| Wi-Fi changed | robot silently offline; hold BOOT 2.5 s | robot reopens the setup page by itself after 3 min without Wi-Fi; BOOT stays as a fallback |

## Phases and exit criteria

1. **Foundation** ✅ — layout, `legacy/` move, `platform` + `storage`
   components with compatibility fixture tests, one `./scripts/test.sh`,
   CI. *Exit:* host tests green; v3 fixtures decode.
   Done: 230 host checks; fixtures in `firmware/test/host/fixtures/` were
   produced by the v3 codecs at `035ca61`. Carry-over for phase 2: v4 uses
   only `sdkconfig.defaults`; port the non-default options v3 relied on
   from `legacy/firmware/sdkconfig` (PSRAM/camera/ESP-DL/HTTP stack sizes).
2. **Device core** — `attendance`, `vision`, `audio`, `net`, `ota`,
   minimal `app_main`. *Exit:* flashed over the test robot without erase,
   recognises the already-enrolled faces, uploads, greets, survives
   reboot and pre-NTP start.
   Code complete: 358 host checks, image 4.5 MB. Vision dependencies are
   pinned to v3's versions (esp-dl 3.3.11, dl_fft 0.6.0) because the face
   database on deployed robots was produced by them.
   On-board check 2026-12-13 (flashed over v3, nothing erased), offline part:
   v4 storage read all v3 data; faces enrolled by v3 recognised by STT with
   the right greeting (832-872 per mille, 1-2 s); stranger ignored; no
   duplicate events; attendance accepted without a clock; recognition starts
   3.4 s after power-on (v3: up to 34 s without Wi-Fi); same after a reboot.
   Online part, same day: clock from NTP, a held event dated and uploaded,
   heartbeat, OTA check ("up to date"), a waiting upload and the duplicate
   rule both surviving a reboot.
3. **Setup portal** — captive portal, QR, one-pass wizard, auto-capture,
   Wi-Fi-loss fallback, spoken status. *Exit:* a first-time setup on a
   phone needs no typed address and no restart.
   Code complete: 475 host checks, and the page is walked through in a real
   browser against a simulated robot.
   On-board check 2026-12-13, passed: the page opens by itself after 3 min
   without Wi-Fi; phones are redirected to it; a wrong Wi-Fi password is
   reported; the network changes without a restart; hands-free capture,
   lookalike warning, and the nearest face winning in a queue. With the page
   open during uploads, 130 KB of internal memory stays free (lowest 106 KB).
   Closed 2026-12-27: a real phone set the robot up through the QR sticker, and
   a logged run passed 34 min on a normal Wi-Fi network with 32 of 32
   heartbeats accepted, no restart, and memory flat (lowest 139 KB free).
   Two ESP-DL defects led to our own face store: with several faces in view
   it recognised the *smallest* one, and a match returned a list position,
   so deleting anyone but the last student shifted the others' names.
   New voice lines to record: tracks 7-10 in `docs/voice-lines.md`.
4. **Backend + dashboard** — module split, simplified teacher page,
   private link, email summary. *Exit:* same Sheet, all backend tests
   ported, deployed on staging.
   Link trial 2026-12-27, before any code (specification 3.5): Google shows a
   bar above an Apps Script page, "Ứng dụng này do một người dùng Google Apps
   Script tạo", with a "Báo cáo sai phạm" link; the page cannot remove it.
   The link parameters `c` and `sid` are reserved by Google and break the page.
   A page on another site can POST to the server as `text/plain` and read the
   JSON answer (1.2 to 1.9 s). So the teacher's page goes on GitHub Pages.
   Code complete 2026-12-27: server, teacher's page, installer's page, group
   upload from the robot, setup page in the same look. The page was
   published the same day on the `gh-pages` branch, which holds only the files
   of `web/teacher/`.
   Trial 2026-12-30 on a separate Sheet with invented names: the server runs
   on Google, the user reports that the page works on two phones, and the
   morning session closed and its report was sent by email. The robot was
   flashed without an erase, kept its Wi-Fi, faces and class, and was moved to
   the trial server through the setup page (details tested and saved in 8 s).
   Five check-ins of enrolled test faces reached the Sheet once each, 6 s per
   upload, the last two as one group. In a session opened by hand, three more
   showed on the teacher's page and on the user's phone, the third as late.
   The robot lost power a minute before that session ended; the report waited
   two hours and went out with the warning that the list may be incomplete.
   Some faces took 7 to 11 s and one was missed in 12 s. A build that logged
   every look recognised 15 of 15 pictures of three faces in 1.4 to 2.9 s with
   no wrong match (571 to 914 per mille, needed: 460), so the delay did not
   come back; the robot had been moved in between. Cause not proven.
   Not run: a real internet cut on this version (the owner skipped it, as the
   classroom always has Wi-Fi). The host tests cover only the stored queue,
   not the reconnect; phase 2 checked waiting check-ins on the board.
   The same day the owner made the trial Sheet the main one, so the old v3
   Sheet is not updated: it only ever held test data. The real class
   (29 children) then replaced class TEST in the Sheet and on the robot, whose
   test faces were erased. Next: a teacher's link for the class, a check of the
   29 spoken greetings, and enrolling the children.
5. **Tools, docs, cleanup** — Python CLI, consolidated docs, delete
   `legacy/`, full acceptance run on hardware.

Each phase ends with tests green and a commit; phases 2, 3 and 5 also end
with an on-board check.

## How each phase is worked

1. **Design**: one short proposal, approved before any code. Screens are
   shown as a clickable mock-up first. Plans go in `docs/plans/`.
2. **Build**: a failing test first, then the smallest change that passes.
   No option, layer or dependency that no requirement asks for.
3. **Screens**: checked for older users: body text 20 px or more, buttons 64 px
   or more, contrast 7:1, never colour alone, every error says what to do
   next, undo instead of "are you sure?" where the action is reversible.
4. **Review**: one review of the whole phase, then `scripts/test.sh`.
5. **Claims**: "works" needs a test run or a robot log behind it. What was
   not checked is listed as open.
