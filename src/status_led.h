#ifndef STATUS_LED_H
#define STATUS_LED_H

enum StatusLedMode {
  LED_MODE_OFF,             // Tắt hẳn
  LED_MODE_ON,              // Sáng liên tục (đang khởi động)
  LED_MODE_NORMAL,          // Hoạt động bình thường: nháy chu kỳ 1 giây (500ms sáng / 500ms tắt)
  LED_MODE_CONFIG,          // Chế độ cấu hình AP: nháy nhanh (150ms sáng / 150ms tắt)
  LED_MODE_WIFI_CONNECTING, // Mất WiFi / đang kết nối lại: nháy kép mỗi 1 giây
  LED_MODE_SLEEP            // Chế độ ngủ: nháy nhẹ 50ms mỗi 3 giây
};

// Khởi tạo chân LED báo trạng thái
void initStatusLed();

// Đặt chế độ nhấp nháy cho LED
void setStatusLedMode(StatusLedMode mode);

// Cập nhật trạng thái LED (gọi liên tục trong loop, non-blocking)
void updateStatusLed();

// Nháy nhanh báo hiệu đã nhận lệnh Reset trước khi khởi động lại
void blinkStatusLedReset();

#endif // STATUS_LED_H
