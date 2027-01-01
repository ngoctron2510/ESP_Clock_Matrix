#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include "config_manager.h"

// [Blocking] Kết nối WiFi có chờ - dùng khi thực sự cần WiFi ngay
void connectWiFi(const ConfigData& config);

// [Non-blocking] Bắt đầu kết nối WiFi nền - trả về ngay, không block
void startWiFiBackground(const ConfigData& config);

// [Non-blocking] Gọi mỗi vòng loop để xử lý kết quả WiFi nền
// Trả về true nếu vừa kết nối thành công trong lần gọi này
bool tickWiFiBackground();

#endif
