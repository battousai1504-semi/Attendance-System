# Bàn giao robot cho trường

Mục tiêu: khách nhận robot, nhập Wi-Fi, đăng ký khuôn mặt theo danh sách lớp
có sẵn là điểm danh được ngay. Không cần gõ tên, thu âm hay sửa Google Sheet.

Nguyên tắc: **STT trong danh sách lớp là Student ID cố định ở mọi nơi**. Học
sinh STT 7 có lời chào `/mp3/1007.mp3`, dòng `Student ID = 7` trong sheet
`Students`, và mọi lượt điểm danh gửi `student_id = 7`, dù em được chụp mặt
trước hay sau. Thứ tự chụp mặt không quan trọng.

## Phần A — Người lắp đặt chuẩn bị trước khi gửi

Làm trên Ubuntu, tại thư mục repository. Giữ mọi file có tên học sinh ngoài
Git (ví dụ trong `audio-source/`, đã được `.gitignore`).

1. **Tạo gói danh sách lớp** từ file Excel. Mặc định cột A là STT, cột B là họ
   tên, đọc ở sheet đầu tiên. Nếu khác, dùng `--stt-column`/`--name-column`.

   ```bash
   python3 tools/build_class_roster.py /duong-dan/danh-sach-lop.xlsx \
     --class 5A1 --out audio-source/5A1 --sd /media/$USER/TEN_THE
   ```

   Script từ chối STT trùng, tên trùng, STT ngoài 1–50 và tên dài quá 47 byte.
   Với `--sd`, script kiểm tra thẻ có đủ `/mp3/0001…0006.mp3` và một lời chào
   `/mp3/10NN.mp3` cho mỗi STT. Thẻ phải **không thiếu file nào** (exit code 0)
   trước khi giao. Nếu chưa có lời chào, xem
   [AUDIO_CLASS_ROSTER_GUIDE.md](AUDIO_CLASS_ROSTER_GUIDE.md).

2. **Điền sheet `Students`**: mở `audio-source/5A1/students_sheet.csv`, dán các
   dòng dữ liệu (bỏ dòng tiêu đề) vào sheet `Students`. Cột `Active` phải là
   `TRUE`. Nếu dùng sheet `Classes`, thêm lớp với `Active = TRUE`.

3. **Nạp vào robot** (robot đang ở portal `RobotSetup`, máy nối AP đó):
   - mở `http://192.168.4.1/` → **Quản trị viên**;
   - nếu robot còn khuôn mặt test: **Xóa toàn bộ khuôn mặt** (nhập `RESET`);
   - chọn `audio-source/5A1/class_roster.txt` → **Nạp danh sách lớp**;
   - trang phải hiện “Học sinh tiếp theo: STT 1 · …” và `0 / <sĩ số>`.

   Robot chỉ nhận danh sách mới khi chưa có khuôn mặt nào, nên không thể vô tình
   đổi STT của em đã đăng ký.

4. **Kiểm tra cuối** trên trang `/config`: Wi-Fi/cloud đã kiểm tra thành công,
   bật âm thanh, phát thử vài lời chào có tên (đầu/giữa/cuối danh sách).
   Script Property `OTA_ENABLED=false` trừ khi đã có bản OTA được duyệt.
   Đặt Script Property `REPORT_EMAIL` = email nhận báo cáo cuối buổi của giáo
   viên. Buổi học tự mở/đóng theo thời khóa biểu thứ 2–6 (`SCHOOL_PERIODS` trong
   `Code.gs`): sáng nhận điểm danh từ 06:00, sau 07:30 là muộn, kết thúc 10:30;
   chiều từ 12:30, sau 14:00 là muộn, kết thúc 16:20. Trigger
   `closeExpiredSessions` (5 phút) phải đang chạy (`installPhase2Automation`).

5. **Gửi cho khách**: robot + DFPlayer + loa + thẻ SD đã lắp, mật khẩu Wi-Fi
   `RobotSetup` (trong `firmware/main/setup_ap_password.h` của bản build), link
   dashboard và tài khoản giáo viên, cùng Phần B dưới đây.

## Phần B — Hướng dẫn cho nhà trường

**Lần đầu (khoảng 2 phút + 30 giây mỗi học sinh)**

1. Cắm nguồn robot. Robot chưa có khuôn mặt nên tự phát Wi-Fi `RobotSetup`.
2. Điện thoại/máy tính kết nối Wi-Fi `RobotSetup` (mật khẩu được gửi kèm).
   Nếu máy báo “không có Internet”, chọn **vẫn giữ kết nối**.
3. Mở `http://192.168.4.1/config`, chọn Wi-Fi 2,4 GHz của trường, nhập mật
   khẩu, bấm **Kiểm tra và lưu cấu hình** (mục “Cài đặt kỹ thuật” để nguyên).
   Khi trang báo đã kiểm tra và lưu, bấm **Khởi động lại để áp dụng**.
4. Kết nối lại `RobotSetup`, mở `http://192.168.4.1/`. Trang hiện tên em tiếp
   theo. Mời em đứng cách camera 40–80 cm, nhìn thẳng, một mình trong khung
   hình, bấm **📸 Chụp & đăng ký em này**. Robot phát tiếng xác nhận.
   - Em vắng: bấm **⏭ Bỏ qua**.
   - Chụp nhầm người: bấm **↩ Hoàn tác em vừa chụp** rồi chụp lại.
5. Bấm **✅ Kết thúc buổi đăng ký**. Robot nói câu sẵn sàng và bắt đầu điểm danh.

**Hằng ngày giáo viên không cần làm gì**: buổi sáng và buổi chiều tự mở, tự
đóng theo thời khóa biểu (thứ 2–6). Học sinh nhìn camera, robot nói “Xin chào
[tên]…”. Đến sau 07:30 (sáng) hoặc 14:00 (chiều) được tính đi muộn. Mất điện
hay mất mạng buổi sáng robot vẫn điểm danh và tự gửi khi có mạng lại. Cuối buổi
báo cáo được gửi qua email. Muốn xem ai vắng thì mở dashboard. Ngày nghỉ không
có ai điểm danh: buổi tự hủy, không gửi email.

**Đăng ký bù / sửa** (em vắng hôm đăng ký, em mới chuyển đến danh sách đã có
STT): khi robot đang chạy, giữ nút **BOOT 2,5 giây** rồi thả, làm lại bước 2
và 4–5. Em đã đăng ký hiện dấu ✅ và không bị ảnh hưởng.

**Đổi Wi-Fi**: giữ BOOT 2,5 giây, làm bước 2–3.

**Không làm**: không bấm RST khi đang giữ BOOT, không rút thẻ nhớ/dây loa khi
đang có điện, không nạp lại firmware bằng `erase-flash`.
