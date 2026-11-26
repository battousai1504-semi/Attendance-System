# Lời chào theo danh sách lớp trên Ubuntu

Robot dùng **STT trong danh sách lớp làm Student ID** khi danh sách lớp đã được
nạp vào robot (xem [HANDOVER_GUIDE.md](HANDOVER_GUIDE.md)). Vì vậy có thể thu
âm và chuẩn bị thẻ SD **trước** khi chụp mặt: lời chào của STT `N` luôn là
`/mp3/<1000+N>.mp3`, bất kể học sinh được chụp mặt theo thứ tự nào.

1. Tạo gói danh sách lớp và kiểm tra tên (STT trùng, tên trùng, tên quá dài):

   ```bash
   python3 tools/build_class_roster.py /duong-dan/danh-sach-lop.xlsx \
     --class 5A1 --out audio-source/5A1
   ```

   Soát `audio-source/5A1/class_roster.txt` với giáo viên. Giữ `audio-source/`
   trên máy cá nhân; Git đã bỏ qua thư mục này.

2. Với mỗi dòng `N|Họ tên|Lớp`, thu **một file trọn câu** “Xin chào [họ tên],
   bạn đã điểm danh thành công.” và đặt tên `student_00NN.mp3` (ví dụ STT 7 →
   `student_0007.mp3`). Không ghép nhiều đoạn khi phát. Xuất MP3 mono, giữ âm
   lượng các file gần nhau. Sáu file hệ thống cũng phải có: `ready.mp3`,
   `attendance_success.mp3`, `duplicate.mp3`, `time_unavailable.mp3`,
   `enroll_success.mp3`, `system_error.mp3`.

3. Cắm thẻ microSD, xác định **đúng mountpoint** bằng `lsblk -f`, sao lưu thẻ
   rồi chép. Thư mục đích là `/mp3/` trên thẻ: `0001.mp3`…`0006.mp3` cho câu hệ
   thống theo thứ tự trên, `10NN.mp3` cho STT `NN`. Sau đó kiểm tra:

   ```bash
   python3 tools/build_class_roster.py /duong-dan/danh-sach-lop.xlsx \
     --class 5A1 --out audio-source/5A1 --sd /media/$USER/TEN_THE
   sync
   ```

   Script liệt kê từng file thiếu kèm STT/tên và cảnh báo clip thừa không thuộc
   danh sách. Chỉ giao thẻ khi script báo đủ.

4. Lắp thẻ vào DFPlayer khi đã tắt nguồn, mở portal `/config` → **Âm thanh** →
   **Kiểm tra lời chào theo học sinh**, nhập vài STT đầu/giữa/cuối và nghe tên.

Khi lớp có thêm học sinh: thêm dòng STT mới vào Excel, thu thêm đúng một file,
chép lên thẻ và thêm một dòng vào sheet `Students`. Danh sách trên robot chỉ
thay được khi robot chưa có khuôn mặt nào, nên nếu đã đăng ký mặt thì phải xóa
toàn bộ khuôn mặt và đăng ký lại cả lớp.

## Robot cũ chưa nạp danh sách lớp

Robot không có danh sách lớp sẽ dùng chế độ gõ tên tay: ID là thứ tự chụp mặt.
Khi đó lấy `curl -fsS http://192.168.4.1/students -o students.json` sau khi
đăng ký và dùng `tools/plan_audio_from_xlsx.py` cùng `tools/prepare_audio_sd.sh`
như trước. Chế độ này không phù hợp để bàn giao từ xa.
