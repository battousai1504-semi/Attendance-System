#!/usr/bin/env python3
"""Prepare a handover package from the class list spreadsheet.

The spreadsheet STT becomes the permanent Student ID for the robot, the Google
Sheet `Students` tab and the DFPlayer greeting /mp3/<1000+STT>.mp3. Outputs:

  class_roster.txt     upload in the robot portal (Quản trị viên → Nạp danh sách lớp)
  students_sheet.csv   paste into the `Students` sheet (Student ID … Updated At)

With --sd, also checks that the SD card holds the six system prompts and one
greeting per STT, so the customer only has to enroll faces.

Usage:
  build_class_roster.py DANH_SACH.xlsx --class 5A1 --out DIR [--sd /media/$USER/SD]
"""

import argparse
import csv
import datetime
import re
import sys
import unicodedata
import xml.etree.ElementTree as ET
from pathlib import Path
from zipfile import ZipFile

NS = {"m": "http://schemas.openxmlformats.org/spreadsheetml/2006/main"}
MAX_ID = 50
NAME_MAX_BYTES = 47   # STUDENT_NAME_MAX - 1 on the robot
CLASS_MAX_BYTES = 15  # STUDENT_CLASS_MAX - 1 on the robot
SYSTEM_TRACKS = range(1, 7)
GREETING_BASE = 1000


def clean(text):
    return " ".join(unicodedata.normalize("NFC", text).split())


def cell_text(cell, strings):
    value = cell.find("m:v", NS)
    kind = cell.attrib.get("t")
    if kind == "s" and value is not None:
        return strings[int(value.text)]
    if kind == "inlineStr":
        return "".join(cell.itertext())
    return value.text if value is not None and value.text else ""


def parse_stt(text):
    text = text.strip()
    if re.fullmatch(r"\d+", text):
        return int(text)
    if re.fullmatch(r"\d+\.0+", text):
        return int(float(text))
    return None


def excel_rows(path, stt_column="A", name_column="B"):
    """Returns [(stt, name)] for rows whose STT cell is a whole number."""
    with ZipFile(path) as archive:
        strings = []
        if "xl/sharedStrings.xml" in archive.namelist():
            root = ET.fromstring(archive.read("xl/sharedStrings.xml"))
            strings = ["".join(item.itertext()) for item in root]
        root = ET.fromstring(archive.read("xl/worksheets/sheet1.xml"))
    rows = []
    for row in root.findall(".//m:sheetData/m:row", NS):
        cells = {}
        for cell in row.findall("m:c", NS):
            column = re.match(r"[A-Z]+", cell.attrib.get("r", ""))
            if column and column.group() in (stt_column, name_column):
                cells[column.group()] = cell_text(cell, strings)
        stt = parse_stt(cells.get(stt_column, ""))
        name = clean(cells.get(name_column, ""))
        if stt is not None and name:
            rows.append((stt, name))
    return rows


def validate(rows, class_name):
    class_name = clean(class_name)
    errors = []
    if not class_name or len(class_name.encode()) > CLASS_MAX_BYTES or "|" in class_name:
        errors.append(f"Tên lớp '{class_name}' trống, có '|' hoặc dài hơn {CLASS_MAX_BYTES} byte")
    if not rows:
        errors.append("Không thấy dòng nào có STT (cột A) và Họ tên (cột B) ở sheet đầu")
    seen_ids, seen_names = {}, {}
    for stt, name in rows:
        if not 1 <= stt <= MAX_ID:
            errors.append(f"STT {stt}: phải từ 1 đến {MAX_ID} (giới hạn một robot)")
        if stt in seen_ids:
            errors.append(f"STT {stt} bị trùng: '{seen_ids[stt]}' và '{name}'")
        seen_ids[stt] = name
        key = name.casefold()
        if key in seen_names:
            errors.append(f"Tên trùng ở STT {seen_names[key]} và {stt}: '{name}' "
                          "(thêm chữ phân biệt để giáo viên nhận ra)")
        seen_names[key] = stt
        if "|" in name or any(ord(ch) < 0x20 for ch in name):
            errors.append(f"STT {stt}: tên có ký tự không hợp lệ")
        if len(name.encode()) > NAME_MAX_BYTES:
            errors.append(f"STT {stt}: tên '{name}' dài {len(name.encode())} byte, "
                          f"robot chỉ lưu {NAME_MAX_BYTES} byte")
    if errors:
        raise ValueError("\n".join(errors))
    return sorted(rows), class_name


