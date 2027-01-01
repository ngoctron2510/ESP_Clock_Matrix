#include "indoor_sensor.h"
#include "pins.h"
#include <Arduino.h>
#include <math.h>

// Cache variables (thread-safe with mutex)
static float cachedTemp = 0.0f;
static int cachedHum = -1; // -1 indicates no humidity sensor (NTC only)
static int cachedLightPercent = 100;
static bool sensorReady = false;
static bool hasValidData = false;

// FreeRTOS task handle and mutex
SemaphoreHandle_t indoorMutex = NULL;
TaskHandle_t indoorTaskHandle = NULL;

// Read interval
static const unsigned long READ_INTERVAL = 5000; // Read every 5 seconds
static const int ADC_SAMPLES = 16;

// Read averaged millivolts from ADC pin
static float readAveragedMillivolts(uint8_t pin) {
  uint32_t sumMv = 0;
  for (int i = 0; i < ADC_SAMPLES; i++) {
    sumMv += analogReadMilliVolts(pin);
    vTaskDelay(2 / portTICK_PERIOD_MS);
  }
  return (float)sumMv / (float)ADC_SAMPLES;
}

// Compute temperature (°C) from NTC voltage divider
static bool readNTCTemperature(float& outTemp) {
  float vOutMv = 0.0f;
  // Use direct analogReadMilliVolts if called before RTOS scheduler or inside task
  if (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) {
    vOutMv = readAveragedMillivolts(NTC_PIN);
  } else {
    uint32_t sumMv = 0;
    for (int i = 0; i < ADC_SAMPLES; i++) {
      sumMv += analogReadMilliVolts(NTC_PIN);
      delay(2);
    }
    vOutMv = (float)sumMv / (float)ADC_SAMPLES;
  }

  const float vccMv = 3300.0f;
  if (vOutMv <= 50.0f || vOutMv >= (vccMv - 50.0f)) {
    return false; // Open or shorted NTC
  }

  float rNtc;
  if (NTC_PULLUP_TO_3V3) {
    // 3.3V -> R_series -> ADC -> NTC -> GND
    rNtc = NTC_SERIES_RESISTOR * (vOutMv / (vccMv - vOutMv));
  } else {
    // 3.3V -> NTC -> ADC -> R_series -> GND
    rNtc = NTC_SERIES_RESISTOR * ((vccMv - vOutMv) / vOutMv);
  }

  float steinhart = logf(rNtc / NTC_NOMINAL_RESIST) / NTC_BETA_COEFFICIENT;
  steinhart += 1.0f / (NTC_NOMINAL_TEMP + 273.15f);
  float tempC = (1.0f / steinhart) - 273.15f;

  if (tempC < -30.0f || tempC > 85.0f || isnan(tempC)) {
    return false;
  }

  outTemp = tempC;
  return true;
}

// Compute ambient light percentage (0-100%) from LDR
static int readLDRPercent() {
  int raw = analogRead(LDR_PIN);
  int pct = map(raw, 0, 4095, 0, 100);
  if (LDR_INVERT) pct = 100 - pct;
  return constrain(pct, 0, 100);
}

// Initialize NTC temperature sensor and LDR light sensor
void initIndoorSensor() {
  Serial.printf("Initializing NTC (GPIO%d) & LDR (GPIO%d) sensors...\n", NTC_PIN, LDR_PIN);
  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

  pinMode(NTC_PIN, INPUT);
  pinMode(LDR_PIN, INPUT);

  float initialTemp = 0.0f;
  if (readNTCTemperature(initialTemp)) {
    cachedTemp = initialTemp;
    cachedHum = -1;
    hasValidData = true;
    Serial.printf("Initial NTC reading: %.1f°C\n", cachedTemp);
  } else {
    Serial.println("NTC reading out of range! Check NTC_PIN or wiring.");
  }

  cachedLightPercent = readLDRPercent();
  Serial.printf("Initial LDR reading: %d%%\n", cachedLightPercent);

  sensorReady = true;
}

// Background task for indoor sensor updates
void indoorSensorTask(void* parameter) {
  Serial.println("[Indoor Task] Started on Core " + String(xPortGetCoreID()));

  vTaskDelay(1000 / portTICK_PERIOD_MS);

  while (true) {
    if (sensorReady) {
      float tempC = 0.0f;
      bool ok = readNTCTemperature(tempC);
      int lightPct = readLDRPercent();

      if (xSemaphoreTake(indoorMutex, portMAX_DELAY) == pdTRUE) {
        if (ok) {
          cachedTemp = tempC;
          cachedHum = -1;
          hasValidData = true;
        }
        cachedLightPercent = lightPct;
        xSemaphoreGive(indoorMutex);
      }

      if (ok) {
        Serial.printf("[Indoor Task] NTC: %.1f°C | LDR: %d%%\n", tempC, lightPct);
      }
    }

    vTaskDelay(READ_INTERVAL / portTICK_PERIOD_MS);
  }
}

// Start background task for indoor sensor reading
void startIndoorSensorTask() {
  if (!sensorReady) {
    Serial.println("Indoor sensor not ready, skipping task creation");
    return;
  }

  indoorMutex = xSemaphoreCreateMutex();
  if (indoorMutex == NULL) {
    Serial.println("Failed to create indoor sensor mutex!");
    return;
  }

  BaseType_t result = xTaskCreatePinnedToCore(
    indoorSensorTask,
    "IndoorTask",
    4096,
    NULL,
    1,
    &indoorTaskHandle,
    0
  );

  if (result == pdPASS) {
    Serial.println("Indoor sensor task created successfully");
  } else {
    Serial.println("Failed to create indoor sensor task!");
    vSemaphoreDelete(indoorMutex);
    indoorMutex = NULL;
  }
}

// Get indoor temperature and humidity (thread-safe)
bool getIndoorData(float& temp, int& hum) {
  if (!sensorReady || !hasValidData || indoorMutex == NULL) {
    return false;
  }

  if (xSemaphoreTake(indoorMutex, 10 / portTICK_PERIOD_MS) == pdTRUE) {
    temp = cachedTemp;
    hum = cachedHum;
    xSemaphoreGive(indoorMutex);
    return true;
  }

  return false;
}

// Get ambient light level from LDR (0-100%)
int getLightLevelPercent() {
  int val = 100;
  if (indoorMutex != NULL && xSemaphoreTake(indoorMutex, 10 / portTICK_PERIOD_MS) == pdTRUE) {
    val = cachedLightPercent;
    xSemaphoreGive(indoorMutex);
  }
  return val;
}

// Check if indoor sensor is ready
bool isIndoorSensorReady() {
  return sensorReady && hasValidData;
}

// Cleanup indoor sensor resources
void cleanupIndoorSensor() {
  if (indoorTaskHandle != NULL) {
    vTaskDelete(indoorTaskHandle);
    indoorTaskHandle = NULL;
  }

  if (indoorMutex != NULL) {
    vSemaphoreDelete(indoorMutex);
    indoorMutex = NULL;
  }
}
