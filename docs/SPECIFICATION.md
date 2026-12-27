# Attendance robot: specification

Status: accepted 2026-12-27. Changed the same day, with approval: the teacher's
page is hosted on GitHub Pages (3.5, 8, 11).
Try the screens: open `build/mockup/teacher.html` in a browser.

## 1. What it is for

A robot at the classroom door recognises each child, greets them by name and
records the time. The class teacher sees on a phone who is missing, without
calling the roll.

It succeeds if the teacher has **nothing to do on a normal day**, and can
deal with an unusual day without help.

| Person | What they do |
|---|---|
| Child | Looks at the robot, hears their name |
| Class teacher, older, not used to computers | Looks at one page; sometimes taps one button |
| Installer (you) | Prepares the robot, the class list and the teacher's phone; answers calls for help |

First class: 4A2, 29 children. Lessons Monday to Friday, 07:30–10:30 and
14:00–16:20.

## 2. A normal day

1. The robot is plugged in and ready about 4 seconds after it gets power.
2. From 06:00 (12:30 in the afternoon) children look at the robot. It
   recognises them in 1 to 2 seconds and greets them by name.
3. A child who arrives after 07:30 (14:00) is recorded as late.
4. The teacher opens the page from an icon on the phone and sees who is missing.
5. A few minutes after 10:30 (16:20) the report arrives by email.

Nobody starts or ends a session. On weekends nothing opens.

## 3. The teacher's page

### 3.1 Principles

1. **The answer first.** The biggest words on the screen are "Vắng 3 em" or
   "Đủ cả lớp".
2. **Three pages, always in the same place** at the bottom: **Hôm nay**,
   **Cả lớp**, **Buổi trước**. No menu, no hidden gesture.
3. **Every action is a button with words.** No button is only an icon.
4. **Nothing disappears or jumps.** After a tap the child's card stays where
   it is and says what was recorded. No message is on a timer.
5. **Every tap can be taken back** with a button on the same card.
6. **No technical words, codes or percentages.**
7. **Help is one tap away**: a button that calls the installer.

Measures: text 20 px or larger, names 26 px, buttons at least 64 px high with
12 px between them, contrast at least 7:1. Meaning is always in words, never
in colour alone. It stays usable on a small phone (320 px) and with the
phone's text at 180 %.

### 3.2 Hôm nay

| When | Big words | Below |
|---|---|---|
| Before lessons start | "Đã đến 4 em" | Children not here yet, each with **Nghỉ có phép** (for a parent who has already called) |
| Lessons, some missing | "Vắng 3 em", and under it "Có mặt 26/29 em. Nghỉ có phép 1 em." | Each missing child with **Nghỉ có phép** and **Em có mặt**; then those who were late, with the time |
| Everyone present | "Đủ cả lớp" | Those who were late, if any |
| Nobody has checked in | "Chưa có em nào điểm danh" | "Nếu hôm nay nghỉ học thì không cần làm gì." If there are lessons: the class, to mark by hand |
| Robot lost before lessons started | "Chưa rõ 8 em" | Red box with three steps: check the power, check the Wi-Fi, call the installer. The teacher marks who is missing, then taps **Các em còn lại đều có mặt** |
| Session over | The same, with "Buổi học đã kết thúc" | Can still be corrected |
| Weekend | "Hôm nay nghỉ" | When the robot starts again |

The big number counts every child not in class, excused or not. The list below
always holds exactly those children.

A check-in needs a moment to travel from the robot to the page. While the robot
is still sending, a line under the big number says so: "Robot còn đang gửi 2 em.
Xin chờ vài phút."

- On a school day the page shows the coming morning until 10:30, keeps the
  morning until 12:30, and then shows the afternoon until midnight. A parent
  who calls at 05:45 can be recorded straight away.
- The red box appears only from 30 minutes before lessons until the session
  ends, after 3 minutes without contact. A robot unplugged at night or at lunch
  is not an alarm.

### 3.3 Cả lớp

The whole class in register order (STT), each with a status in words and a
**Sửa** button. **Sửa** opens one question with four answers: Có mặt, Đi trễ,
Nghỉ có phép, Vắng không phép, and "Không sửa gì, quay lại".

### 3.4 Buổi trước

The last 20 sessions. Each shows its missing children directly, so there is
usually no need to open it. **Xem và sửa** opens that session. Its date stays at
the top and on every question, with a large **Về hôm nay**.

