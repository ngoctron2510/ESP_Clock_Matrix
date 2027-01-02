#include "web_server.h"
#include "vn_font.h"
#include <ArduinoJson.h>
#include <DNSServer.h>
#include <SPIFFS.h>
#include <Update.h>
#include <WiFi.h>
#include <esp_mac.h>

AsyncWebServer *server = nullptr;
DNSServer dnsServer;

// Global variables for async WiFi scan
volatile bool scanInProgress = false;
volatile bool scanComplete = false;
int scanResultCount = 0;
SemaphoreHandle_t scanMutex = NULL;

// Ten WiFi AP: "ESP32_Clock_xxxx" voi xxxx = 4 ky tu hex cuoi cua dia chi MAC
// (2 byte cuoi: byte 4 va byte 5) de nhieu bo khong bi trung ten AP.
String getApSsid() {
  uint8_t mac[6] = {0, 0, 0, 0, 0, 0};
  if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) {
    // Du phong: doc truc tiep tu eFuse (mac[0] la byte thap nhat cua uint64)
    uint64_t efuseMac = ESP.getEfuseMac();
    for (int i = 0; i < 6; i++) {
      mac[i] = (uint8_t)(efuseMac >> (8 * i));
    }
  }
  char suffix[5];
  snprintf(suffix, sizeof(suffix), "%02X%02X", mac[4], mac[5]);
  return String("ESP32_Clock_") + suffix;
}

void setupAPMode() {
  Serial.println("=== Setting up Access Point ===");

  // Configure AP+STA mode so AP stays active alongside WiFi STA
  WiFi.mode(WIFI_AP_STA);

  // Configure static IP for AP
  IPAddress local_IP(192, 168, 4, 1);
  IPAddress gateway(192, 168, 4, 1);
  IPAddress subnet(255, 255, 255, 0);

  // Set AP configuration
  WiFi.softAPConfig(local_IP, gateway, subnet);

  // Start AP with better compatibility settings
  // Parameters: SSID, password, channel, hidden, max_connection
  String apSsid = getApSsid();
  const char *apPassword = "88888888";
  bool result = WiFi.softAP(apSsid.c_str(), // SSID: ESP32_Clock_xxxx
                            apPassword,     // WPA2 password
                            1,              // Channel 1 (most compatible)
                            false,          // Not hidden
                            4               // Max 4 connections
  );

  if (result) {
    IPAddress IP = WiFi.softAPIP();
    Serial.print("AP IP address: ");
    Serial.println(IP);
    Serial.println("SSID: " + apSsid);
    Serial.println("Password: configured");
    Serial.println("Channel: 1");
    Serial.println("Gateway: " + gateway.toString());
    Serial.println("Subnet: " + subnet.toString());
    Serial.printf("Connected clients: %d\n", WiFi.softAPgetStationNum());
    Serial.println("==============================");
  } else {
    Serial.println("ERROR: Failed to start AP!");
  }
}

void setupCaptivePortal() {
  // Start DNS server for captive portal
  // Redirect all DNS requests to ESP32's IP (192.168.4.1)
  const byte DNS_PORT = 53;
  dnsServer.start(DNS_PORT, "*", WiFi.softAPIP());
  Serial.println("DNS Server started for Captive Portal");
  Serial.println("All DNS requests will redirect to: " +
                 WiFi.softAPIP().toString());
}

void handleDNS() {
  // Process DNS requests (call this in loop when in AP mode)
  dnsServer.processNextRequest();
}

// ---------------------------------------------------------------------------
// OTA: cập nhật firmware qua WiFi từ giao diện web (POST /api/ota)
// - Client gửi nguyên file .bin (Content-Type: application/octet-stream)
// - Dữ liệu được ghi trực tiếp vào vùng app còn trống
//   (esp_ota_get_next_update_partition) nên firmware đang chạy không bị ảnh hưởng
// - Sau khi ghi xong, thiết bị tự khởi động lại và chạy firmware mới
// ---------------------------------------------------------------------------
static bool otaStarted = false;
static bool otaFailed = false;
static size_t otaExpected = 0;
static size_t otaReceived = 0;
static uint32_t otaLastPercent = 0;
static String otaFailMsg;

