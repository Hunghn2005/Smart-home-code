# Changelog

## [2026-05-11]
### Added
- **Startup Safety Lock**: Triển khai mẫu thiết kế `digitalWrite-before-pinMode` ở đầu `setup()` để khóa cứng chân Bơm (Active Low) ngay khi cấp nguồn, loại bỏ tiếng "blip" lúc khởi động.
- **StartupReady Guard**: Cờ hiệu trong `SensorControl` ngăn PWM bơm kích hoạt cho đến khi cảm biến được đọc thực tế lần đầu, tránh xung nhiễu ADC lúc boot.

### Changed
- Cập nhật vị trí mở **Motor 3 (Cửa)** từ `10000` lên `11000` để mở rộng hơn.
- Cập nhật vị trí mở **Motor 2 (Dàn phơi)** từ `-1500` về `-1000` theo yêu cầu thực tế.

### Fixed
- Lỗi bơm nước tự động chạy một chút rồi mới tắt khi vừa cắm điện.
- Lỗi nhiễu tín hiệu chéo giữa các chân GPIO lúc khởi động.

---

### Added
- **Staggered Updates (100ms ticks)**: Chia nhỏ các tác vụ nặng (LCD, Blynk) ra nhiều giai đoạn để mạch không bị khựng (pausing).
- **Non-blocking Blynk**: Chuyển sang `Blynk.config()` và `WiFi.begin()` giúp mạch vẫn chạy mượt ngay cả khi mất mạng hoặc server Blynk chậm.
- **State-driven Pump PWM**: Chỉ cập nhật `analogWrite` khi trạng thái bơm thay đổi, giảm tải xử lý.

### Changed
- Khôi phục tính năng **Bơm nước tự động** dựa trên độ ẩm đất.
- Cập nhật ngưỡng **DRY_THRESHOLD** lên `3700` theo kết quả thực tế.
- Đổi tên biến `password` thành `passwordModeActive` để code tường minh hơn.

### Fixed
- Lỗi mạch chạy một lúc lại bị "đứng hình" định kỳ (do nghẽn dữ liệu Blynk và I2C).
- Lỗi bơm luôn chạy 100% trong quá trình test nhiễu trước đó.

---


## [2026-05-06]
### Added
- Điều khiển **Servo1** (GPIO25) qua Blynk V15: `0` → 0°, `1` → 90°.
- Tính năng **Serial2Door**: Điều khiển Servo2 (GPIO33) qua UART2 (RX:16, TX:17).
  - Nhận ký tự `'1'` → mở cửa (90°), tự đóng (180°) sau 3 giây.
  - Re-triggerable: nhận thêm `'1'` trong khi mở sẽ reset lại timer 3 giây.

### Fixed
- **Motor 3 auto-close**: Thêm flag `doorReachedTarget` và timestamp `doorOpenedAt`.
  Motor 3 hiện tự đóng chính xác sau 3 giây khi đạt vị trí đích (10000 steps).
- **LCD flickering**: Cờ `volatile bool password` ngăn `SensorControl` ghi LCD
  trong khi `Security` namespace đang hiển thị giao diện nhập mật khẩu.

---

## [2026-04-26]
### Added
- Tính năng **Step 4**: Điều khiển cửa bảo mật bằng Keypad 3x4 qua I2C PCF8574.
- Nhập mật khẩu `1234` + `#` thành công sẽ kích hoạt Motor 3 (Step 4) mở.
- Thêm thư viện `Keypad_I2C` (joeyoung/arduino_keypads via GitHub) và `Keypad`.

---

## [2026-04-24]
### Added
- Thư viện `htmltiger/dhtESP32-rmt` thay thế Adafruit DHT để đọc không chặn (non-blocking).
- Log Serial chi tiết giá trị Raw của LDR và các cảm biến khác.
- Buzzer alert khi gas vượt ngưỡng (GAS_THRESHOLD=3000), kêu 2 giây.

### Changed
- Cấu trúc lại hàm `update()` của cảm biến: Chia làm 2 luồng đọc nhanh (500ms) và đọc chậm (2s) để bảo vệ xung nhịp motor.
- Chuyển logic kích hoạt IR sang mức `LOW` (Active Low).
- Motor Task chuyển sang FreeRTOS Task riêng trên Core 1 (Priority 3).

### Fixed
- Lỗi motor chạy bị "cà giật" do thư viện DHT cũ gây chặn CPU.
- Lỗi LED 12 luôn sáng do logic IR bị ngược.
- Lỗi typo "--- cấu hình hệ thống ---cou" trong `main.cpp`.
- Lỗi gõ nhầm `digitalWrite` thay vì `digitalRead` trong logic IR.
