# Voice lines on the SD card

MP3 files in `/mp3/`. v3 cards already have tracks 1–6 and the greetings;
tracks 7–10 are new in v4. A missing track is silent: everything also shows
on the setup page, so an old card keeps working.

| File | When | Suggested text |
|---|---|---|
| `0001.mp3` | Ready for attendance | Robot điểm danh đã sẵn sàng. |
| `0002.mp3` | Check-in, when the student's own greeting is missing | Bạn đã điểm danh thành công. |
| `0003.mp3` | Already checked in | Bạn đã điểm danh rồi. |
| `0004.mp3` | No clock and the waiting list is full | Robot đang chờ kết nối mạng. |
| `0005.mp3` | Face captured | Đã chụp xong. |
| `0006.mp3` | Something failed | Robot đang gặp lỗi. Nhờ cô kiểm tra giúp. |
| `0007.mp3` | Capture starts; keep it to 3 seconds | Em nhìn vào robot nhé. Ba, hai, một. |
| `0008.mp3` | No network for 3 minutes | Robot mất kết nối mạng, nhưng vẫn điểm danh bình thường. |
| `0009.mp3` | Waiting for setup | Robot đang chờ cài đặt. Thầy cô quét mã QR trên robot nhé. |
| `0010.mp3` | Capture did not work | Robot chưa thấy rõ mặt. Em đứng gần lại và nhìn thẳng nhé. |
| `1001.mp3` … `1050.mp3` | Check-in of STT 1 … 50 | Xin chào [tên], bạn đã điểm danh thành công. |

Tracks 7–10 can be made free of charge and without internet with
[VieNeu-TTS](https://github.com/pnnbao97/VieNeu-TTS) (Apache 2.0). Its southern
women's voices are "Thùy Dung" and "Mỹ Duyên".