// Nhận từng khối dữ liệu firmware và ghi vào flash
static void otaHandleBody(AsyncWebServerRequest *request, uint8_t *data, size_t len,
                          size_t index, size_t total) {
  (void)request;
  if (index == 0) {
    otaStarted = false;
    otaFailed = false;
    otaFailMsg = "";
    otaExpected = total;
    otaReceived = 0;
    otaLastPercent = 0;
    Serial.printf("\n[OTA] Bắt đầu nhận firmware: %u bytes\n", (unsigned)total);

    // Nếu lần nạp trước bị ngắt giữa chừng (mất WiFi) thì hủy phiên cũ để giải phóng Update
    if (Update.isRunning()) {
      Serial.println("[OTA] Hủy phiên nạp dở dang trước đó");
      Update.abort();
    }

    if (total == 0) {
      otaFailed = true;
      otaFailMsg = "Thiếu Content-Length của file firmware";
      return;
    }
    if (!Update.begin(total, U_FLASH)) {
      otaFailed = true;
      otaFailMsg = String("Không thể ghi vào vùng OTA: ") + Update.errorString();
      Serial.printf("[OTA] Update.begin lỗi: %s\n", Update.errorString());
      return;
    }
    otaStarted = true;
  }

  if (!otaStarted || otaFailed) return;

  if (Update.write(data, len) != len) {
    otaFailed = true;
    otaFailMsg = String("Ghi flash thất bại: ") + Update.errorString();
    Serial.printf("[OTA] Update.write lỗi: %s\n", Update.errorString());
    Update.abort();
    otaStarted = false;
    return;
  }
  otaReceived += len;

  // Log tiến độ mỗi 10%
  uint32_t percent = (uint32_t)((otaReceived * 100ULL) / otaExpected);
  if (percent >= otaLastPercent + 10) {
    otaLastPercent = percent - (percent % 10);
    Serial.printf("[OTA] Đã nhận %u%% (%u/%u KB)\n", (unsigned)percent,
                  (unsigned)(otaReceived / 1024), (unsigned)(otaExpected / 1024));
  }
}

// Kết thúc: kiểm tra firmware và trả kết quả JSON (gọi sau khi nhận đủ body)
static void otaHandleDone(AsyncWebServerRequest *request) {
  bool ok = false;
  String msg;

  if (otaFailed) {
    msg = otaFailMsg;
  } else if (!otaStarted || otaReceived == 0) {
    msg = "Không nhận được dữ liệu firmware";
  } else if (otaReceived != otaExpected) {
    msg = "Kích thước không khớp (" + String((unsigned long)otaReceived) + "/" +
          String((unsigned long)otaExpected) + " bytes)";
  } else if (Update.end(true) && !Update.hasError()) {
    ok = true;
    msg = "Cập nhật firmware thành công";
  } else {
    msg = String("Firmware không hợp lệ: ") + Update.errorString();
  }

  Serial.printf("[OTA] %s (%s, %u/%u bytes)\n", ok ? "THÀNH CÔNG" : "THẤT BẠI",
                msg.c_str(), (unsigned)otaReceived, (unsigned)otaExpected);

  JsonDocument doc;
  doc["status"] = ok ? "ok" : "error";
  doc["message"] = msg;
  doc["received"] = otaReceived;
  doc["total"] = otaExpected;
  String body;
  serializeJson(doc, body);

  AsyncWebServerResponse *response =
      request->beginResponse(ok ? 200 : 500, "application/json", body);
  response->addHeader("Access-Control-Allow-Origin", "*");
  response->addHeader("Connection", "close");
  request->send(response);

  if (ok) {
    Serial.println("[OTA] Khởi động lại thiết bị để chạy firmware mới...");
    delay(1500); // chờ response được gửi về trình duyệt
    ESP.restart();
  } else if (otaStarted) {
    Update.abort();
  }
}

