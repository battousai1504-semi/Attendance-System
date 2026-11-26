import csv
import io
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import build_class_roster as tool  # noqa: E402


def make_workbook(path, rows):
    cells = []
    for index, (stt, name) in enumerate(rows, start=4):
        cells.append(
            f'<row r="{index}"><c r="A{index}"><v>{stt}</v></c>'
            f'<c r="B{index}" t="inlineStr"><is><t>{name}</t></is></c></row>')
    sheet = ('<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">'
             '<sheetData><row r="1"><c r="A1" t="inlineStr"><is><t>STT</t></is></c>'
             '<c r="B1" t="inlineStr"><is><t>HỌ VÀ TÊN</t></is></c></row>'
             + "".join(cells) + '</sheetData></worksheet>')
    with ZipFile(path, "w") as archive:
        archive.writestr("xl/worksheets/sheet1.xml", sheet)


class BuildClassRosterTest(unittest.TestCase):
    def run_tool(self, *args):
        output = io.StringIO()
        with redirect_stdout(output):
            code = tool.main(list(args))
        return code, output.getvalue()

    def test_stt_is_student_id_everywhere(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            make_workbook(root / "lop.xlsx",
                          [("2", "Vũ  Đình Mẫu"), ("1", "Lý Văn Tèo"), ("3.0", "Nguyễn Thị Ánh")])
            sd = root / "sd" / "mp3"
            sd.mkdir(parents=True)
            for track in list(range(1, 7)) + [1001, 1002]:
                (sd / f"{track:04d}.mp3").write_bytes(b"x")
            (sd / "1009.mp3").write_bytes(b"x")
            code, out = self.run_tool(str(root / "lop.xlsx"), "--class", "5A1",
                                      "--out", str(root / "out"), "--sd", str(root / "sd"))
            self.assertEqual(code, 1)
            self.assertIn("THIẾU /mp3/1003.mp3 (STT 3: Nguyễn Thị Ánh)", out)
            self.assertIn("1009.mp3", out)
            roster = (root / "out" / "class_roster.txt").read_text(encoding="utf-8")
            self.assertIn("1|Lý Văn Tèo|5A1\n2|Vũ Đình Mẫu|5A1\n3|Nguyễn Thị Ánh|5A1\n", roster)
            with open(root / "out" / "students_sheet.csv", encoding="utf-8") as handle:
                sheet = list(csv.reader(handle))
            self.assertEqual(sheet[0][:4], ["Student ID", "Name", "Class", "Active"])
            self.assertEqual(sheet[1][:4], ["1", "Lý Văn Tèo", "5A1", "TRUE"])
            (sd / "1003.mp3").write_bytes(b"x")
            code, out = self.run_tool(str(root / "lop.xlsx"), "--class", "5A1",
                                      "--out", str(root / "out"), "--sd", str(root / "sd"))
            self.assertEqual(code, 0, out)
            self.assertIn("đủ 6 câu hệ thống và 3 lời chào", out)

    def test_rejects_ambiguous_lists(self):
        with self.assertRaisesRegex(ValueError, "STT 1 bị trùng"):
            tool.validate([(1, "A"), (1, "B")], "5A1")
        with self.assertRaisesRegex(ValueError, "Tên trùng"):
            tool.validate([(1, "Lý Văn Tèo"), (2, "lý văn tèo")], "5A1")
        with self.assertRaisesRegex(ValueError, "từ 1 đến 50"):
            tool.validate([(51, "A")], "5A1")
        with self.assertRaisesRegex(ValueError, "byte"):
            tool.validate([(1, "Nguyễn " * 8)], "5A1")
        with self.assertRaisesRegex(ValueError, "Tên lớp"):
            tool.validate([(1, "A")], "LOP-QUA-DAI-12345")


if __name__ == "__main__":
    unittest.main()
