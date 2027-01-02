# Hướng dẫn kết nối LED Matrix HUB75 với ESP32

Tài liệu này mô tả cấu hình phần cứng đang được firmware sử dụng. Firmware hỗ trợ hai loại panel:

| Cấu hình | Độ phân giải | Chân E |
|---|---:|---|
| LED P5 | 64×32 | Không kích hoạt |
| LED P2.5 | 128×64 | Kích hoạt GPIO4 |

Nguồn chân được cấu hình trong [`src/pins.h`](src/pins.h) và được nạp vào bộ điều khiển matrix trong `src/display.cpp`.

## 1. Kết nối LED Matrix HUB75

| Tín hiệu HUB75 | GPIO ESP32 | Chức năng |
|---|---:|---|
| R1 | 17 | Dữ liệu đỏ nửa trên |
| G1 | 5 | Dữ liệu xanh lá nửa trên |
| B1 | 16 | Dữ liệu xanh dương nửa trên |
| R2 | 18 | Dữ liệu đỏ nửa dưới |
| G2 | 19 | Dữ liệu xanh lá nửa dưới |
| B2 | 23 | Dữ liệu xanh dương nửa dưới |
| A | 22 | Chọn hàng bit 0 |
| B | 21 | Chọn hàng bit 1 |
| C | 26 | Chọn hàng bit 2 |
| D | 25 | Chọn hàng bit 3 |
| E | 4 | Chọn hàng bổ sung cho panel 128×64 |
| CLK | 14 | Xung clock |
| LAT | 27 | Chốt dữ liệu |
| OE | 13 | Output enable, mức thấp là kích hoạt |
| GND | GND | Chân đất |

Với panel 64×32, firmware không kích hoạt chân E. Với panel 128×64, firmware kích hoạt GPIO4 làm chân E.

### Sơ đồ HUB75

```text
HUB75                    ESP32
R1  --------------------> GPIO17
G1  --------------------> GPIO5
B1  --------------------> GPIO16
R2  --------------------> GPIO18
G2  --------------------> GPIO19
B2  --------------------> GPIO23
A   --------------------> GPIO22
B   --------------------> GPIO21
C   --------------------> GPIO26
D   --------------------> GPIO25
E   --------------------> GPIO4
CLK --------------------> GPIO14
LAT --------------------> GPIO27
OE  --------------------> GPIO13
GND --------------------> GND
```

Kiểm tra hướng cắm connector HUB75; không đảo dây 5V/GND.

## 2. Kết nối RTC RX8025/R8025

| RTC | GPIO ESP32 |
|---|---:|
| SDA | 15 |
| SCL | 32 |
| VCC | 3.3V |
| GND | GND |

Module RTC dùng I2C tại địa chỉ `0x32`.

```text
RTC RX8025/R8025         ESP32
SDA --------------------> GPIO15
SCL --------------------> GPIO32
VCC --------------------> 3.3V
GND --------------------> GND
```

## 3. NTC, LDR, đèn trạng thái và nút reset

| Thiết bị | GPIO ESP32 | Chức năng |
|---|---:|---|
| NTC | 34 | Đo nhiệt độ trong nhà, ADC1 |
| LDR | 35 | Đo ánh sáng, ADC1 |
| Đèn LED trạng thái | 33 | Báo trạng thái hoạt động |
| Nút reset cấu hình | 0 | Giữ/nhấn BOOT để xóa NVS |

NTC và LDR dùng ADC1 để tránh xung đột với WiFi.

- Điện trở nối tiếp NTC: `10 kΩ`.
- Điện trở danh định NTC: `10 kΩ` tại `25°C`.
- Hệ số Beta mặc định: `3950`.
- Các chân ADC dùng độ phân giải 12-bit.

## 4. Cấp nguồn

> [!CAUTION]
> Không cấp nguồn 5V cho LED matrix trực tiếp từ chân ESP32.

- Dùng nguồn 5V riêng đủ dòng cho LED matrix.
- Khuyến nghị nguồn 5V/5A trở lên cho một panel trong điều kiện độ sáng cao.
- Nối GND chung giữa nguồn LED matrix, ESP32 và các module.
- ESP32 có thể cấp/nhận điện qua VIN/5V hoặc cổng USB.

```text
Nguồn 5V đủ dòng
├── 5V ----> VCC/5V của LED matrix
├── GND ---> GND của LED matrix
└── GND ---> GND ESP32

ESP32
└── Đường USB/VIN được cấp riêng theo bo mạch

LED Matrix GND ----------------> GND ESP32
```

Nếu panel nhiều liên kết, cộng dòng tải dự kiến và dùng cấp nguồn phù hợp cho từng module theo nhu cầu thực tế.

## 5. Cấu hình trong firmware

Chọn loại panel trong trang web:

| Cấu hình web | Độ phân giải | Độ sâu màu mặc định |
|---|---:|---:|
| LED P5 | 64×32 | 8-bit |
| LED P2.5 | 128×64 | 5-bit |

Firmware dùng độ sâu màu 5-bit cho 128×64 để tiết kiệm RAM cho WiFi, web server và HTTPS.

## 6. Kiểm tra sau khi nối

1. Kiểm tra nguồn 5V và GND chung trước khi bật.
2. Kiểm tra từng chân HUB75, đặc biệt R2/G2/B2/A/B/C/D/CLK/LAT/OE.
3. Kiểm tra RTC: SDA=15, SCL=32.
4. Kiểm tra NTC=34, LDR=35 và đèn trạng thái=33.
5. Nạp firmware rồi mở Serial Monitor ở tốc độ `115200`.
6. Chọn đúng panel trong giao diện web.

## 7. Xử lý sự cố

### Matrix không sáng

- Kiểm tra nguồn 5V đủ dòng và GND chung.
- Kiểm tra connector HUB75 cắm đúng hướng.
- Kiểm tra GPIO17/5/16/18/19/23/22/21/26/25/14/27/13.
- Với panel 128×64, kiểm tra GPIO4 làm chân E.

### Màu sắc sai

- Kiểm tra R1/G1/B1 và R2/G2/B2.
- Không đổi GPIO mà không cập nhật đồng bộ trong `src/pins.h` và firmware.

### RTC không hoạt động

- Kiểm tra SDA=15, SCL=32.
- Kiểm tra nguồn 3.3V và GND.
- Xác nhận module RX8025/R8025 có địa chỉ I2C `0x32`.

### Nhiệt độ NTC sai

- Kiểm tra NTC tại GPIO34.
- Kiểm tra mạch phân áp 10 kΩ và thông số trong `src/pins.h`.
- Điều chỉnh `NTC_SERIES_RESISTOR`, `NTC_NOMINAL_RESIST` và `NTC_BETA_COEFFICIENT` nếu linh kiện thực tế khác mặc định.


