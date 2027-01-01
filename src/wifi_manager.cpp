#include "wifi_manager.h"
#include "display.h"
#include "reset_button.h"
#include <Arduino.h>
#include <WiFi.h>

// Connect to WiFi using stored configuration with retry mechanism
void connectWiFi(const ConfigData& config) {
  static int retryCount = 0;
  static unsigned long lastRetryTime = 0;

  Serial.println("Connecting WiFi...");
  Serial.printf("SSID: %s\n", config.ssid);
  Serial.printf("Retry attempt: %d\n", retryCount);

  // Show "Waiting WiFi..." on LED display
  dma_display->clearScreen();
  dma_display->setTextSize(1);
  dma_display->setCursor(2, 4);
  dma_display->setTextColor(dma_display->color565(255, 165, 0)); // Orange color
  dma_display->print("Waiting");
  dma_display->setCursor(4, 20);
  dma_display->print("WiFi...");

  WiFi.mode(WIFI_AP_STA);
  WiFi.begin(config.ssid, config.password);

  // Calculate timeout based on retry count (exponential backoff)
  // First attempt: 10s, then 11s, 12s, 13s, etc. (max 30s)
  int timeoutSeconds = min(10 + retryCount, 30);
  int timeout = 0;
  int maxTimeout = timeoutSeconds * 2; // *2 because delay is 500ms

  Serial.printf("Timeout: %d seconds\n", timeoutSeconds);
  Serial.println("(Press BOOT button to enter config mode)");

  while (WiFi.status() != WL_CONNECTED && timeout < maxTimeout) {
    delay(500);
    Serial.print(".");
    timeout++;

    // CHECK RESET BUTTON during WiFi connection!
    checkResetButton();

    // Blink display every second to show activity
    if (timeout % 2 == 0) {
      dma_display->clearScreen();
    } else {
      dma_display->setCursor(2, 4);
      dma_display->setTextColor(dma_display->color565(255, 165, 0));
      dma_display->print("Waiting");
      dma_display->setCursor(4, 20);
      dma_display->print("WiFi...");
    }
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("WiFi Connected!");
    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());
    
    // Configure time with multiple NTP servers for better reliability
    // 1. vn.pool.ntp.org (Vietnam - lowest latency)
    // 2. pool.ntp.org (Global - backup)
    // 3. time.google.com (Google - reliable backup)
    configTime(7 * 3600, 0, "vn.pool.ntp.org", "pool.ntp.org", "time.google.com");

    // Reset retry count on successful connection
    retryCount = 0;

    // Show success message briefly
    dma_display->clearScreen();
    dma_display->setCursor(2, 4);
    dma_display->setTextColor(dma_display->color565(0, 255, 0)); // Green
    dma_display->print("WiFi OK!");
    delay(1000);
  } else {
    Serial.println("\nWiFi Failed!");
    retryCount++;
    
    // Limit retry attempts to prevent infinite loop
    if (retryCount > 10) {
      Serial.println("Too many retries! Hold BOOT button to reconfigure...");
      retryCount = 0; // Reset counter but keep trying
    }
    
    lastRetryTime = millis();

    // Show retry message
    dma_display->clearScreen();
    dma_display->setTextSize(1);
    dma_display->setCursor(2, 4);
    dma_display->setTextColor(dma_display->color565(255, 0, 0)); // Red
    dma_display->print("WiFi");
    dma_display->setCursor(2, 14);
    dma_display->print("Failed");
    dma_display->setCursor(2, 24);
    dma_display->printf("Retry:%d", retryCount);
    
    // Show hint to press BOOT button
    dma_display->setTextSize(1);
    dma_display->setCursor(2, 4);
    dma_display->setTextColor(dma_display->color565(255, 100, 0));
    dma_display->print("Press");
    dma_display->setCursor(2, 14);
    dma_display->print("BOOT");
    dma_display->setCursor(2, 24);
    dma_display->print("to cfg");
    
    // Wait and check button during delay
    for (int i = 0; i < 20; i++) { // 20 * 100ms = 2 seconds
      delay(100);
      checkResetButton();
    }

    // Disconnect STA before retry (keep AP active)
    WiFi.disconnect(false, false);
    delay(500);
    
    // DON'T use recursive call - just return and let loop() handle retry
    // This prevents stack overflow and allows reset button to work
    return;
  }
}

// ---------------------------------------------------------------------------
// Non-blocking WiFi background connection
// ---------------------------------------------------------------------------
static bool          _bgWifiActive    = false;
static unsigned long _bgStartTime     = 0;
static ConfigData    _bgConfig;

// Bắt đầu kết nối WiFi nền - trả về ngay lập tức, không block
void startWiFiBackground(const ConfigData& config) {
  if (_bgWifiActive) return; // Đang chờ rồi, bỏ qua

  Serial.println("[WiFi-BG] Starting background WiFi connection...");
  Serial.printf("[WiFi-BG] SSID: %s\n", config.ssid);

  _bgConfig     = config;
  _bgWifiActive = true;
  _bgStartTime  = millis();

  WiFi.mode(WIFI_AP_STA);
  WiFi.begin(config.ssid, config.password);
  // Cấu hình NTP sẵn để sau khi kết nối xong là tự đồng bộ ngay
  configTime(7 * 3600, 0, "vn.pool.ntp.org", "pool.ntp.org", "time.google.com");
}

// Gọi mỗi vòng loop - kiểm tra kết quả kết nối nền
// Trả về true nếu vừa kết nối thành công trong lần gọi này (chỉ true 1 lần)
bool tickWiFiBackground() {
  if (!_bgWifiActive) return false;

  wl_status_t status = WiFi.status();

  if (status == WL_CONNECTED) {
    _bgWifiActive = false;
    Serial.println("[WiFi-BG] Connected!");
    Serial.print("[WiFi-BG] IP: ");
    Serial.println(WiFi.localIP());
    Serial.printf("[WiFi-BG] Free heap: %u bytes\n", (unsigned)ESP.getFreeHeap());
    return true; // Báo caller biết vừa online để sync NTP/Weather
  }

  // Timeout sau 20 giây - thả ra, lần sau loop sẽ thử lại (giữ nguyên AP)
  if (millis() - _bgStartTime > 20000) {
    _bgWifiActive = false;
    Serial.printf("[WiFi-BG] Timeout (status=%d, free heap: %u) - will retry later\n",
                  (int)status, (unsigned)ESP.getFreeHeap());
    WiFi.disconnect(false, false);
  }

  return false;
}