def roster_text(rows, class_name):
    lines = ["# STT|Họ và tên|Lớp — nạp vào robot ở trang đăng ký"]
    lines += [f"{stt}|{name}|{class_name}" for stt, name in rows]
    return "\n".join(lines) + "\n"


def write_students_sheet(path, rows, class_name):
    now = datetime.datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    with open(path, "w", encoding="utf-8", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(("Student ID", "Name", "Class", "Active", "Created At", "Updated At"))
        for stt, name in rows:
            writer.writerow((stt, name, class_name, "TRUE", now, now))


def check_sd(sd_root, rows):
    """Returns (missing, unexpected) track file names under <sd_root>/mp3."""
    folder = Path(sd_root) / "mp3"
    if not folder.is_dir():
        raise ValueError(f"Không thấy thư mục {folder}; kiểm tra lại mountpoint thẻ SD")
    present = {p.name.lower() for p in folder.iterdir() if p.is_file()}
    expected = {f"{track:04d}.mp3" for track in SYSTEM_TRACKS}
    expected |= {f"{GREETING_BASE + stt:04d}.mp3" for stt, _ in rows}
    missing = sorted(expected - present)
    greeting = re.compile(r"1(\d{3})\.mp3")
    unexpected = sorted(
        name for name in present
        if (match := greeting.fullmatch(name)) and 1 <= int(match.group(1)) <= MAX_ID
        and name not in expected
    )
    return missing, unexpected


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("workbook")
    parser.add_argument("--class", dest="class_name", required=True)
    parser.add_argument("--out", required=True, help="thư mục riêng tư để ghi kết quả")
    parser.add_argument("--sd", help="mountpoint thẻ microSD đã chép lời chào")
    parser.add_argument("--stt-column", default="A")
    parser.add_argument("--name-column", default="B")
    args = parser.parse_args(argv)
    try:
        rows, class_name = validate(
            excel_rows(args.workbook, args.stt_column, args.name_column), args.class_name)
        out = Path(args.out)
        out.mkdir(parents=True, exist_ok=True)
        (out / "class_roster.txt").write_text(roster_text(rows, class_name), encoding="utf-8")
        write_students_sheet(out / "students_sheet.csv", rows, class_name)
        print(f"Danh sách lớp {class_name}: {len(rows)} học sinh "
              f"(STT {rows[0][0]}–{rows[-1][0]})")
        print(f"  {out / 'class_roster.txt'}  → nạp vào robot")
        print(f"  {out / 'students_sheet.csv'}  → dán vào sheet Students")
        if args.sd:
            missing, unexpected = check_sd(args.sd, rows)
            if unexpected:
                print("Cảnh báo: thẻ có lời chào không thuộc danh sách: " + ", ".join(unexpected))
            if missing:
                names = dict(rows)
                for track in missing:
                    number = int(track[:4])
                    label = (f"STT {number - GREETING_BASE}: {names[number - GREETING_BASE]}"
                             if number > GREETING_BASE else "câu hệ thống")
                    print(f"THIẾU /mp3/{track} ({label})")
                return 1
            print(f"Thẻ SD đủ 6 câu hệ thống và {len(rows)} lời chào theo STT.")
    except (OSError, KeyError, ET.ParseError, ValueError) as error:
        print("Không tạo được gói bàn giao:\n" + str(error), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