Past sessions use today's class list. A child added later is not counted as
missing before the day they were added; a child who left no longer appears. The
emailed file is the lasting record.

### 3.5 Opening the page

The installer opens a **private link** once on the teacher's phone and adds it
to the home screen. After that, the icon opens the class. There is no account
and no password to remember. Section 8 covers what protects it.

The page itself is on GitHub Pages, because Google puts its own notice with a
"report abuse" link above every page it hosts. GitHub holds an **empty page**:
no names, no server address, no key. The link carries the server address and the
key after a `#`, a part that browsers never send to GitHub. The phone then asks
your Google server for the class directly.

If the phone has no internet, the page says so and offers **Thử lại**. If the
link was cancelled, it says so and shows whom to call.

## 4. Rules

| No. | Rule |
|---|---|
| R1 | Until lessons start, a missing child is "chưa đến", never "vắng". |
| R2 | A child who checked in by 07:30 (14:00) is present, later is late. The first check-in counts, by the robot's clock. |
| R3 | If the teacher marked a child absent or excused, and a check-in reaches the server **after** that, the check-in wins: the child is present or late. |
| R4 | Every other mark by the teacher stays: "Có mặt" and "Đi trễ" always, and "vắng" or "có phép" given when the check-in was already on the page the teacher was looking at. A repeated check-in changes nothing. |
| R5 | "Bấm nhầm, sửa lại" removes the teacher's mark; the child returns to what the robot saw. |
| R6 | A tap shows at once and is saved in the background. If it is not saved, the card says "Chưa lưu được" with a button to try again. |
| R7 | The page updates about every minute while it is open. An update never moves the page while the teacher is reading or has a question open. |
| R8 | A session with no check-ins and no marks is treated as a day off: no email. If a delayed check-in or a mark arrives later, it becomes a normal session again. A session the installer cancelled stays cancelled. |
| R9 | The same child in front of the robot again within 60 seconds is not recorded twice. If it does happen (after a power cut without internet), the first one counts. |
| R10 | If the robot was not watching when lessons started, or nobody has checked in, unmarked children are "chưa rõ", never "vắng". Out of contact for 3 minutes counts as not watching. Once it is back, it says how long it has been switched on: after a power cut the children stay "chưa rõ", after an internet cut the robot saw everyone and the rest are "vắng". |
| R11 | Every change is kept with its time and author. Nothing the robot recorded is ever deleted. |

## 5. The end-of-session email

Subject: "4A2 sáng 28/12: vắng 3 em (1 có phép)". The text gives the number
present, then the names under **Vắng không phép**, **Nghỉ có phép**, **Đi trễ**
(with times) and, if any, **Chưa rõ**. The full list is attached as a CSV file.

- It waits until the robot has sent everything it recorded, so an internet cut
  does not turn present children into absent ones. After 2 hours it goes out
  anyway, with a line saying that the robot could not be reached.
- One session, one email. A correction made later is on the page, not in a
  second email.
- It never contains the private link, because emails get forwarded.

## 6. Setting up the robot

Done once by phone, by the installer or the teacher:

1. Scan the QR sticker on the robot. The setup page opens by itself.
2. Choose the school's Wi-Fi and type its password (2.4 GHz only).
3. For each child the page shows the name, the robot counts "ba, hai, một"
   and takes up to three photos. An absent child is skipped and done another day.
4. Tap **Bắt đầu điểm danh**.

The installer enters the server details before delivery, so nobody at school
sees them. Changing them later makes the robot restart by itself.

To photograph a child who was absent, hold BOOT for 2.5 seconds to open the
setup page again. The robot takes no attendance while photos are being taken,
so do this outside arrival time.

This already works on the robot. In this phase it gets the same look as the
teacher's page, with larger text; the steps do not change.

If the Wi-Fi is missing for 3 minutes, the setup page opens again by itself
and the robot keeps taking attendance. If the Wi-Fi works but the school has no
internet, the page does not open, because there is nothing to change on the robot.

## 7. When something goes wrong

