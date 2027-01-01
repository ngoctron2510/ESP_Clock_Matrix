#include "weather.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

// Global variables
float temperature = 0.0;
int humidity = 0;
bool hasWeatherData = false;
SemaphoreHandle_t weatherMutex = NULL;
TaskHandle_t weatherTaskHandle = NULL;

// Private variables
static String weatherApiUrl = "";
static unsigned long lastWeatherUpdate = 0;
static const unsigned long weatherUpdateInterval = 600000; // 10 minutes in milliseconds

// Lay du lieu thoi tiet: thu HTTP (khong TLS) truoc vi rat nhe RAM, khong lam mat
// ket noi WiFi khi heap thap; neu HTTP bi chan/loi thi thu lai bang HTTPS (TLS).
static int fetchWeatherPayload(String &payload) {
  String plainUrl = weatherApiUrl;
  plainUrl.replace("https://", "http://");

  // 1) HTTP
  {
    WiFiClient client;
    HTTPClient http;
    http.setTimeout(8000);
    if (http.begin(client, plainUrl.c_str())) {
      int code = http.GET();
      if (code == 200) {
        payload = http.getString();
      } else {
        Serial.printf("[Weather Task] HTTP failed (%d: %s)\n", code,
                      http.errorToString(code).c_str());
      }
      http.end();
      if (code == 200) return code;
    } else {
      Serial.println("[Weather Task] HTTP begin() failed");
    }
  }

  // 2) HTTPS (du phong) - mbedTLS can ~50KB RAM, chi thu khi heap con du
  //    (panel 128x64 chi con ~100KB heap: thieu RAM se lam rot ket noi WiFi)
  const uint32_t minFreeHeapForTls = 120 * 1024;
  if (ESP.getFreeHeap() < minFreeHeapForTls) {
    Serial.printf("[Weather Task] Skip HTTPS fallback: free heap %u < %u\n",
                  (unsigned)ESP.getFreeHeap(), (unsigned)minFreeHeapForTls);
    return HTTPC_ERROR_CONNECTION_REFUSED;
  }

  {
    Serial.printf("[Weather Task] Trying HTTPS... (free heap: %u bytes)\n",
                  (unsigned)ESP.getFreeHeap());
    WiFiClientSecure client;
    client.setInsecure(); // Skip certificate validation
    client.setHandshakeTimeout(10);
    HTTPClient http;
    http.setTimeout(12000);
    if (http.begin(client, weatherApiUrl.c_str())) {
      int code = http.GET();
      if (code == 200) {
        payload = http.getString();
      } else {
        Serial.printf("[Weather Task] HTTPS failed (%d: %s)\n", code,
                      http.errorToString(code).c_str());
      }
      http.end();
      return code;
    }
    Serial.println("[Weather Task] HTTPS begin() failed");
  }
  return HTTPC_ERROR_CONNECTION_REFUSED;
}

// Fetch weather data from Open-Meteo API (thread-safe). Tra ve true neu cap nhat duoc.
static bool fetchWeatherData() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi not connected, skipping weather update");
    return false;
  }

  if (weatherApiUrl.length() == 0) {
    Serial.println("Weather API URL not configured");
    return false;
  }

  Serial.println("[Weather Task] Fetching weather data...");
  String payload;
  int httpCode = fetchWeatherPayload(payload);

  if (httpCode == 200) {
    Serial.println("[Weather Task] API Response received");

    // Parse JSON
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, payload);

    if (!error) {
      // Lock mutex before updating shared variables
      if (weatherMutex != NULL && xSemaphoreTake(weatherMutex, portMAX_DELAY) == pdTRUE) {
        temperature = doc["current"]["temperature_2m"];
        humidity = doc["current"]["relative_humidity_2m"];
        hasWeatherData = true;
        xSemaphoreGive(weatherMutex);
        Serial.printf("[Weather Task] Updated: %.1f°C, %d%%\n", temperature,
                      humidity);
      }
      lastWeatherUpdate = millis();
      return true;
    } else {
      Serial.print("[Weather Task] JSON parse error: ");
      Serial.println(error.c_str());
    }
  } else {
    Serial.printf("[Weather Task] Weather fetch failed, error: %d\n", httpCode);
  }

  lastWeatherUpdate = millis();
  return false;
}

// FreeRTOS task for background weather updates
void weatherUpdateTask(void *parameter) {
  Serial.println("[Weather Task] Started on Core " + String(xPortGetCoreID()));

  // Initial fetch after 2 seconds (faster startup)
  vTaskDelay(2000 / portTICK_PERIOD_MS);

  // Cap nhat dinh ky 10 phut; neu loi (vd WiFi vua ket noi, DNS chua san sang)
  // thi thu lai sau 30 giay de khong phai cho ca 10 phut
  while (true) {
    bool ok = fetchWeatherData();
    unsigned long waitMs = ok ? weatherUpdateInterval : 30000UL;
    vTaskDelay(waitMs / portTICK_PERIOD_MS);
  }
}

// Initialize weather system with API URL
void initWeather(const String& apiUrl) {
  weatherApiUrl = apiUrl;

  // Create mutex for thread-safe weather data access
  weatherMutex = xSemaphoreCreateMutex();
  if (weatherMutex == NULL) {
    Serial.println("Failed to create weather mutex!");
    return;
  }

  // Create weather update task on Core 0 (main loop runs on Core 1)
  if (WiFi.status() == WL_CONNECTED) {
    xTaskCreatePinnedToCore(weatherUpdateTask, // Task function
                            "WeatherTask",     // Task name
                            10240,             // Stack size (bytes)
                            NULL,              // Task parameter
                            1,                 // Priority (lower than default)
                            &weatherTaskHandle, // Task handle
                            0                   // Core 0
    );
    Serial.println("Weather task created successfully");
  }
}

// Get current weather data (thread-safe)
bool getWeatherData(float& temp, int& hum) {
  if (weatherMutex == NULL) {
    return false;
  }
  if (xSemaphoreTake(weatherMutex, 10 / portTICK_PERIOD_MS) == pdTRUE) {
    bool hasData = hasWeatherData;
    temp = temperature;
    hum = humidity;
    xSemaphoreGive(weatherMutex);
    return hasData;
  }
  return false;
}

// Cleanup weather resources
void cleanupWeather() {
  if (weatherTaskHandle != NULL) {
    vTaskDelete(weatherTaskHandle);
    weatherTaskHandle = NULL;
  }
  
  if (weatherMutex != NULL) {
    vSemaphoreDelete(weatherMutex);
    weatherMutex = NULL;
  }
}
