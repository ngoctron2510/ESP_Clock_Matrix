#include "config_manager.h"
#include "display.h"
#include "indoor_sensor.h"
#include "lunar_calendar.h"
#include "reset_button.h"
#include "rtc_manager.h"
#include "status_led.h"
#include "vn_font.h"
#include "weather.h"
#include "web_server.h"
#include "wifi_manager.h"
#include <Arduino.h>
#include <WiFi.h>
#include <time.h>

// Configuration data loaded from NVS
ConfigData deviceConfig;

bool isConfigMode = false; // Flag to indicate if in AP config mode

// Lunar calendar variables
int lunarDay = 0;
int lunarMonth = 0;
int lunarYear = 0;
int lastCalculatedDay = -1; // Cache: chỉ tính lại khi sang ngày mới

// Functions moved to display.cpp, wifi_manager.cpp, and weather.cpp

// Lunar calendar implementation moved to lunar_calendar.cpp
// WiFi connection moved to wifi_manager.cpp
// Weather fetching moved to weather.cpp

void setup() {
  Serial.begin(115200);
  Serial.println("\n\n=== ESP32 LED Matrix Clock v2.0 ===");

  // Log su kien WiFi (ket noi / mat ket noi + ly do) de chan doan on dinh WiFi
  WiFi.onEvent([](arduino_event_id_t event, arduino_event_info_t info) {
    if (event == ARDUINO_EVENT_WIFI_STA_CONNECTED) {
      Serial.printf("[WiFi-EVT] STA connected (channel %u)\n",
                    (unsigned)info.wifi_sta_connected.channel);
    } else if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
      Serial.printf("[WiFi-EVT] STA disconnected: reason %u (%s), free heap %u\n",
                    (unsigned)info.wifi_sta_disconnected.reason,
                    WiFi.disconnectReasonName((wifi_err_reason_t)info.wifi_sta_disconnected.reason),
                    (unsigned)ESP.getFreeHeap());
    } else if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
      Serial.printf("[WiFi-EVT] STA got IP, free heap %u\n", (unsigned)ESP.getFreeHeap());
    }
  });

  // 0. Initialize onboard status LED (ON while booting)
  initStatusLed();

  // 1. Load configuration from NVS first (to know panelSize 64x32 vs 128x64)
  loadConfig(deviceConfig);

  // 2. Initialize LED Matrix with configured panel size
  initDisplay(deviceConfig.panelSize);
  Serial.printf("[RAM] Free heap after display init: %u bytes\n", (unsigned)ESP.getFreeHeap());

  // 3. Setup reset button
  setupResetButton();

  // 4. Check if configuration is valid
  if (!deviceConfig.isValid) {
    // No valid configuration - enter AP mode
    Serial.println("\n>>> NO CONFIGURATION FOUND <<<");
    Serial.println(">>> ENTERING AP CONFIGURATION MODE <<<\n");

    isConfigMode = true;
    setStatusLedMode(LED_MODE_CONFIG);

    // Display CONFIG MODE on LED matrix
    dma_display->clearScreen();
    dma_display->setTextSize(1);
    dma_display->setCursor(2, 4);
    dma_display->setTextColor(dma_display->color565(255, 128, 0));
    dma_display->print("CONFIG");
    dma_display->setCursor(2, 14);
    dma_display->print("MODE");
    dma_display->setCursor(2, 24);
    delay(1000);

    // Setup AP and web server
    setupAPMode();
    setupWebServer();
    setupCaptivePortal(); // Enable captive portal DNS redirect

    Serial.println("\nConnect to WiFi: " + getApSsid());
    Serial.println("Then visit: http://192.168.4.1");
    Serial.println("\nWaiting for configuration...\n");
  } else {
    // Valid configuration exists - normal operation
    Serial.println("\n>>> CONFIGURATION LOADED <<<");
    Serial.println(">>> STARTING NORMAL MODE <<<\n");

    isConfigMode = false;
    setStatusLedMode(LED_MODE_WIFI_CONNECTING);

    // Build weather API URL from stored coordinates
    String weatherApiUrl = "https://api.open-meteo.com/v1/forecast?latitude=";
    weatherApiUrl += String(deviceConfig.latitude, 4);
    weatherApiUrl += "&longitude=";
    weatherApiUrl += String(deviceConfig.longitude, 4);
    weatherApiUrl += "&current=temperature_2m,relative_humidity_2m";
    Serial.println("Weather API: " + weatherApiUrl);

    // 1. Khởi động RTC ngay - không phụ thuộc WiFi
    initRTC();

    // 2. Khởi động cảm biến trong nhà
    initIndoorSensor();
    startIndoorSensorTask();

    // 3. Bật WiFi AP + Web Server + DNS song song với kết nối WiFi STA
    setupAPMode();
    setupWebServer();
    setupCaptivePortal();
    Serial.printf("[RAM] Free heap after AP + web server: %u bytes\n", (unsigned)ESP.getFreeHeap());

    // 4. Bắt đầu kết nối WiFi nền (NON-BLOCKING, WIFI_AP_STA)
    //    -> setup() trả về ngay, loop() chạy màn hình chính với giờ từ RTC
    Serial.println("[WiFi] Starting background connection (non-blocking, AP+STA)...");
    startWiFiBackground(deviceConfig);
    Serial.printf("[RAM] Free heap after WiFi STA start: %u bytes\n", (unsigned)ESP.getFreeHeap());

    // 4. Áp dụng độ sáng ban đầu
    Serial.printf("\n>>> Applying Initial Brightness: %d%% <<<\n", deviceConfig.brightness);
    setDisplayBrightness(deviceConfig.brightness);
    Serial.println(">>> Brightness Applied Successfully <<<\n");
  }
}

// Biến dùng chung cho WiFi background trong loop()
static String _weatherApiUrl = "";

// Helper: tính độ sáng thực tế (dùng LDR khi bật autoBrightness, làm mượt để không nháy)
static uint8_t getActiveBrightness() {
  if (!deviceConfig.autoBrightness) {
    return deviceConfig.brightness;
  }
  static float smoothedBright = 80.0f;
  static unsigned long lastLdrUpdate = 0;
  if (millis() - lastLdrUpdate >= 500) {
    int lightPct = getLightLevelPercent(); // 0..100
    float target = (float)map(lightPct, 0, 100, 15, 100);
    smoothedBright = smoothedBright * 0.7f + target * 0.3f;
    lastLdrUpdate = millis();
  }
  return (uint8_t)constrain((int)(smoothedBright + 0.5f), 10, 100);
}

