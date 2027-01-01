# ESP_Clock_Matrix

Đồng hồ LED matrix ESP32 hiển thị giờ, thứ, ngày dương lịch, âm lịch, thời tiết ngoài trời, nhiệt độ trong nhà, cùng nội dung chạy chữ tiếng Việt. Dự án hỗ trợ hai cấu hình màn hình **64 × 32 (P5)** và **128 × 64 (P2.5)**.

Repository: https://github.com/ngoctron2510/ESP_Clock_Matrix
## Demo
[https://youtu.be/BUe1Q6WPIAQ/
![Youtube](video-thumb.jpg)]((https://youtu.be/BUe1Q6WPIAQ/)

## Tính năng

- Đồng hồ HH:MM, tùy chọn hiển thị giây ở góc.
- 7 kiểu font đồng hồ + nhiều font tiếng Việt IOT47/VE8.
- Nhiều hiệu ứng: tĩnh, cầu vồng ngang/đồng bộ, thở, lửa, đại dương, rừng xanh, hoàng hôn neon, băng giá và ngẫu nhiên.
- Hàng thông tin luân phiên mỗi 5 giây:
  - Thứ trong tuần.
  - Ngày/tháng/năm dương lịch.
  - Thời tiết Open-Meteo: nhiệt độ và độ ẩm.
  - Nhiệt độ trong nhà đọc từ NTC.
  - Âm lịch, có chế độ hiển thị đầy đủ hoặc rút gọn.
  - Chạy chữ tiếng Việt theo chiều ngang.
- Hơn 10 hiệu ứng chuyển dòng thông tin: trượt, fade, blink, nảy, wipe, quét mở và ngẫu nhiên.
- Tùy chỉnh màu riêng và hiệu ứng riêng cho từng thành phần.
- Màn hình 64×32 hoặc 128×64, có thể chọn trong giao diện web.
- Tự động điều chỉnh độ sáng theo LDR hoặc chọn độ sáng thủ công.
- Chế độ ngủ theo khung giờ, hỗ trợ khoảng thời gian qua đêm.
- RTC RX8025/R8025 I2C giữ giờ khi mất điện hoặc mất WiFi.
- Đồng bộ NTP nhiều máy chủ, có thể đặt chu kỳ từ 15 phút đến 24 giờ.
- FreeRTOS đọc cảm biến và tải thời tiết ở background.
- Cấu hình WiFi, thành phố, GPS, hiển thị, font, màu sắc và OTA bằng trang web.
- AP Mode/captive portal tự động khi chưa có cấu hình.
- Cập nhật firmware qua OTA trên trình duyệt.
- Lưu toàn bộ cấu hình vào NVS.
- Nút reset cấu hình: nhấn nút BOOT hoặc nút ngoài GPIO0 để xóa NVS và khởi động lại AP Mode.

## Danh sách linh kiện

| Linh kiện | Ghi chú |
|---|---|
| ESP32 DevKit V1 | ESP32 DEV/DOIT phổ biến |
| LED Matrix HUB75 | Hỗ trợ 64×32 P5 hoặc 128×64 P2.5 |
| RTC RX8025/R8025 | Module RTC I2C, địa chỉ `0x32` |
| NTC | Cảm biến nhiệt độ trong nhà qua ADC |
| LDR | Cảm biến ánh sáng để tự động chỉnh độ sáng |
| Đèn LED trạng thái | Nối GPIO33 |
| Nguồn 5V | Khuyến nghị tối thiểu 2A cho module LED |

## Sơ đồ chân

Cấu hình chân hiện tại nằm trong [`src/pins.h`].

### HUB75 LED Matrix

| Tín hiệu HUB75 | GPIO ESP32 |
|---|---:|
| R1 | 17 |
| G1 | 5 |
| B1 | 16 |
| R2 | 18 |
| G2 | 19 |
| B2 | 23 |
| A | 22 |
| B | 21 |
| C | 26 |
| D | 25 |
| E | 4 |
| CLK | 14 |
| LAT | 27 |
| OE | 13 |
| GND | GND |

`GPIO4` là chân E của HUB75 nhưng không được kích hoạt với panel 64×32. Nó được kích hoạt cho cấu hình 128×64.

### I2C RTC RX8025/R8025

| RTC | GPIO ESP32 |
|---|---:|
| SDA | 15 |
| SCL | 32 |
| VCC | 3.3V |
| GND | GND |

Địa chỉ I2C: `0x32`.

### Cảm biến analog và đèn trạng thái

| Thiết bị | GPIO ESP32 | Chức năng |
|---|---:|---|
| NTC | 34 | Đọc nhiệt độ, ADC1 |
| LDR | 35 | Đọc ánh sáng, ADC1 |
| LED trạng thái | 33 | Báo trạng thái hoạt động |
| Nút reset cấu hình | 0 | Nhấn để xóa cấu hình |

NTC và LDR chỉ dùng ADC1 để tránh xung đột với WiFi. Thông số mặc định:

- Điện trở nối tiếp NTC: `10 kΩ`.
- Điện trở danh định: `10 kΩ` tại `25°C`.
- Hệ số Beta: `3950`.
- Các chân ADC dùng độ phân giải 12-bit.

> [!CAUTION]
> Không cấp nguồn 5V cho LED matrix trực tiếp từ chân ESP32. Dùng nguồn 5V riêng đủ dòng, nối chung GND và kiểm tra hướng cắm HUB75.

## Cấu hình độ phân giải

Chọn loại panel trong trang web:

| Cấu hình | Độ phân giải | Độ sâu màu mặc định |
|---|---:|---:|
| LED P5 | 64×32 | 8-bit |
| LED P2.5 | 128×64 | 5-bit |

Với 128×64, firmware dùng độ sâu màu thấp hơn để tiết kiệm RAM cho WiFi, web server và HTTPS. Hệ thống có cơ chế thử giảm độ sâu màu nếu không đủ bộ nhớ.

## Cài đặt dự án

Yêu cầu:

- Visual Studio Code.
- PlatformIO IDE.
- Driver USB cho ESP32.

### Clone repository

```bash
git clone https://github.com/ngoctron2510/ESP_Clock_Matrix.git
cd ESP_Clock_Matrix
```

### Build và nạp firmware

```bash
pio run
pio run --target upload
pio run --target uploadfs
pio device monitor
```

`pio run --target upload` nạp firmware. `pio run --target uploadfs` nạp thư mục [`data/`]chứa giao diện web SPIFFS.

### Partition và OTA

[`platformio.ini`] sử dụng:

```ini
board_build.filesystem = spiffs
board_build.partitions = min_spiffs.csv
monitor_speed = 115200
upload_speed = 921600
```

Partition `min_spiffs.csv` có hai vùng app OTA và vùng SPIFFS 128KB. Firmware phải nạp qua USB lần đầu sau khi chuyển sang partition này. OTA không thay thế SPIFFS; nếu giao diện web thay đổi, vẫn cần nạp lại `uploadfs`.

## Cấu hình lần đầu

1. Nạp firmware và filesystem bằng USB.
2. Khi chưa có cấu hình, ESP32 tạo AP:
   - SSID: `ESP32_Clock_xxxx`
   - Mật khẩu: `88888888`
   - Truy cập: `http://192.168.4.1`
3. Kết nối điện thoại/máy tính vào AP.
4. Nhập SSID, mật khẩu WiFi và tọa độ thành phố.
5. Chọn loại panel, font, độ sáng, thông tin hiển thị, màu sắc, hiệu ứng và chế độ ngủ.
6. Lưu cấu hình. ESP32 khởi động lại và tự kết nối WiFi.

Trong chế độ bình thường, ESP32 vẫn giữ AP `ESP32_Clock_xxxx` để truy cập cấu hình và OTA trên mạng LAN/AP.

## Cấu hình qua web

Giao diện web hỗ trợ:

- Quét/chọn mạng WiFi.
- Chọn thành phố Việt Nam có sẵn hoặc nhập tọa độ.
- Chọn panel 64×32 hoặc 128×64.
- Chọn font đồng hồ và font tiếng Việt.
- Bật/tắt giây.
- Bật/tắt thứ, ngày dương lịch, thời tiết ngoài, nhiệt độ trong nhà và âm lịch.
- Chọn định dạng âm lịch đầy đủ hoặc rút gọn.
- Tùy chỉnh text chạy chữ, tốc độ, font, màu và hiệu ứng.
- Tùy chỉnh màu RGB và hiệu ứng cho từng thành phần.
- Chỉnh độ sáng thủ công 10–100%.
- Bật tự động độ sáng theo LDR.
- Cấu hình chế độ ngủ và độ sáng ban đêm.
- Chọn chu kỳ đồng bộ NTP → RTC.
- Cập nhật firmware OTA.

Thư mục giao diện: [`data/index.html`].

## Cập nhật OTA

1. Build firmware:

   ```bash
   pio run
   ```

2. Mở file `.pio/build/esp32dev/firmware.bin`.
3. Truy cập trang web ESP32 qua AP hoặc IP LAN.
4. Chọn mục **Cập nhật Firmware qua WiFi (OTA)**.
5. Chọn `firmware.bin`, nhấn nạp và không tắt nguồn trong khi ghi.

Firmware được ghi vào vùng OTA trống, kiểm tra tính hợp lệ rồi khởi động lại. Thiết bị nhận dữ liệu qua `POST /api/ota`.

## Reset về chế độ cấu hình

Có thể dùng nút BOOT hoặc nút reset ngoài đã nối GPIO0:

1. Nhấn nút liên tục.
2. Thiết bị xóa cấu hình NVS.
3. ESP32 khởi động lại và vào AP/captive portal Mode.

## Thư viện

Dự án dùng các thư viện được khai báo trong `platformio.ini`:

- ESP32-HUB75-MatrixPanel-DMA
- Adafruit GFX
- Adafruit BusIO
- FastLED
- ArduinoJson
- ESPAsyncWebServer
- AsyncTCP

## Cấu trúc thư mục

```text
ESP_Clock_Matrix/
├── platformio.ini
├── data/
│   └── index.html
├── src/
│   ├── main.cpp
│   ├── pins.h
│   ├── display.cpp/h
│   ├── config_manager.cpp/h
│   ├── web_server.cpp/h
│   ├── wifi_manager.cpp/h
│   ├── rtc_manager.cpp/h
│   ├── indoor_sensor.cpp/h
│   ├── weather.cpp/h
│   ├── lunar_calendar.cpp/h
│   ├── reset_button.cpp/h
│   ├── status_led.cpp/h
│   └── vn_font.cpp/h
├── LED_MATRIX_SETUP.md
├── Bin_file/
└── README.md
```

## Xử lý sự cố

### Matrix không sáng

- Kiểm tra nguồn 5V và dòng tải.
- Nối chung GND.
- Kiểm tra từng chân HUB75, đặc biệt R2/G2/B2/A/B/C/D/CLK/LAT/OE.
- Xác nhận không dùng nhầm chân GPIO cho board ESP32 khác.

### WiFi không kết nối

- Kiểm tra SSID/password.
- Reset cấu hình bằng nút GPIO0.
- Mở Serial Monitor ở tốc độ 115200 để xem log.

### Nhiệt độ NTC sai

- Kiểm tra mạch phân áp và thông số điện trở.
- Kiểm tra `NTC_PIN 34`.
- Điều chỉnh `NTC_SERIES_RESISTOR`, `NTC_NOMINAL_RESIST` và `NTC_BETA_COEFFICIENT` trong `src/pins.h`.

### RTC không hoạt động

- Kiểm tra SDA=15, SCL=32.
- Kiểm tra điện áp 3.3V và GND.
- Xác nhận module RX8025/R8025 có địa chỉ I2C `0x32`.

### OTA báo lỗi hoặc không khởi động lại

- Chọn đúng file `.pio/build/esp32dev/firmware.bin`.
- Không cắt nguồn trong khi ghi.
- Với firmware lần đầu nạp partition mới, nạp qua USB.
- Nếu giao diện web cũ, chạy `pio run --target uploadfs`.

## Tác giả
Huỳnh Ngọc Trọn — Mobile: [0963251086]
Có tham khảo phát triển từ https://github.com/mvtcode/esp32-project/tree/clock của [Mạc Tân]— Mobile: [0964 335 688] và https://github.com/daonguyen207/FontMaker