| Problem | What the robot does | What the teacher sees |
|---|---|---|
| No internet | Keeps recording and sends everything later with the right time. It holds 500 check-ins, about a week for this class; after that it plays the error sound and records no more | Red box; the list fills in when the internet is back |
| Power cut | Ready again about 4 seconds after power returns; recorded check-ins are kept | Red box if it lasts over 3 minutes |
| Power cut and no internet | Has no clock, so it holds up to 64 check-ins in memory until it does. A second power cut before then loses those | The same; children it lost are marked by hand |
| Unknown face | Ignores it | Nothing |
| Child not recognised | Nothing | The child is listed as missing; tap **Em có mặt** |
| Two children look alike | Warns while photos are being taken if the faces are very close. It can still take one for the other at the door | The setup page names the other child. A wrong record is corrected in **Cả lớp** |
| Robot broken all day | Nothing | Red box; the teacher marks the missing children, then **Các em còn lại đều có mặt**. The report is still sent |

## 8. Children's data

- Photos are not kept. The robot stores numbers computed from each face, and
  they never leave the robot.
- Names, times, status and how sure the robot was are in your Google Sheet.
  Only you, and people you share it with, can open it.
- Names are also on the robot, in the emailed report, and on the installer's page.
- The private link opens **one class**: its list and corrections. It cannot
  open the installer's page. Whoever has the link has that access, so it must
  not be shared.
- Links are long and random, and the server stores only their fingerprint.
  The installer can cancel a link at any time. A link not used for 180 days
  stops working, which leaves room for the summer holiday.
- Class lists, passwords and links are never put on GitHub. GitHub can see that
  somebody opened the empty page, as any website can, but not which class.

## 9. The installer's page

A separate address, still hosted by Google, with the current user name and password. The teacher never
sees it. It holds:

- teacher links: create one with a name such as "Điện thoại cô Lan", cancel it;
- the email address for reports, and the name and phone number for help;
- robot details: last contact, version, signal, waiting check-ins, errors;
- sessions: start, end or cancel by hand; download CSV.

The class list is still edited in the Google Sheet.

## 10. Voice

Lines 1–6 and the greetings are already on the SD card. Lines 7–10 are new and
use the southern voice "Mini". Greetings are stored by register number, so the
card must match the final 4A2 list. The text is in `voice-lines.md`. A missing file
only means silence; the same message is on the screen.

## 11. How it is built

- **Robot:** the setup page gets the new look, and waiting check-ins are sent in
  groups. Today they go one at a time, 10 to 13 seconds each, so a full class
  takes about 5 minutes and a long internet cut over an hour. The update erases
  nothing, and robots with the old software keep working.
- **Server:** the same Google Sheet and address. The code is split into small
  files and joined by a script into the same two files as today, so installing
  is still two copy-and-pastes. The only addition to the Sheet is a new tab for
  the teachers' links.
- **Timed jobs:** three jobs run today, two of them every minute. A free Google
  account allows 90 minutes of such work a day, so they become one job every
  5 minutes. Opening the page no longer waits for the robot's messages.
- **Trying it out:** first on a copy of the Sheet with invented names. The real
  one changes only after you agree. Nothing changes in the existing tabs of
  the Sheet. Going back means pasting the two old files again and choosing the
  previous version in Google, because the timed jobs also have to go back.

- **Teacher's page:** three small files and an icon on GitHub Pages, free for this
  public repository. If GitHub is down, the robot, the records and the email
  still work; only the page does not open.

Chosen over trimming the old page, which would keep 900 lines of mixed logic,
and over hosting the page on Google, where the notice cannot be removed.

## 12. Limits and what is not included

One robot serves one class of up to 50 children. It has not been tried with real
children at a door yet, only with pictures on a screen, so how often it misses or
confuses a child is unknown until the first trial (section 13). Not included: messages to
parents, several schools, editing the class list on the page, reasons for an
absence, charts, and public holidays (R8 covers them).

## 13. How we know it is finished

- [ ] All automatic tests pass, with at least one for every rule in section 4.
- [ ] The page passes the size and contrast measures in 3.1.
- [ ] On a real iPhone and a real Android phone the icon still opens the class
      after the phone has been restarted.
- [ ] A person of the teacher's age, without help, can say who is missing, mark
      a child as excused, and undo it.
- [ ] The robot runs for a full school day without a restart.
- [ ] A session without internet: every check-in arrives afterwards with the right
      time, and the email waits for it.
- [ ] A session without the robot: the teacher records the class by hand and the
      report is right.
- [ ] In the first week the teacher also calls the roll, and the two lists are
      compared. You decide from the result whether the robot can be relied on.
- [ ] A whole class arriving within 10 minutes is on the page within 2 minutes of
      the last child.
- [ ] Test records are removed from the real Sheet and class 4A2 is loaded.
