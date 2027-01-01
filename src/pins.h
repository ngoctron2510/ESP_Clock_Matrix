#ifndef PINS_H
#define PINS_H

// =============================================================================
// CẤU HÌNH CHÂN PHẦN CỨNG CHO BO MẠCH ESP32 LED MATRIX P5 (R8025 + NTC + LDR)
// =============================================================================
// Lưu ý: Trên bo mạch thật có 2 IC đệm 74HC245 cho cổng HUB75, IC RTC R8025,
// cảm biến nhiệt độ NTC và quang trở LDR. Vì đường mạch nằm dưới linh kiện/ESP32,
// hãy kiểm tra lại bằng đồng hồ đo thông mạch nếu mạch của bạn dùng chân khác.

// --- 1. LED Matrix P5 (HUB75 qua 2x 74HC245) ---
#define HUB75_R1_PIN  17
#define HUB75_G1_PIN  5
#define HUB75_B1_PIN  16
#define HUB75_R2_PIN  18   // Đã xác nhận đúng R2 (đỏ nửa dưới)
#define HUB75_G2_PIN  19   // Đã xác nhận đúng G2 (xanh lá nửa dưới)
#define HUB75_B2_PIN  23    // CHÚ Ý: GPIO 4 hiện không lên màu B2 -> kiểm tra lại chân B2 (đã xác nhận là chân IO23)
#define HUB75_A_PIN   22
#define HUB75_B_PIN   21
#define HUB75_C_PIN   26
#define HUB75_D_PIN   25
#define HUB75_E_PIN   4   // Không dùng cho panel 64x32 (đặt 18 nếu dùng 64x64)
#define HUB75_CLK_PIN 14
#define HUB75_LAT_PIN 27
#define HUB75_OE_PIN  13

// --- 2. Module RTC I2C R8025 / RX8025 (địa chỉ I2C 0x32) ---
#define RTC_SDA_PIN   15
#define RTC_SCL_PIN   32
#define RX8025_ADDR   0x32

// --- 3. Cảm biến Analog trên bo mạch (ADC1 - an toàn khi dùng WiFi) ---
#define NTC_PIN       34   // Điện trở nhiệt NTC (đo nhiệt độ trong nhà)
#define LDR_PIN       35   // Quang trở LDR (đo ánh sáng môi trường)
#define LDR_INVERT    false // Đổi thành true nếu trời sáng mà độ sáng lại giảm
#define LED_PIN       33   // Đèn LED

// Tham số cầu phân áp & NTC (điều chỉnh theo linh kiện thực tế trên mạch)
#define NTC_SERIES_RESISTOR  10000.0f  // Điện trở nối tiếp (Ohm, thường 10k)
#define NTC_NOMINAL_RESIST   10000.0f  // Giá trị NTC ở 25°C (Ohm, thường 10k)
#define NTC_NOMINAL_TEMP     25.0f     // Nhiệt độ danh định (°C)
#define NTC_BETA_COEFFICIENT 3950.0f   // Hệ số Beta (thường 3950)
#define NTC_PULLUP_TO_3V3    true      // true: 3V3 -> R -> ADC -> NTC -> GND
                                       // false: 3V3 -> NTC -> ADC -> R -> GND

// --- 4. Nút nhấn Reset cấu hình (chân '0' trên header nạp) ---
#define RESET_BUTTON_PIN 0

#endif // PINS_H
