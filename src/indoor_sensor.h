#ifndef INDOOR_SENSOR_H
#define INDOOR_SENSOR_H

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

// Global variables
extern SemaphoreHandle_t indoorMutex;
extern TaskHandle_t indoorTaskHandle;

// Initialize NTC temperature sensor and LDR light sensor
void initIndoorSensor();

// Start background task for indoor sensor reading
void startIndoorSensorTask();

// Get indoor temperature and humidity (thread-safe)
// Note: NTC has no humidity sensor, so hum is set to -1
bool getIndoorData(float& temp, int& hum);

// Get ambient light level from LDR (0-100%, thread-safe)
int getLightLevelPercent();

// Background task for indoor sensor updates
void indoorSensorTask(void* parameter);

// Check if indoor sensor is ready
bool isIndoorSensorReady();

// Cleanup indoor sensor resources
void cleanupIndoorSensor();

#endif
