#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.10"
# dependencies = ["segno==1.6.6"]
# ///
"""Print-ready A6 sticker for one robot: a QR code that joins its setup
network, plus the three steps in Vietnamese.

    uv run tools/make_sticker.py --out sticker.html
    uv run tools/make_sticker.py --password "..." --out sticker.html

Without --password, the password of the firmware build in this checkout is
used. The sticker contains that password: print it, do not publish it.
"""

import argparse
import html
import re
import sys
from pathlib import Path

import segno

ROOT = Path(__file__).resolve().parent.parent
SSID = "RobotSetup"

PAGE = """<!DOCTYPE html><html lang="vi"><meta charset="utf-8"><title>Tem QR robot điểm danh</title>
<style>@page{{size:A6;margin:8mm}}body{{font:14pt/1.4 system-ui,sans-serif;text-align:center;max-width:90mm;margin:auto}}
h1{{font-size:20pt;margin:0 0 4mm}}svg{{width:52mm;height:52mm}}ol{{text-align:left;margin:4mm 0;padding-left:7mm}}
small{{font-size:10pt;color:#444}}</style>
<h1>Cài đặt robot điểm danh</h1>{qr}
<ol><li>Giữ nút <b>BOOT</b> trên robot 3 giây.<br><small>(Lần đầu tiên thì không cần.)</small></li>
<li>Mở máy ảnh điện thoại, quét mã này, bấm <b>Kết nối</b>.</li>
<li>Trang cài đặt tự hiện ra. Làm theo từng bước.</li></ol>
<small>Nếu trang không tự hiện: vào Wi-Fi <b>{ssid}</b>, mật khẩu <b>{password}</b>,
rồi mở <b>192.168.4.1</b></small></html>
"""


def firmware_password() -> str:
    header = ROOT / "firmware/main/setup_ap_password.h"
    source = header if header.exists() else ROOT / "firmware/main/app_main.c"
    match = re.search(r'#define\s+DEVICE_SETUP_AP_PASSWORD\s+"([^"]+)"', source.read_text("utf-8"))
    if not match:
        sys.exit(f"No setup password in {source}; pass --password")
    return match.group(1)


def wifi_payload(ssid: str, password: str) -> str:
    """The text format phones understand as "join this network"."""

    def escape(value: str) -> str:
        return re.sub(r'([\;,:"])', r"\\\1", value)

    return f"WIFI:T:WPA;S:{escape(ssid)};P:{escape(password)};;"


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--password", help="setup network password (8-63 characters)")
    parser.add_argument("--out", type=Path, required=True, help="HTML file to write")
    args = parser.parse_args()
    password = args.password or firmware_password()
    if not 8 <= len(password) <= 63:
        sys.exit("The password must have 8 to 63 characters")
    code = segno.make(wifi_payload(SSID, password), error="m", micro=False)
    args.out.write_text(
        PAGE.format(qr=code.svg_inline(scale=4, border=2), ssid=SSID, password=html.escape(password)),
        encoding="utf-8",
    )
    print(f"Wrote {args.out}. Open it and print on A6 paper.")


if __name__ == "__main__":
    main()