void setupWebServer() {
  // Initialize scan mutex for thread-safe WiFi scan state
  if (scanMutex == NULL) {
    scanMutex = xSemaphoreCreateMutex();
    if (scanMutex == NULL) {
      Serial.println("ERROR: Failed to create scan mutex!");
    } else {
      Serial.println("✓ Scan mutex created");
    }
  }
  
  // Initialize SPIFFS
  Serial.println("Initializing SPIFFS...");
  if (!SPIFFS.begin(true)) {
    Serial.println("ERROR: Failed to mount SPIFFS");
    return;
  }
  Serial.println("SPIFFS mounted successfully!");

  // List files in SPIFFS for debugging
  Serial.println("Files in SPIFFS:");
  File root = SPIFFS.open("/");
  File file = root.openNextFile();
  while (file) {
    Serial.print("  - ");
    Serial.print(file.name());
    Serial.print(" (");
    Serial.print(file.size());
    Serial.println(" bytes)");
    file = root.openNextFile();
  }

  // Check if index.html exists
  if (SPIFFS.exists("/index.html")) {
    Serial.println("✓ /index.html found in SPIFFS");
  } else {
    Serial.println("✗ /index.html NOT FOUND in SPIFFS!");
    Serial.println("Please run: pio run --target uploadfs");
  }

  // Create web server instance
  server = new AsyncWebServer(80);

  // Stream index.html from SPIFFS (shared by "/", "/index.html" and by the
  // not-found fallback below so LAN access never ends in a 404 page)
  auto serveIndexPage = [](AsyncWebServerRequest *request) {
    if (!SPIFFS.exists("/index.html")) {
      Serial.println("ERROR: /index.html not found in SPIFFS");
      String errorHtml =
          "<!DOCTYPE html><html lang='vi'><head><meta charset='UTF-8'>"
          "<meta name='viewport' content='width=device-width,initial-scale=1.0'>"
          "<title>Lỗi - ESP32 Clock</title></head><body>"
          "<h2>Chưa upload file index.html lên SPIFFS</h2>"
          "<p>Vui lòng chạy: Upload Filesystem Image</p></body></html>";
      request->send(200, "text/html; charset=UTF-8", errorHtml);
      return;
    }

    AsyncWebServerResponse *response =
        request->beginResponse(SPIFFS, "/index.html", "text/html; charset=UTF-8");
    response->addHeader("Cache-Control", "no-cache");
    request->send(response);
  };

  // Serve the configuration page at root (stream directly from SPIFFS to save RAM)
  server->on("/", HTTP_GET, [serveIndexPage](AsyncWebServerRequest *request) {
    Serial.printf("HTTP GET / (host: %s) - Serving index.html\n",
                  request->host().c_str());
    serveIndexPage(request);
  });

  // Mot so trinh duyet / bookmark yeu cau truc tiep /index.html
  server->on("/index.html", HTTP_GET, [serveIndexPage](AsyncWebServerRequest *request) {
    Serial.printf("HTTP GET /index.html (host: %s) - Serving index.html\n",
                  request->host().c_str());
    serveIndexPage(request);
  });

  // Captive portal detection endpoints
  // These endpoints help mobile devices detect the captive portal
  server->on("/generate_204", HTTP_GET, [](AsyncWebServerRequest *request) {
    // Android captive portal detection
    request->redirect("/");
  });

  server->on("/hotspot-detect.html", HTTP_GET,
             [](AsyncWebServerRequest *request) {
               // iOS captive portal detection
               request->redirect("/");
             });

  server->on("/connecttest.txt", HTTP_GET, [](AsyncWebServerRequest *request) {
    // Windows captive portal detection
    request->redirect("/");
  });

  // FreeRTOS task to perform WiFi scan in background
  auto scanTask = [](void *parameter) {
    Serial.println("\n[Scan Task] Started on core " + String(xPortGetCoreID()));
    Serial.printf("[Scan Task] Free Heap: %d bytes\n", ESP.getFreeHeap());
    
    // Delete any old scan results
    WiFi.scanDelete();
    
    Serial.println("[Scan Task] Starting WiFi scan...");
    int n = WiFi.scanNetworks(false, true); // Blocking is OK in separate task
    
    Serial.printf("[Scan Task] Scan completed! Found %d networks\n", n);
    Serial.printf("[Scan Task] Free Heap after scan: %d bytes\n", ESP.getFreeHeap());
    
    // Update global state
    if (xSemaphoreTake(scanMutex, portMAX_DELAY)) {
      scanResultCount = n;
      scanComplete = true;
      scanInProgress = false;
      xSemaphoreGive(scanMutex);
    }
    
    Serial.println("[Scan Task] Task completed, deleting self");
    vTaskDelete(NULL); // Delete this task
  };

  // API endpoint to START WiFi scan (non-blocking)
  server->on("/api/wifi/start", HTTP_GET, [](AsyncWebServerRequest *request) {
    Serial.println("\n========================================");
    Serial.println("API /api/wifi/start - Start Scan Request");
    Serial.println("========================================");
    
    bool alreadyScanning = false;
    if (xSemaphoreTake(scanMutex, 100 / portTICK_PERIOD_MS)) {
      alreadyScanning = scanInProgress;
      if (!scanInProgress) {
        scanInProgress = true;
        scanComplete = false;
        scanResultCount = 0;
      }
      xSemaphoreGive(scanMutex);
    }
    
    if (alreadyScanning) {
      Serial.println("WARNING: Scan already in progress");
      request->send(200, "application/json", 
        "{\"status\":\"already_scanning\",\"message\":\"Scan in progress\"}");
      return;
    }
    
    // Create scan task on Core 0
    Serial.println("Creating WiFi scan task...");
    TaskHandle_t scanTaskHandle;
    BaseType_t result = xTaskCreatePinnedToCore(
      [](void *param) {
        Serial.println("\n[Scan Task] Started on core " + String(xPortGetCoreID()));
        Serial.printf("[Scan Task] Free Heap: %d bytes\n", ESP.getFreeHeap());
        
        WiFi.scanDelete();
        
        Serial.println("[Scan Task] Starting WiFi.scanNetworks()...");
        int n = WiFi.scanNetworks(false, true); // Blocking is OK in separate task
        
        Serial.printf("[Scan Task] Scan completed! Found %d networks\n", n);
        Serial.printf("[Scan Task] Free Heap after scan: %d bytes\n", ESP.getFreeHeap());
        
        if (xSemaphoreTake(scanMutex, portMAX_DELAY)) {
          scanResultCount = n;
          scanComplete = true;
          scanInProgress = false;
          xSemaphoreGive(scanMutex);
        }
        
        Serial.println("[Scan Task] Deleting task");
        vTaskDelete(NULL);
      },
      "WiFiScanTask",
      8192,  // Stack size
      NULL,
      1,     // Priority
      &scanTaskHandle,
      0      // Core 0
    );
    
    if (result == pdPASS) {
      Serial.println("✓ Scan task created successfully");
      request->send(200, "application/json", 
        "{\"status\":\"started\",\"message\":\"Scan started\"}");
    } else {
      Serial.println("✗ Failed to create scan task!");
      if (xSemaphoreTake(scanMutex, portMAX_DELAY)) {
        scanInProgress = false;
        xSemaphoreGive(scanMutex);
      }
      request->send(500, "application/json", 
        "{\"status\":\"error\",\"message\":\"Failed to start scan\"}");
    }
    
    Serial.println("========================================\n");
  });

  // API endpoint to GET WiFi scan results (non-blocking)
  server->on("/api/wifi/results", HTTP_GET, [](AsyncWebServerRequest *request) {
    Serial.println("\n========================================");
    Serial.println("API /api/wifi/results - Get Results");
    Serial.println("========================================");
    
    bool isScanning = false;
    bool isComplete = false;
    int resultCount = 0;
    
    if (xSemaphoreTake(scanMutex, 100 / portTICK_PERIOD_MS)) {
      isScanning = scanInProgress;
      isComplete = scanComplete;
      resultCount = scanResultCount;
      xSemaphoreGive(scanMutex);
    }
    
    if (isScanning) {
      Serial.println("Status: Still scanning...");
      request->send(200, "application/json", 
        "{\"status\":\"scanning\",\"message\":\"Scan in progress\"}");
      return;
    }
    
    if (!isComplete) {
      Serial.println("Status: No scan initiated");
      request->send(200, "application/json", 
        "{\"status\":\"not_started\",\"message\":\"No scan initiated\"}");
      return;
    }
    
    // Scan complete, build response
    Serial.printf("Status: Scan complete, %d networks found\n", resultCount);
    
    JsonDocument doc;
    doc["status"] = "complete";
    JsonArray networks = doc["networks"].to<JsonArray>();
    
    for (int i = 0; i < resultCount && i < 20; i++) { // Limit to 20 networks
      JsonObject network = networks.add<JsonObject>();
      String ssid = WiFi.SSID(i);
      int32_t rssi = WiFi.RSSI(i);
      String encryption = (WiFi.encryptionType(i) == WIFI_AUTH_OPEN) ? "OPEN" : "ENCRYPTED";
      
      network["ssid"] = ssid;
      network["rssi"] = rssi;
      network["encryption"] = encryption;
      
      Serial.printf("  [%d] %s (%d dBm) %s\n", i, ssid.c_str(), rssi, encryption.c_str());
    }
    
    String response;
    serializeJson(doc, response);
    
    Serial.printf("Sending response (%d bytes)\n", response.length());
    
    AsyncWebServerResponse *resp =
        request->beginResponse(200, "application/json", response);
    resp->addHeader("Access-Control-Allow-Origin", "*");
    request->send(resp);
    
    // Reset scan state
    if (xSemaphoreTake(scanMutex, portMAX_DELAY)) {
      scanComplete = false;
      xSemaphoreGive(scanMutex);
    }
    
    Serial.println("========================================\n");
  });

  // API endpoint to GET current configuration & WiFi status
  server->on("/api/config", HTTP_GET, [](AsyncWebServerRequest *request) {
    ConfigData currentConfig;
    loadConfig(currentConfig);

    JsonDocument doc;
    doc["ssid"] = currentConfig.ssid;
    doc["hasPassword"] = strlen(currentConfig.password) > 0;
    doc["latitude"] = currentConfig.latitude;
    doc["longitude"] = currentConfig.longitude;
    doc["panelSize"] = currentConfig.panelSize;
    doc["brightness"] = currentConfig.brightness;
    doc["autoBrightness"] = currentConfig.autoBrightness;
    doc["showSeconds"] = currentConfig.showSeconds;
    doc["clockFont"] = currentConfig.clockFont;
    doc["clockVnFont"] = currentConfig.clockVnFont;
    doc["clockFontSize"] = currentConfig.clockFontSize;
    doc["row2Transition"] = currentConfig.row2Transition;
    doc["ntpSyncMinutes"] = currentConfig.ntpSyncMinutes;
    doc["rainbowEffect"] = currentConfig.rainbowEffect;
    doc["showWeekday"] = currentConfig.showWeekday;
    doc["showSolarDate"] = currentConfig.showSolarDate;
    doc["showOutdoorWeather"] = currentConfig.showOutdoorWeather;
    doc["showIndoorTemp"] = currentConfig.showIndoorTemp;
    doc["showLunarDate"] = currentConfig.showLunarDate;
    doc["lunarFormat"] = currentConfig.lunarFormat;
    doc["marqueeEnabled"] = currentConfig.marqueeEnabled;
    doc["marqueeText"] = currentConfig.marqueeText;
    doc["marqueeSpeed"] = currentConfig.marqueeSpeed;
    doc["marqueeFont"] = currentConfig.marqueeFont;

    // Danh sach font tieng Viet (vn_font) de giao dien dung dropdown
    JsonArray vnFonts = doc["vnFonts"].to<JsonArray>();
    JsonArray vnFontHeights = doc["vnFontHeights"].to<JsonArray>();
    JsonArray vnFontDigitHeights = doc["vnFontDigitHeights"].to<JsonArray>();
    for (uint8_t i = 0; i < vnFontGetFontCount(); i++) {
      vnFonts.add(vnFontGetFontName(i));
      vnFontHeights.add(vnFontGetFontHeightAt(i));
      uint8_t digitH = 0;
      for (uint8_t d = 0; d < 10; d++) {
        uint8_t h = vnFontGetCharHeightAt(i, (uint8_t)('0' + d));
        if (h > digitH) digitH = h;
      }
      vnFontDigitHeights.add(digitH);
    }
    doc["colorClock"] = currentConfig.colorClock;
    doc["colorWeekday"] = currentConfig.colorWeekday;
    doc["colorSolarDate"] = currentConfig.colorSolarDate;
    doc["colorOutdoorWeather"] = currentConfig.colorOutdoorWeather;
    doc["colorIndoorTemp"] = currentConfig.colorIndoorTemp;
    doc["colorLunarDate"] = currentConfig.colorLunarDate;
    doc["colorMarquee"] = currentConfig.colorMarquee;
    doc["effectClock"] = currentConfig.effectClock;
    doc["effectWeekday"] = currentConfig.effectWeekday;
    doc["effectSolarDate"] = currentConfig.effectSolarDate;
    doc["effectOutdoorWeather"] = currentConfig.effectOutdoorWeather;
    doc["effectIndoorTemp"] = currentConfig.effectIndoorTemp;
    doc["effectLunarDate"] = currentConfig.effectLunarDate;
    doc["effectMarquee"] = currentConfig.effectMarquee;
    doc["sleepEnabled"] = currentConfig.sleepEnabled;
    doc["sleepStartMinute"] = currentConfig.sleepStartMinute;
    doc["sleepEndMinute"] = currentConfig.sleepEndMinute;
    doc["sleepBrightness"] = currentConfig.sleepBrightness;

    bool wifiConnected = (WiFi.status() == WL_CONNECTED);
    doc["wifiConnected"] = wifiConnected;
    doc["wifiIp"] = wifiConnected ? WiFi.localIP().toString() : "";
    doc["wifiRssi"] = wifiConnected ? WiFi.RSSI() : 0;

    String response;
    serializeJson(doc, response);
    AsyncWebServerResponse *resp =
        request->beginResponse(200, "application/json", response);
    resp->addHeader("Access-Control-Allow-Origin", "*");
    resp->addHeader("Cache-Control", "no-cache");
    request->send(resp);
  });

  // API endpoint to save configuration
  server->on("/api/save", HTTP_OPTIONS, [](AsyncWebServerRequest *request) {
    // Handle preflight CORS request
    AsyncWebServerResponse *response = request->beginResponse(200);
    response->addHeader("Access-Control-Allow-Origin", "*");
    response->addHeader("Access-Control-Allow-Methods", "POST, OPTIONS");
    response->addHeader("Access-Control-Allow-Headers", "Content-Type");
    request->send(response);
  });

  server->on(
      "/api/save", HTTP_POST, [](AsyncWebServerRequest *request) {}, NULL,
      [](AsyncWebServerRequest *request, uint8_t *data, size_t len,
         size_t index, size_t total) {
        Serial.printf("\n╔═══════════════════════════════════════╗\n");
        Serial.printf("║  API /api/save - CONFIG RECEIVED     ║\n");
        Serial.printf("╚═══════════════════════════════════════╝\n");
        Serial.printf("Payload size: %d bytes\n", len);

        // Parse JSON payload
        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, data, len);

        if (error) {
          Serial.print("❌ JSON parse error: ");
          Serial.println(error.c_str());
          Serial.println("═══════════════════════════════════════\n");

          AsyncWebServerResponse *response = request->beginResponse(
              400, "application/json",
              "{\"status\":\"error\",\"message\":\"Invalid JSON\"}");
          response->addHeader("Access-Control-Allow-Origin", "*");
          request->send(response);
          return;
        }

        Serial.println("✅ JSON parsed successfully");
        Serial.println("───────────────────────────────────────");

        // Extract configuration data
        ConfigData newConfig;

        if (doc.containsKey("ssid")) {
          String ssid = doc["ssid"].as<String>();
          ssid.toCharArray(newConfig.ssid, sizeof(newConfig.ssid));
          Serial.printf("📶 SSID: %s\n", newConfig.ssid);
        } else {
          newConfig.ssid[0] = '\0';
        }

        if (doc.containsKey("password")) {
          String password = doc["password"].as<String>();
          if (password.length() == 0) {
            // Preserve existing password if user kept the same SSID and left password blank
            ConfigData oldConfig;
            loadConfig(oldConfig);
            if (strcmp(oldConfig.ssid, newConfig.ssid) == 0) {
              strlcpy(newConfig.password, oldConfig.password, sizeof(newConfig.password));
            } else {
              newConfig.password[0] = '\0';
            }
          } else {
            password.toCharArray(newConfig.password, sizeof(newConfig.password));
          }
          Serial.println("🔑 Password: ***");
        } else {
          newConfig.password[0] = '\0';
        }

        newConfig.latitude = doc["latitude"] | 0.0;
        newConfig.longitude = doc["longitude"] | 0.0;
        Serial.printf("📍 Coordinates: %.4f, %.4f\n", newConfig.latitude,
                      newConfig.longitude);

        Serial.println("───────────────────────────────────────");

        // Extract brightness & display settings
        newConfig.panelSize = doc["panelSize"] | 0;
        newConfig.brightness = doc["brightness"] | 100; // Default: 100%
        newConfig.autoBrightness = doc["autoBrightness"] | false; // Default: false
        newConfig.showSeconds = doc["showSeconds"] | false; // Default: false
        newConfig.clockFont = sanitizeClockFontStyle(doc["clockFont"] | 0);
        newConfig.clockVnFont = doc["clockVnFont"] | (int)defaultClockVnFontIndex();
        if (newConfig.clockVnFont >= vnFontGetFontCount() ||
            vnFontGetFontHeightAt(newConfig.clockVnFont) < VN_FONT_CLOCK_MIN_HEIGHT) {
          newConfig.clockVnFont = defaultClockVnFontIndex();
        }
        newConfig.clockFontSize = sanitizeClockFontSize(doc["clockFontSize"] | 21);
        newConfig.row2Transition = doc["row2Transition"] | 1;
        newConfig.ntpSyncMinutes = doc["ntpSyncMinutes"] | 60;
        newConfig.rainbowEffect = doc["rainbowEffect"] | false; // Default: false
        newConfig.showWeekday = doc["showWeekday"] | true;
        newConfig.showSolarDate = doc["showSolarDate"] | true;
        newConfig.showOutdoorWeather = doc["showOutdoorWeather"] | true;
        newConfig.showIndoorTemp = doc["showIndoorTemp"] | true;
        newConfig.showLunarDate = doc["showLunarDate"] | true;
        newConfig.lunarFormat = doc["lunarFormat"] | 0;
        newConfig.marqueeEnabled = doc["marqueeEnabled"] | false;
        String marqTxt = doc["marqueeText"] | "";
        marqTxt.toCharArray(newConfig.marqueeText, sizeof(newConfig.marqueeText));
        newConfig.marqueeSpeed = doc["marqueeSpeed"] | 5;
        newConfig.marqueeFont = sanitizeMarqueeFont(doc["marqueeFont"] | (int)defaultVnFontIndex());
        Serial.printf("Clock font: %d (VN font: %s, size: %dpx)\n", newConfig.clockFont,
                      vnFontGetFontName(newConfig.clockVnFont), newConfig.clockFontSize);
        Serial.printf("Marquee font: %s\n", vnFontGetFontName(newConfig.marqueeFont));
        newConfig.colorClock = doc["colorClock"] | 0x00FFFF;
        newConfig.colorWeekday = doc["colorWeekday"] | 0xFFFF00;
        newConfig.colorSolarDate = doc["colorSolarDate"] | 0x00FF80;
        newConfig.colorOutdoorWeather = doc["colorOutdoorWeather"] | 0x00FFFF;
        newConfig.colorIndoorTemp = doc["colorIndoorTemp"] | 0xFF8000;
        newConfig.colorLunarDate = doc["colorLunarDate"] | 0xFFC800;
        newConfig.colorMarquee = doc["colorMarquee"] | 0xFF00FF;
        newConfig.effectClock = doc["effectClock"] | 0;
        newConfig.effectWeekday = doc["effectWeekday"] | 0;
        newConfig.effectSolarDate = doc["effectSolarDate"] | 0;
        newConfig.effectOutdoorWeather = doc["effectOutdoorWeather"] | 0;
        newConfig.effectIndoorTemp = doc["effectIndoorTemp"] | 0;
        newConfig.effectLunarDate = doc["effectLunarDate"] | 0;
        newConfig.effectMarquee = doc["effectMarquee"] | 1;
        Serial.printf("💡 Brightness: %d%%\n", newConfig.brightness);
        Serial.printf("⏱️ Show Seconds: %s\n", newConfig.showSeconds ? "YES" : "NO");

        Serial.println("───────────────────────────────────────");

        // Extract sleep mode settings
        newConfig.sleepEnabled = doc["sleepEnabled"] | false; // Default: disabled
        newConfig.sleepStartMinute = doc["sleepStartMinute"] | 1320; // Default: 22:00
        newConfig.sleepEndMinute = doc["sleepEndMinute"] | 420; // Default: 07:00
        newConfig.sleepBrightness = doc["sleepBrightness"] | 0; // Default: 0 (off)
        
        Serial.printf("🌙 Sleep Mode: %s\n", newConfig.sleepEnabled ? "ENABLED" : "DISABLED");
        if (newConfig.sleepEnabled) {
          Serial.printf("   Start: %02d:%02d (%d min)\n",
                        newConfig.sleepStartMinute / 60, newConfig.sleepStartMinute % 60,
                        newConfig.sleepStartMinute);
          Serial.printf("   End: %02d:%02d (%d min)\n",
                        newConfig.sleepEndMinute / 60, newConfig.sleepEndMinute % 60,
                        newConfig.sleepEndMinute);
          Serial.printf("   Sleep Brightness: %d%%\n", newConfig.sleepBrightness);
        }
        Serial.println("───────────────────────────────────────");

        // Validate and save
        if (!isConfigValid(newConfig)) {
          Serial.println("❌ Invalid configuration received");
          Serial.println("═══════════════════════════════════════\n");

          AsyncWebServerResponse *response = request->beginResponse(
              400, "application/json",
              "{\"status\":\"error\",\"message\":\"Invalid configuration\"}");
          response->addHeader("Access-Control-Allow-Origin", "*");
          request->send(response);
          return;
        }

        Serial.println("✅ Configuration validated");
        Serial.println("💾 Saving to NVS...");

        if (saveConfig(newConfig)) {
          Serial.println("✅ Configuration saved to NVS!");
          Serial.println("═══════════════════════════════════════");
          Serial.println("🔄 Restarting ESP32 in 2 seconds...\n");

          AsyncWebServerResponse *response = request->beginResponse(
              200, "application/json",
              "{\"status\":\"success\",\"message\":\"Configuration saved\"}");
          response->addHeader("Access-Control-Allow-Origin", "*");
          response->addHeader("Connection", "close");
          request->send(response);

          // Restart ESP32 after 2 seconds
          delay(2000);
          ESP.restart();
        } else {
          Serial.println("❌ Failed to save configuration");
          Serial.println("═══════════════════════════════════════\n");
          request->send(
              500, "application/json",
              "{\"status\":\"error\",\"message\":\"Failed to save\"}");
        }
      });

  // API cập nhật firmware qua WiFi (OTA): POST file .bin dạng binary
  server->on("/api/ota", HTTP_POST, otaHandleDone, NULL, otaHandleBody);

  // Fallback for requests that match no handler.
  // Khi truy cap qua IP mang LAN, mot so client (proxy, captive portal, bookmark)
  // gui duong dan khong phai "/" (vd "/index.html" hoac URL tuyet doi
  // "http://192.168.x.x/") -> truoc day bi tra ve 404. Nay moi duong dan khong
  // phai API deu duoc tra ve giao dien web.
  server->onNotFound([serveIndexPage](AsyncWebServerRequest *request) {
    String url = request->url();
    Serial.printf("HTTP %s %s (host: %s) -> fallback\n", request->methodToString(),
                  url.c_str(), request->host().c_str());

    if (request->method() == HTTP_OPTIONS) {
      AsyncWebServerResponse *response = request->beginResponse(204);
      response->addHeader("Access-Control-Allow-Origin", "*");
      response->addHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
      response->addHeader("Access-Control-Allow-Headers", "Content-Type");
      request->send(response);
      return;
    }

    if (url.startsWith("/api/")) {
      AsyncWebServerResponse *response = request->beginResponse(
          404, "application/json",
          "{\"status\":\"error\",\"message\":\"Unknown API\"}");
      response->addHeader("Access-Control-Allow-Origin", "*");
      request->send(response);
      return;
    }

    // File tinh khac (favicon.ico, anh, ...) -> 404 that su
    int lastSlash = url.lastIndexOf('/');
    if (lastSlash >= 0 && url.indexOf('.', lastSlash + 1) >= 0) {
      request->send(404, "text/plain", "Not Found");
      return;
    }

    if (request->method() == HTTP_GET) {
      serveIndexPage(request);
      return;
    }
    request->send(404, "text/plain", "Not Found");
  });

  // Start the server
  server->begin();
  Serial.println("Web server started on port 80");
}

void stopWebServer() {
  if (server) {
    server->end();
    delete server;
    server = nullptr;
    Serial.println("Web server stopped");
  }
}