// Helper: chuyển RGB888 (0xRRGGBB) sang RGB565 cho LED Matrix
static inline uint16_t rgb888To565(uint32_t rgb) {
  return dma_display->color565((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
}

// Hiệu ứng 10: Ngẫu nhiên - mỗi thành phần hiển thị (slot) tự chọn một hiệu ứng
// trong 1..9 và đổi sang hiệu ứng khác sau mỗi 8-15 giây.
static const uint8_t EFFECT_RANDOM_ID = 10;
static const uint8_t EFFECT_SLOT_COUNT = 8;
// Slot: 0 Giờ:Phút, 1 Chạy chữ, 2 Thời tiết, 3 Nhiệt độ trong nhà,
//       4 Ngày dương lịch, 5 Âm lịch, 6 Thứ
static uint8_t effectRandomCurrent[EFFECT_SLOT_COUNT] = {0};
static unsigned long effectRandomNextChange[EFFECT_SLOT_COUNT] = {0};

static uint8_t resolveRandomEffect(uint8_t slot) {
  if (slot >= EFFECT_SLOT_COUNT) slot = 0;
  unsigned long now = millis();
  if (effectRandomNextChange[slot] == 0 || (long)(now - effectRandomNextChange[slot]) >= 0) {
    uint8_t eff = (uint8_t)random(1, 10); // 1..9
    if (eff == effectRandomCurrent[slot]) eff = (uint8_t)(eff % 9 + 1);
    effectRandomCurrent[slot] = eff;
    effectRandomNextChange[slot] = now + 8000UL + (unsigned long)random(0, 7000);
  }
  return effectRandomCurrent[slot];
}

// Do sang dong duoi (0..100%) - dung cho hieu ung chuyen doi "mo dan" / "nhap nhay".
// Dong dong ho luon ve voi 100% (gia tri duoc tra ve 100 sau khi ve xong dong duoi).
static uint8_t row2FadePct = 100;

static inline uint16_t applyRow2Fade(uint16_t color) {
  if (row2FadePct >= 100) return color;
  uint16_t r = (color >> 11) & 0x1F;
  uint16_t g = (color >> 5) & 0x3F;
  uint16_t b = color & 0x1F;
  r = (uint16_t)((r * row2FadePct) / 100);
  g = (uint16_t)((g * row2FadePct) / 100);
  b = (uint16_t)((b * row2FadePct) / 100);
  return (uint16_t)((r << 11) | (g << 5) | b);
}

// Helper: 10 hiệu ứng chuyển đổi màu cho từng đối tượng (0..9)
static uint16_t getEffectColorRaw(uint8_t effectId, uint32_t staticRgb888, int16_t xOffset) {
  uint8_t r = (staticRgb888 >> 16) & 0xFF;
  uint8_t g = (staticRgb888 >> 8) & 0xFF;
  uint8_t b = staticRgb888 & 0xFF;
  uint8_t wave = (uint8_t)((sinf((millis() % 2000) * 0.00314159f) * 0.5f + 0.5f) * 175.0f + 80.0f);

  switch (effectId) {
    case 0: // Màu tĩnh
      return dma_display->color565(r, g, b);
    case 1: // Cầu vồng ngang
      return hsvToRgb565(globalHue + (uint8_t)(xOffset * 3), 255, 255);
    case 2: // Cầu vồng đồng bộ
      return hsvToRgb565(globalHue, 255, 255);
    case 3: // Nhịp thở (Breathing)
      return dma_display->color565((r * wave) >> 8, (g * wave) >> 8, (b * wave) >> 8);
    case 4: // Lửa cháy (Fire: đỏ -> cam -> vàng)
      return hsvToRgb565((uint8_t)((sinf((globalHue + xOffset * 4) * 0.05f) * 0.5f + 0.5f) * 42.0f), 255, 255);
    case 5: // Biển xanh (Ocean: xanh dương -> cyan)
      return hsvToRgb565(130 + (uint8_t)((sinf((globalHue + xOffset * 4) * 0.05f) * 0.5f + 0.5f) * 55.0f), 255, 255);
    case 6: // Rừng xanh (Forest: xanh lá -> vàng chanh)
      return hsvToRgb565(75 + (uint8_t)((sinf((globalHue + xOffset * 4) * 0.05f) * 0.5f + 0.5f) * 50.0f), 255, 255);
    case 7: // Hoàng hôn / Neon (tím -> hồng -> cam)
      return hsvToRgb565(200 + (uint8_t)((sinf((globalHue + xOffset * 4) * 0.05f) * 0.5f + 0.5f) * 55.0f), 255, 255);
    case 8: // Băng giá (trắng -> xanh băng)
      return hsvToRgb565(145, 50 + (uint8_t)((sinf((globalHue + xOffset * 4) * 0.05f) * 0.5f + 0.5f) * 180.0f), 255);
    case 9: // Tiệc tùng (nhanh & rực rỡ)
    default:
      return hsvToRgb565((uint8_t)(globalHue * 3 + xOffset * 6), 255, 255);
  }
}

// Helper: 11 hiệu ứng chuyển đổi màu cho từng đối tượng (0..9, 10 = Ngẫu nhiên)
static uint16_t getEffectColor(uint8_t effectId, uint32_t staticRgb888, int16_t xOffset,
                               uint8_t slot = 0) {
  if (effectId == EFFECT_RANDOM_ID) effectId = resolveRandomEffect(slot);
  return applyRow2Fade(getEffectColorRaw(effectId, staticRgb888, xOffset));
}

// Ve chuoi UTF-8 bang font tieng Viet (vn_font), canh giua ngang, day chu vua khit
// dong duoi - giong vi tri cua phan chay chu. Neu chuoi dai hon man hinh thi
// tu ve sat nhau (bo khoang cach 1px giua cac ky tu) de khong bi cat chu.
static void drawVnTextCentered(uint8_t fontIdx, const char *text, int16_t animDx,
                               uint8_t scale, uint8_t effectId, uint32_t color888,
                               uint8_t effectSlot) {
  int16_t visualW = vnFontGetStringWidthAt(fontIdx, text, scale) - scale;
  uint8_t spacing = 1;
  if (visualW > (int16_t)panelWidth) {
    uint16_t chars = 0;
    for (const unsigned char *q = (const unsigned char *)text; *q;) {
      uint8_t off = 1;
      vnFontGetAddr(q, &off);
      q += off;
      chars++;
    }
    spacing = 0;
    if (chars > 0) visualW -= (int16_t)(chars - 1) * scale;
  }
  int16_t curX = (int16_t)(panelWidth - visualW) / 2 + animDx;
  int16_t baseY = (int16_t)panelHeight - (int16_t)vnFontGetFontHeightAt(fontIdx) * scale;
  uint16_t charIdxColor = 0;
  const unsigned char *p = (const unsigned char *)text;
  while (*p) {
    uint8_t off = 1;
    uint8_t idx = vnFontGetAddr(p, &off);
    uint8_t w = vnFontGetCharWidthAt(fontIdx, idx);
    int16_t charPixelW = (int16_t)w * scale;
    if (curX + charPixelW >= 0 && curX < (int16_t)panelWidth) {
      uint16_t col = getEffectColor(effectId, color888, charIdxColor * 6, effectSlot);
      for (int fx = 0; fx < w; fx++) {
        for (int fy = 0; fy < 16; fy++) {
          if (vnFontReadPixelAt(fontIdx, fx, fy, idx)) {
            int16_t px = curX + fx * scale;
            int16_t py = baseY + fy * scale;
            if (px >= 0 && px < (int16_t)panelWidth && py >= 0 && py < (int16_t)panelHeight) {
              if (scale <= 1) dma_display->drawPixel(px, py, col);
              else dma_display->fillRect(px, py, scale, scale, col);
            }
          }
        }
      }
    }
    curX += (int16_t)(w + spacing) * scale;
    charIdxColor++;
    p += off;
  }
}

void loop() {
  // Check reset button and update onboard status LED in all modes
  checkResetButton();
  updateStatusLed();

  // If in config mode, just blink indicator and wait
  if (isConfigMode) {
    static unsigned long lastBlink = 0;
    static bool blinkState = true;
    static unsigned long lastRedraw = 0;
    static int16_t ssidScrollX = 0;
    static bool ssidScrollStarted = false;

    unsigned long now = millis();
    if (now - lastBlink >= 500) {
      blinkState = !blinkState;
      lastBlink = now;
    }

    // Vẽ lại ~30ms/lần để tên AP dài có thể cuộn ngang mượt
    if (now - lastRedraw >= 30) {
      lastRedraw = now;

      // Tên AP: ESP32_Clock_xxxx (16 ký tự = 96px > 64px nên sẽ cuộn ngang)
      String apSsid = getApSsid();
      int16_t ssidW = (int16_t)apSsid.length() * 6; // font 5x7 + 1px khoảng cách
      bool ssidFits = (ssidW <= (int16_t)panelWidth);
      if (ssidFits) {
        ssidScrollX = (int16_t)((int16_t)panelWidth - ssidW) / 2;
      } else {
        if (!ssidScrollStarted) {
          ssidScrollX = (int16_t)panelWidth; // bắt đầu cuộn từ mép phải
          ssidScrollStarted = true;
        }
        ssidScrollX -= 1;
        if (ssidScrollX < -ssidW) ssidScrollX = (int16_t)panelWidth;
      }

      dma_display->clearScreen();
      dma_display->setTextSize(1);

      // Dòng 1: "Conf WiFi:" - cố định, không nháy
      dma_display->setCursor(2, 4);
      dma_display->setTextColor(
          dma_display->color565(255, 128, 0)); // Màu cam cố định
      dma_display->print("Conf WiFi:");

      // Dòng 2: tên AP - nháy nếu vừa màn hình, cuộn ngang (luôn sáng) nếu quá dài
      // (tắt wrap để chữ không bị xuống dòng khi cuộn qua mép phải)
      dma_display->setTextWrap(false);
      dma_display->setCursor(ssidScrollX, 14);
      dma_display->setTextColor(
          (!ssidFits || blinkState) ? dma_display->color565(255, 255, 255)
                                    : dma_display->color565(64, 64, 64));
      dma_display->print(apSsid.c_str());
      dma_display->setTextWrap(true);

      // Dòng 3: Hiển thị IP address với dấu chấm chỉ 1 pixel
      uint16_t ipColor = dma_display->color565(0, 255, 255);
      int currentX = 5;

      // "192"
      dma_display->setCursor(currentX, 24);
      dma_display->setTextColor(ipColor);
      dma_display->print("192");
      currentX += 18; // 3 chữ số * 6 pixels = 18px

      // Dấu chấm (1 pixel)
      dma_display->drawPixel(currentX, 30, ipColor);
      currentX += 2; // 1px cho chấm + 1px khoảng cách

      // "168"
      dma_display->setCursor(currentX, 24);
      dma_display->setTextColor(ipColor);
      dma_display->print("168");
      currentX += 18; // 3 chữ số * 6 pixels = 18px

      // Dấu chấm (1 pixel)
      dma_display->drawPixel(currentX, 30, ipColor);
      currentX += 2;

      // "4"
      dma_display->setCursor(currentX, 24);
      dma_display->setTextColor(ipColor);
      dma_display->print("4");
      currentX += 6; // 1 chữ số * 6 pixels = 6px

      // Dấu chấm (1 pixel)
      dma_display->drawPixel(currentX, 30, ipColor);
      currentX += 2;

      // "1"
      dma_display->setCursor(currentX, 24);
      dma_display->setTextColor(ipColor);
      dma_display->print("1");

      // Swap buffer nguyên tử - loại bỏ tearing
      dma_display->flipDMABuffer();
    }

    handleDNS(); // Process DNS requests for captive portal
    delay(20);
    return;
  }

  // Xử lý DNS cho AP Mode song song
  handleDNS();

  // -----------------------------------------------------------------------
  // WiFi background management
  // -----------------------------------------------------------------------
  static unsigned long lastReconnectAttempt = 0;
  static bool weatherInitialized = false;

  // Nếu WiFi chưa kết nối, thử kết nối nền mỗi 15 giây
  if (WiFi.status() != WL_CONNECTED) {
    unsigned long now = millis();
    if (now - lastReconnectAttempt > 15000) {
      lastReconnectAttempt = now;
      Serial.println("[WiFi] Offline - starting background reconnect...");
      startWiFiBackground(deviceConfig);
    }
  }

  // Kiểm tra nếu kết nối nền vừa thành công
  if (tickWiFiBackground()) {
    Serial.println("[WiFi] Just came online - initializing services...");

    // Xây dựng URL thời tiết (nếu chưa có)
    if (_weatherApiUrl.isEmpty()) {
      _weatherApiUrl = "https://api.open-meteo.com/v1/forecast?latitude=";
      _weatherApiUrl += String(deviceConfig.latitude, 4);
      _weatherApiUrl += "&longitude=";
      _weatherApiUrl += String(deviceConfig.longitude, 4);
      _weatherApiUrl += "&current=temperature_2m,relative_humidity_2m";
    }

    // Khởi động weather task nếu chưa chạy
    if (!weatherInitialized) {
      initWeather(_weatherApiUrl);
      weatherInitialized = true;
    }

    // Sync RTC từ NTP (non-blocking, chỉ thử 1 lần nhanh)
    struct tm ntpTime;
    if (getLocalTime(&ntpTime, 2000)) {
      syncRTCFromNTP(ntpTime);
      Serial.println("[RTC] Synced from NTP");
    } else {
      Serial.println("[NTP] Not ready yet, will sync at next hourly tick");
    }
  }

  // -----------------------------------------------------------------------
  // Get time from NTP or RTC fallback
  // -----------------------------------------------------------------------
  struct tm timeinfo;
  bool hasTime;
  static unsigned long lastRTCSync = 0;
  
  if (WiFi.status() == WL_CONNECTED) {
    // Try to get NTP time with a short timeout to avoid blocking the display loop
    hasTime = getLocalTime(&timeinfo, 100);
    
    if (hasTime) {
      // Tự động cập nhật giờ từ NTP sang RTC theo chu kỳ cài đặt (mặc định 60 phút = 1 giờ)
      if (deviceConfig.ntpSyncMinutes > 0) {
        unsigned long syncIntervalMs = (unsigned long)deviceConfig.ntpSyncMinutes * 60000UL;
        if (millis() - lastRTCSync >= syncIntervalMs) {
          configTime(7 * 3600, 0, "vn.pool.ntp.org", "pool.ntp.org", "time.google.com");
          if (getLocalTime(&timeinfo, 500)) {
            syncRTCFromNTP(timeinfo);
          }
          lastRTCSync = millis();
        }
      }
    } else {
      // WiFi connected but NTP not synced yet - fallback to RTC
      hasTime = getRTCTime(timeinfo);
      static unsigned long lastNtpFailPrint = 0;
      if (hasTime && millis() - lastNtpFailPrint > 10000) {
        Serial.println("NTP failed (WiFi connected), using RTC");
        lastNtpFailPrint = millis();
      }
    }
  } else {
    // WiFi down - use RTC as fallback
    hasTime = getRTCTime(timeinfo);
    if (hasTime) {
      static unsigned long lastOfflinePrint = 0;
      if (millis() - lastOfflinePrint > 10000) {
        Serial.println("Using RTC time (WiFi offline)");
        lastOfflinePrint = millis();
      }
    }
  }

  // Apply sleep mode logic if enabled
  if (deviceConfig.sleepEnabled && hasTime) {
    // Calculate current time in minutes from midnight
    uint16_t currentMinute = timeinfo.tm_hour * 60 + timeinfo.tm_min;
    
    // Debug logging every 10 seconds
    static unsigned long lastDebugPrint = 0;
    bool shouldPrint = (millis() - lastDebugPrint > 10000);
    
    if (shouldPrint) {
      Serial.printf("\n╔════════════════════════════════╗\n");
      Serial.printf("║   SLEEP MODE DEBUG - ACTIVE    ║\n");
      Serial.printf("╚════════════════════════════════╝\n");
      Serial.printf("Current Time: %02d:%02d (%d min from midnight)\n", 
        timeinfo.tm_hour, timeinfo.tm_min, currentMinute);
      Serial.printf("Sleep Period: %02d:%02d → %02d:%02d (%d → %d min)\n",
        deviceConfig.sleepStartMinute / 60, deviceConfig.sleepStartMinute % 60,
        deviceConfig.sleepEndMinute / 60, deviceConfig.sleepEndMinute % 60,
        deviceConfig.sleepStartMinute, deviceConfig.sleepEndMinute);
      Serial.printf("Normal Brightness: %d%%\n", deviceConfig.brightness);
      Serial.printf("Sleep Brightness: %d%%\n", deviceConfig.sleepBrightness);
    }
    
    // Check if we're in sleep period (handles overnight sleep)
    bool inSleepPeriod = false;
    if (deviceConfig.sleepStartMinute <= deviceConfig.sleepEndMinute) {
      // Same day sleep (e.g., 09:00 - 09:30)
      inSleepPeriod = (currentMinute >= deviceConfig.sleepStartMinute && 
                       currentMinute < deviceConfig.sleepEndMinute);
    } else {
      // Overnight sleep (e.g., 22:00 - 07:00)
      inSleepPeriod = (currentMinute >= deviceConfig.sleepStartMinute || 
                       currentMinute < deviceConfig.sleepEndMinute);
    }
    
    if (shouldPrint) {
      Serial.printf("─────────────────────────────────\n");
      Serial.printf("Status: %s\n", inSleepPeriod ? "🌙 IN SLEEP MODE" : "☀️  AWAKE (Normal)");
      Serial.printf("─────────────────────────────────\n");
    }
    
    if (inSleepPeriod) {
      setStatusLedMode(LED_MODE_SLEEP);
      if (deviceConfig.sleepBrightness == 0) {
        // Turn off display completely
        if (shouldPrint) {
          Serial.println("Action: Display OFF (sleep brightness = 0)");
          Serial.println("════════════════════════════════\n");
        }
        dma_display->clearScreen();
        dma_display->flipDMABuffer(); // Swap buffer nguyên tử
        delay(20);
        lastDebugPrint = millis();
        return; // Skip rendering
      } else {
        // Apply sleep brightness
        if (shouldPrint) {
          Serial.printf("Action: Apply Sleep Brightness = %d%%\n", deviceConfig.sleepBrightness);
          Serial.println("════════════════════════════════\n");
        }
        setDisplayBrightness(deviceConfig.sleepBrightness);
      }
    } else {
      // Not in sleep period - use normal brightness
      setStatusLedMode(WiFi.status() == WL_CONNECTED ? LED_MODE_NORMAL : LED_MODE_WIFI_CONNECTING);
      if (shouldPrint) {
        Serial.printf("Action: Apply Normal Brightness = %d%%\n", getActiveBrightness());
        Serial.println("════════════════════════════════\n");
      }
      setDisplayBrightness(getActiveBrightness());
    }
    
    if (shouldPrint) {
      lastDebugPrint = millis();
    }
  } else if (hasTime) {
    // Sleep mode not enabled - still need to apply normal brightness
    static bool printedOnce = false;
    if (!printedOnce) {
      Serial.println("\n⚠️  Sleep Mode: DISABLED in config");
      Serial.println("   Using normal brightness always\n");
      printedOnce = true;
    }
    // Apply normal brightness even when sleep mode is off
    setDisplayBrightness(getActiveBrightness());
    setStatusLedMode(WiFi.status() == WL_CONNECTED ? LED_MODE_NORMAL : LED_MODE_WIFI_CONNECTING);
  } else {
    setStatusLedMode(WiFi.status() == WL_CONNECTED ? LED_MODE_NORMAL : LED_MODE_WIFI_CONNECTING);
  }

  dma_display->clearScreen();

  if (hasTime) {
    uint8_t sc = (deviceConfig.panelSize == 1) ? 2 : 1; // 1 for 64x32, 2 for 128x64
    unsigned long ms = millis() % 1000;
    float progress = ms / 1000.0;
    float offset = (progress < 0.5) ? (progress * 2.0) : ((1.0 - progress) * 2.0);

    if (!deviceConfig.showSeconds) {
      // Giờ:Phút cỡ lớn căn giữa màn hình, hiệu ứng trượt số từ trên xuống khi thay đổi
      int curDigits[4] = {
        timeinfo.tm_hour / 10,
        timeinfo.tm_hour % 10,
        timeinfo.tm_min / 10,
        timeinfo.tm_min % 10
      };
      static int prevDigits[4] = {-1, -1, -1, -1};
      static int oldDigits[4]  = {0, 0, 0, 0};
      static unsigned long digitAnimStart[4] = {0, 0, 0, 0};
      // Tuy chon kich thuoc font Gio:Phut: 19px (o 11x19) hoac 21px (o 13x21)
      const bool isSize19 = (deviceConfig.clockFontSize == 19);
      const uint8_t cellW = isSize19 ? 11 : CLOCK_CELL_W;
      const uint8_t cellH = isSize19 ? 19 : CLOCK_CELL_H;
      const int16_t baseY = isSize19 ? (int16_t)(1 * sc) : 0;
      const int16_t dropDist = (int16_t)(isSize19 ? (20 * sc) : (CLOCK_CELL_H * sc));
      const int16_t digitX19[4] = {(int16_t)(4 * sc), (int16_t)(17 * sc), (int16_t)(36 * sc), (int16_t)(49 * sc)};
      const int16_t digitX21[4] = {(int16_t)(2 * sc), (int16_t)(16 * sc), (int16_t)(35 * sc), (int16_t)(49 * sc)};
      const int16_t *digitX = isSize19 ? digitX19 : digitX21;
      const int16_t colorOff19[4] = {0, 13, 32, 45};
      const int16_t colorOff21[4] = {0, 14, 33, 47};
      const int16_t *colorOff = isSize19 ? colorOff19 : colorOff21;
      const unsigned long DIGIT_ANIM_MS = 350;

      for (int d = 0; d < 4; d++) {
        if (prevDigits[d] < 0) {
          prevDigits[d] = curDigits[d];
          oldDigits[d] = curDigits[d];
        } else if (curDigits[d] != prevDigits[d]) {
          oldDigits[d] = prevDigits[d];
          prevDigits[d] = curDigits[d];
          digitAnimStart[d] = millis();
        }

        uint16_t col = getEffectColor(deviceConfig.effectClock, deviceConfig.colorClock, colorOff[d]);
        unsigned long elapsed = millis() - digitAnimStart[d];
        if (digitAnimStart[d] > 0 && elapsed < DIGIT_ANIM_MS) {
          float p = (float)elapsed / (float)DIGIT_ANIM_MS;
          int16_t shiftY = (int16_t)(p * dropDist);
          drawClockDigit(digitX[d], baseY + shiftY, oldDigits[d], deviceConfig.clockFont, sc, col,
                         deviceConfig.clockVnFont, cellW, cellH);
          drawClockDigit(digitX[d], baseY - dropDist + shiftY, curDigits[d], deviceConfig.clockFont, sc, col,
                         deviceConfig.clockVnFont, cellW, cellH);
        } else {
          drawClockDigit(digitX[d], baseY, curDigits[d], deviceConfig.clockFont, sc, col,
                         deviceConfig.clockVnFont, cellW, cellH);
        }
      }

      // Dau hai cham can giua theo chieu cao chu so (19px hoac 21px)
      int currentTopY = (5 + (int)(offset * 4)) * sc;
      int currentBottomY = ((isSize19 ? 13 : 14) - (int)(offset * 4)) * sc;
      uint16_t colonColor = getEffectColor(deviceConfig.effectClock, deviceConfig.colorClock, 27);
      dma_display->fillRect(31 * sc, currentTopY, 2 * sc, 2 * sc, colonColor);
      dma_display->fillRect(31 * sc, currentBottomY, 2 * sc, 2 * sc, colonColor);
    } else {
      // Chế độ có hiển thị giây: HH:MM + SS
      char hStr[3], mStr[3], sStr[3];
      sprintf(hStr, "%02d", timeinfo.tm_hour);
      sprintf(mStr, "%02d", timeinfo.tm_min);
      sprintf(sStr, "%02d", timeinfo.tm_sec);

      dma_display->setTextSize(2 * sc);
      dma_display->setCursor(1 * sc, 2 * sc);
      dma_display->setTextColor(getEffectColor(deviceConfig.effectClock, deviceConfig.colorClock, 0));
      dma_display->print(hStr);

      int baseX = 25 * sc;
      int currentTopY = (4 + (int)(offset * 5)) * sc;
      int currentBottomY = (12 - (int)(offset * 5)) * sc;
      uint16_t colonColor = getEffectColor(deviceConfig.effectClock, deviceConfig.colorClock, 25);
      dma_display->fillRect(baseX, currentTopY, 2 * sc, 2 * sc, colonColor);
      dma_display->fillRect(baseX, currentBottomY, 2 * sc, 2 * sc, colonColor);

      dma_display->setCursor(29 * sc, 2 * sc);
      dma_display->setTextColor(getEffectColor(deviceConfig.effectClock, deviceConfig.colorClock, 29));
      dma_display->print(mStr);

      dma_display->setTextSize(1 * sc);
      dma_display->setCursor(52 * sc, 9 * sc);
      dma_display->setTextColor(getEffectColor(deviceConfig.effectClock, deviceConfig.colorClock, 52));
      dma_display->print(sStr[0]);
      dma_display->setCursor(58 * sc, 9 * sc);
      dma_display->setTextColor(getEffectColor(deviceConfig.effectClock, deviceConfig.colorClock, 58));
      dma_display->print(sStr[1]);
    }

    // Xóa vùng dòng dưới để cắt gọn phần số đồng hồ đang trượt xuống
    dma_display->fillRect(0, 21 * sc, panelWidth, panelHeight - 21 * sc, 0);

    // Vẽ dòng 2: Luân phiên các chế độ được bật trên Web
    dma_display->setTextSize(1 * sc);

    float tempOutdoor = 0.0;
    int humOutdoor = 0;
    bool showWeather = getWeatherData(tempOutdoor, humOutdoor);
    
    float tempIndoor = 0.0;
    int humIndoor = 0;
    bool showIndoor = getIndoorData(tempIndoor, humIndoor);

    // 0: Thứ, 1: Ngày/Tháng/Năm, 2: Thời tiết ngoài, 3: Nhiệt độ trong nhà, 4: Âm lịch, 5: Chạy chữ
    int activeModes[6];
    int activeCount = 0;
    if (deviceConfig.showWeekday) activeModes[activeCount++] = 0;
    if (deviceConfig.showSolarDate) activeModes[activeCount++] = 1;
    if (deviceConfig.showOutdoorWeather && showWeather) activeModes[activeCount++] = 2;
    if (deviceConfig.showIndoorTemp) activeModes[activeCount++] = 3;
    if (deviceConfig.showLunarDate) activeModes[activeCount++] = 4;
    if (deviceConfig.marqueeEnabled && strlen(deviceConfig.marqueeText) > 0) activeModes[activeCount++] = 5;

    static int currentModeIdx = 0;
    static unsigned long lastModeSwitch = 0;
    static int16_t marqueeX = 64;
    static unsigned long lastMarqueeStep = 0;
    static bool marqueeStarted = false;

    int displayMode = -1;
    if (activeCount > 0) {
      if (currentModeIdx >= activeCount) currentModeIdx = 0;
      displayMode = activeModes[currentModeIdx];

      if (displayMode == 5) {
        if (!marqueeStarted) {
          marqueeX = panelWidth;
          marqueeStarted = true;
          lastMarqueeStep = millis();
        }
        unsigned long stepMs = (unsigned long)(11 - constrain(deviceConfig.marqueeSpeed, 1, 10)) * 8;
        if (millis() - lastMarqueeStep >= stepMs) {
          marqueeX -= sc;
          lastMarqueeStep = millis();
        }
        int16_t textPixelW = vnFontGetStringWidthAt(deviceConfig.marqueeFont, deviceConfig.marqueeText, sc);
        if (marqueeX < -textPixelW) {
          marqueeStarted = false;
          currentModeIdx = (currentModeIdx + 1) % activeCount;
          lastModeSwitch = millis();
        }
      } else {
        marqueeStarted = false;
        if (millis() - lastModeSwitch >= 5000) {
          currentModeIdx = (currentModeIdx + 1) % activeCount;
          lastModeSwitch = millis();
        }
      }
      displayMode = activeModes[currentModeIdx];
    }

    static int prevDisplayMode = -1;
    static unsigned long transStartMs = 0;
    static uint8_t activeTrans = 0; // hiệu ứng chuyển đổi đang dùng (đã giải mã Ngẫu nhiên)
    const unsigned long TRANS_MS = 300;
    const uint8_t ROW2_TRANS_RANDOM = 11;
    if (displayMode != prevDisplayMode) {
      prevDisplayMode = displayMode;
      transStartMs = millis();
      uint8_t cfgTrans = deviceConfig.row2Transition;
      if (cfgTrans == ROW2_TRANS_RANDOM) {
        // Ngẫu nhiên: chọn 1 hiệu ứng 1..10 cho lần chuyển này (khác lần trước)
        static uint8_t lastRandomTrans = 0;
        uint8_t pick;
        do {
          pick = (uint8_t)random(1, ROW2_TRANS_RANDOM);
        } while (pick == lastRandomTrans);
        lastRandomTrans = pick;
        activeTrans = pick;
      } else {
        activeTrans = cfgTrans;
      }
    }

    int16_t animDx = 0;
    int16_t animDy = 0;
    uint8_t row2Wipe = 0; // 0: không quét, 1: mở từ trái sang phải, 2: mở từ giữa ra hai bên
    int16_t row2WipeW = panelWidth;

    if (displayMode != 5 && activeTrans != 0) {
      // Mờ dần / nhấp nháy / quét cần thời gian dài hơn trượt
      unsigned long durMs = TRANS_MS;
      if (activeTrans == 5) {
        durMs = 450;
      } else if (activeTrans == 6) {
        durMs = 448; // 4 pha x 112ms: ẩn - hiện - ẩn - hiện
      } else if (activeTrans == 9 || activeTrans == 10) {
        durMs = 400;
      }
      unsigned long el = millis() - transStartMs;
      if (el < durMs) {
        float t = (float)el / (float)durMs;
        switch (activeTrans) {
          case 1: // Trượt từ dưới lên
            animDy = (int16_t)((1.0f - t) * 10.0f * sc);
            break;
          case 2: // Trượt từ trên xuống (nằm dưới vùng đồng hồ)
            animDy = -(int16_t)((1.0f - t) * 3.0f * sc);
            break;
          case 3: // Trượt từ phải sang trái
            animDx = (int16_t)((1.0f - t) * (panelWidth / 2));
            break;
          case 4: // Trượt từ trái sang phải
            animDx = -(int16_t)((1.0f - t) * (panelWidth / 2));
            break;
          case 5: // Mờ dần (Fade in - ease in-out)
            row2FadePct = (uint8_t)((t * t * (3.0f - 2.0f * t)) * 100.0f);
            break;
          case 6: // Nhấp nháy 2 lần rồi hiện (Blink)
            row2FadePct = (((el / (durMs / 4)) % 2) == 1) ? 100 : 0;
            break;
          case 7: { // Nảy lò xo từ dưới lên (easeOutBounce)
            float u = t;
            float e;
            if (u < 1.0f / 2.75f) {
              e = 7.5625f * u * u;
            } else if (u < 2.0f / 2.75f) {
              u -= 1.5f / 2.75f;
              e = 7.5625f * u * u + 0.75f;
            } else if (u < 2.5f / 2.75f) {
              u -= 2.25f / 2.75f;
              e = 7.5625f * u * u + 0.9375f;
            } else {
              u -= 2.625f / 2.75f;
              e = 7.5625f * u * u + 0.984375f;
            }
            animDy = (int16_t)((1.0f - e) * 14.0f * sc);
            break;
          }
          case 8: { // Trượt chéo từ góc dưới-phải lên
            float e = 1.0f - (1.0f - t) * (1.0f - t);
            animDy = (int16_t)((1.0f - e) * 10.0f * sc);
            animDx = (int16_t)((1.0f - e) * (panelWidth / 2));
            break;
          }
          case 9: // Quét mở dần từ trái sang phải (Wipe)
            row2Wipe = 1;
            row2WipeW = (int16_t)(t * (float)panelWidth);
            break;
          case 10: // Quét mở dần từ giữa ra hai bên
            row2Wipe = 2;
            row2WipeW = (int16_t)(t * (float)panelWidth);
            break;
        }
      }
    }

    int16_t row2Y = 23 * sc + animDy;

    if (displayMode == 5) {
      // Mode 5: Chạy chữ tiếng Việt UTF-8 từ phải qua trái (IOT47_VN_font)
      const unsigned char *p = (const unsigned char *)deviceConfig.marqueeText;
      uint8_t mFont = deviceConfig.marqueeFont;
      int16_t curX = marqueeX;
      int16_t vnBaseY = (int16_t)panelHeight - (int16_t)vnFontGetFontHeightAt(mFont) * sc; // đáy chữ vừa khít dòng dưới
      uint16_t charIdxColor = 0;
      while (*p) {
        uint8_t off = 1;
        uint8_t idx = vnFontGetAddr(p, &off);
        uint8_t w = vnFontGetCharWidthAt(mFont, idx);
        int16_t charPixelW = (int16_t)w * sc;
        if (curX + charPixelW >= 0 && curX < (int16_t)panelWidth) {
          uint16_t col = getEffectColor(deviceConfig.effectMarquee, deviceConfig.colorMarquee, charIdxColor * 6, 1);
          for (int fx = 0; fx < w; fx++) {
            for (int fy = 0; fy < 16; fy++) {
              if (vnFontReadPixelAt(mFont, fx, fy, idx)) {
                int16_t px = curX + fx * sc;
                int16_t py = vnBaseY + fy * sc;
                if (px >= 0 && px < (int16_t)panelWidth && py >= 0 && py < (int16_t)panelHeight) {
                  if (sc <= 1) dma_display->drawPixel(px, py, col);
                  else dma_display->fillRect(px, py, sc, sc, col);
                }
              }
            }
          }
        }
        curX += (int16_t)(w + 1) * sc;
        charIdxColor++;
        p += off;
      }
    } else if (displayMode == 2) {
      int tempInt = (int)tempOutdoor;
      int tempDec = (int)((tempOutdoor - tempInt) * 10);

      char tempIntStr[5], tempDecStr[2], humStr[8];
      sprintf(tempIntStr, "%d", tempInt);
      sprintf(tempDecStr, "%d", tempDec);
      sprintf(humStr, "%d%%", humOutdoor);

      int currentX = 1 * sc + animDx;
      drawOutdoorIcon(currentX + 1 * sc, row2Y + 1 * sc,
                      getEffectColor(deviceConfig.effectOutdoorWeather, deviceConfig.colorOutdoorWeather, 1, 2), sc);
      currentX += 11 * sc;

      for (int i = 0; i < strlen(tempIntStr); i++) {
        dma_display->setCursor(currentX, row2Y);
        dma_display->setTextColor(
            getEffectColor(deviceConfig.effectOutdoorWeather, deviceConfig.colorOutdoorWeather, currentX / sc, 2));
        dma_display->print(tempIntStr[i]);
        currentX += 6 * sc;
      }

      dma_display->fillRect(currentX, row2Y + 6 * sc, sc, sc,
                            getEffectColor(deviceConfig.effectOutdoorWeather, deviceConfig.colorOutdoorWeather, currentX / sc, 2));
      currentX += 2 * sc;

      dma_display->setCursor(currentX, row2Y);
      dma_display->setTextColor(
          getEffectColor(deviceConfig.effectOutdoorWeather, deviceConfig.colorOutdoorWeather, currentX / sc, 2));
      dma_display->print(tempDecStr);
      currentX += strlen(tempDecStr) * 6 * sc;

      dma_display->drawCircle(currentX + 1 * sc, row2Y + 1 * sc, 1 * sc,
                              getEffectColor(deviceConfig.effectOutdoorWeather, deviceConfig.colorOutdoorWeather, currentX / sc, 2));
      currentX += 3 * sc;

      dma_display->setCursor(currentX, row2Y);
      dma_display->setTextColor(
          getEffectColor(deviceConfig.effectOutdoorWeather, deviceConfig.colorOutdoorWeather, currentX / sc, 2));
      dma_display->print("C");
      currentX += 10 * sc;

      for (int i = 0; i < strlen(humStr); i++) {
        dma_display->setCursor(currentX, row2Y);
        dma_display->setTextColor(
            getEffectColor(deviceConfig.effectOutdoorWeather, deviceConfig.colorOutdoorWeather, currentX / sc, 2));
        dma_display->print(humStr[i]);
        currentX += 6 * sc;
      }
    } else if (displayMode == 3) {
      if (showIndoor) {
        int tempInt = (int)tempIndoor;
        int tempDec = abs((int)((tempIndoor - tempInt) * 10));

        char tempIntStr[5], tempDecStr[2], humStr[8];
        sprintf(tempIntStr, "%d", tempInt);
        sprintf(tempDecStr, "%d", tempDec);
        if (humIndoor >= 0) {
          sprintf(humStr, "%d%%", humIndoor);
        } else {
          humStr[0] = '\0';
        }

        // Canh giữa cả cụm: icon(7) + 2 + phần nguyên + 2 (dấu chấm) + phần thập phân
        // + 3 (ký hiệu °) + 8 ("C" + 2 khe) + độ ẩm (mỗi ký tự 6px)
        bool hasHum = (humIndoor >= 0 && humStr[0] != '\0');
        int16_t blockW = 9 * sc + (int16_t)strlen(tempIntStr) * 6 * sc + 2 * sc + 6 * sc +
                         3 * sc + 8 * sc + (hasHum ? (int16_t)strlen(humStr) * 6 * sc : 0);
        int16_t tailGap = hasHum ? sc : 3 * sc; // khoảng trống thừa sau ký tự cuối
        int16_t startX = (int16_t)(panelWidth - (blockW - tailGap)) / 2;
        if (startX < 0) startX = 0;
        int currentX = startX + animDx;

        drawIndoorIcon(currentX, row2Y,
                       getEffectColor(deviceConfig.effectIndoorTemp, deviceConfig.colorIndoorTemp, 1, 3), sc);
        currentX += 9 * sc;

        for (int i = 0; i < strlen(tempIntStr); i++) {
          dma_display->setCursor(currentX, row2Y);
          dma_display->setTextColor(
              getEffectColor(deviceConfig.effectIndoorTemp, deviceConfig.colorIndoorTemp, currentX / sc, 3));
          dma_display->print(tempIntStr[i]);
          currentX += 6 * sc;
        }

        dma_display->fillRect(currentX, row2Y + 6 * sc, sc, sc,
                              getEffectColor(deviceConfig.effectIndoorTemp, deviceConfig.colorIndoorTemp, currentX / sc, 3));
        currentX += 2 * sc;

        dma_display->setCursor(currentX, row2Y);
        dma_display->setTextColor(
            getEffectColor(deviceConfig.effectIndoorTemp, deviceConfig.colorIndoorTemp, currentX / sc, 3));
        dma_display->print(tempDecStr);
        currentX += strlen(tempDecStr) * 6 * sc;

        dma_display->drawCircle(currentX + 1 * sc, row2Y + 1 * sc, 1 * sc,
                                getEffectColor(deviceConfig.effectIndoorTemp, deviceConfig.colorIndoorTemp, currentX / sc, 3));
        currentX += 3 * sc;

        dma_display->setCursor(currentX, row2Y);
        dma_display->setTextColor(
            getEffectColor(deviceConfig.effectIndoorTemp, deviceConfig.colorIndoorTemp, currentX / sc, 3));
        dma_display->print("C");
        currentX += 8 * sc;

        if (humIndoor >= 0) {
          for (int i = 0; i < strlen(humStr); i++) {
            dma_display->setCursor(currentX, row2Y);
            dma_display->setTextColor(
                getEffectColor(deviceConfig.effectIndoorTemp, deviceConfig.colorIndoorTemp, currentX / sc, 3));
            dma_display->print(humStr[i]);
            currentX += 6 * sc;
          }
        }
      } else {
        const char *msg = "No Sensor";
        int16_t msgW = (int16_t)strlen(msg) * 6 * sc - sc;
        int16_t msgX = (int16_t)(panelWidth - msgW) / 2 + animDx;
        if (msgX < 0) msgX = 0;
        dma_display->setCursor(msgX, row2Y);
        dma_display->setTextColor(
            getEffectColor(deviceConfig.effectIndoorTemp, deviceConfig.colorIndoorTemp, msgX / sc, 3));
        dma_display->print(msg);
      }
    } else if (displayMode == 4) {
      if (lastCalculatedDay != timeinfo.tm_mday) {
        solarToLunar(timeinfo.tm_year + 1900, timeinfo.tm_mon + 1,
                     timeinfo.tm_mday, lunarDay, lunarMonth, lunarYear);
        lastCalculatedDay = timeinfo.tm_mday;
      }

      // Âm lịch: dùng cùng font tiếng Việt với phần chạy chữ
      // lunarFormat = 1: dạng gọn "ÂL: ngày/tháng", 0: đầy đủ "Âm lịch: ngày/tháng"
      char lunarStr[32];
      snprintf(lunarStr, sizeof(lunarStr),
               deviceConfig.lunarFormat == 1 ? "ÂL: %02d/%02d" : "Âm lịch: %02d/%02d",
               lunarDay, lunarMonth);
      drawVnTextCentered(deviceConfig.marqueeFont, lunarStr, animDx, sc,
                         deviceConfig.effectLunarDate, deviceConfig.colorLunarDate, 5);
    } else if (displayMode == 1) {
      char dateStr[16];
      sprintf(dateStr, "%02d/%02d/%04d", timeinfo.tm_mday, timeinfo.tm_mon + 1,
              timeinfo.tm_year + 1900);
      int currentX = 2 * sc + animDx;
      for (int i = 0; i < strlen(dateStr); i++) {
        dma_display->setCursor(currentX, row2Y);
        dma_display->setTextColor(
            getEffectColor(deviceConfig.effectSolarDate, deviceConfig.colorSolarDate, currentX / sc, 4));
        dma_display->print(dateStr[i]);
        currentX += 6 * sc;
      }
    } else if (displayMode == 0) {
      // Thứ trong tuần: dùng cùng font tiếng Việt với phần chạy chữ cho đồng bộ
      static const char *WEEKDAY_NAMES[7] = {
          "Chủ nhật", "Thứ 2", "Thứ 3", "Thứ 4", "Thứ 5", "Thứ 6", "Thứ 7"};
      const char *wdayStr = WEEKDAY_NAMES[timeinfo.tm_wday % 7];
      drawVnTextCentered(deviceConfig.marqueeFont, wdayStr, animDx, sc,
                         deviceConfig.effectWeekday, deviceConfig.colorWeekday, 6);
    }

    // Hiệu ứng quét mở: che phần dòng dưới chưa lộ ra
    if (row2Wipe == 1) {
      if (row2WipeW < panelWidth) {
        dma_display->fillRect(row2WipeW, 21 * sc, panelWidth - row2WipeW,
                              panelHeight - 21 * sc, 0);
      }
    } else if (row2Wipe == 2) {
      int16_t half = row2WipeW / 2;
      int16_t cx = panelWidth / 2;
      if (half < cx) {
        dma_display->fillRect(0, 21 * sc, cx - half, panelHeight - 21 * sc, 0);
        dma_display->fillRect(cx + half, 21 * sc, panelWidth - (cx + half),
                              panelHeight - 21 * sc, 0);
      }
    }

    // Trả độ sáng về bình thường cho dòng đồng hồ ở frame kế tiếp
    row2FadePct = 100;
  } else {
    // Chưa có giờ từ RTC hoặc NTP - hiển thị thông báo chờ đồng bộ
    dma_display->setTextSize(1);
    dma_display->setCursor(2, 6);
    dma_display->setTextColor(dma_display->color565(255, 165, 0));
    dma_display->print(WiFi.status() == WL_CONNECTED ? "WiFi OK" : "WiFi...");
    dma_display->setCursor(2, 18);
    dma_display->setTextColor(dma_display->color565(0, 255, 255));
    dma_display->print("Sync Time");
    delay(20);
  }

  // Weather updates now handled by background task - no blocking calls here!

  // Swap buffer nguyên tử sau khi vẽ xong toàn bộ frame -> loại bỏ tearing/nháy
  dma_display->flipDMABuffer();

  // Tăng hue theo thời gian thực để phục vụ các hiệu ứng động
  static unsigned long lastHueUpdate = 0;
  if (millis() - lastHueUpdate >= 50) { // Tăng hue mỗi 50ms
    globalHue += 1;
    lastHueUpdate = millis();
  }

  delay(20); // ~50 FPS thay vì 10 FPS cũ
}