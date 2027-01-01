#include "rtc_manager.h"
#include "pins.h"
#include <Arduino.h>
#include <Wire.h>

// RX8025SA / RX8025AC register addresses (upper nibble = register index)
#define RX8025_REG_SEC   0x00
#define RX8025_REG_MIN   0x01
#define RX8025_REG_HOUR  0x02
#define RX8025_REG_WDAY  0x03
#define RX8025_REG_MDAY  0x04
#define RX8025_REG_MONTH 0x05
#define RX8025_REG_YEAR  0x06
#define RX8025_REG_CTRL1 0x0E
#define RX8025_REG_CTRL2 0x0F

static bool rtcReady = false;

static uint8_t decToBcd(uint8_t val) {
  return ((val / 10) << 4) | (val % 10);
}

static uint8_t bcdToDec(uint8_t val) {
  return ((val >> 4) * 10) + (val & 0x0F);
}

static bool rx8025WriteReg(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(RX8025_ADDR);
  Wire.write((uint8_t)(reg << 4));
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

static bool rx8025ReadRegs(uint8_t startReg, uint8_t *buf, size_t len) {
  Wire.beginTransmission(RX8025_ADDR);
  Wire.write((uint8_t)(startReg << 4));
  if (Wire.endTransmission(false) != 0) {
    return false;
  }
  size_t readCount = Wire.requestFrom((uint8_t)RX8025_ADDR, (uint8_t)len);
  if (readCount != len) {
    return false;
  }
  for (size_t i = 0; i < len; i++) {
    buf[i] = Wire.read();
  }
  return true;
}

// Initialize RX8025 (R8025) I2C RTC module
void initRTC() {
  Serial.printf("Initializing RX8025 RTC on SDA=%d, SCL=%d...\n", RTC_SDA_PIN, RTC_SCL_PIN);
  Wire.begin(RTC_SDA_PIN, RTC_SCL_PIN);

  Wire.beginTransmission(RX8025_ADDR);
  if (Wire.endTransmission() != 0) {
    Serial.println("RX8025 RTC not found at I2C 0x32! Check SDA/SCL pins.");
    rtcReady = false;
    return;
  }

  rtcReady = true;

  // Read Control 1 (0x0E) & Control 2 (0x0F)
  uint8_t ctrl[2] = {0, 0};
  if (rx8025ReadRegs(RX8025_REG_CTRL1, ctrl, 2)) {
    // Ensure 24-hour mode (bit 5 = 0x20 in CTRL1)
    if ((ctrl[0] & 0x20) == 0) {
      rx8025WriteReg(RX8025_REG_CTRL1, ctrl[0] | 0x20);
    }
    // Clear PON (Power-On Reset, bit 4 = 0x10) / VDET if set
    if (ctrl[1] & 0x10) {
      Serial.println("RX8025 power-on flag detected, clearing...");
      rx8025WriteReg(RX8025_REG_CTRL2, ctrl[1] & ~0x30);
    }
  }

  struct tm now;
  if (getRTCTime(now)) {
    Serial.printf("RX8025 RTC initialized. Current time: %04d-%02d-%02d %02d:%02d:%02d\n",
                  now.tm_year + 1900, now.tm_mon + 1, now.tm_mday,
                  now.tm_hour, now.tm_min, now.tm_sec);
  } else {
    Serial.println("RX8025 RTC time is invalid (needs NTP sync).");
  }
}

// Sync RTC time from NTP
void syncRTCFromNTP(const struct tm& timeinfo) {
  if (!rtcReady) return;

  uint8_t year2d = (uint8_t)((timeinfo.tm_year + 1900) % 100);

  Wire.beginTransmission(RX8025_ADDR);
  Wire.write((uint8_t)(RX8025_REG_SEC << 4));
  Wire.write(decToBcd((uint8_t)timeinfo.tm_sec) & 0x7F);
  Wire.write(decToBcd((uint8_t)timeinfo.tm_min) & 0x7F);
  Wire.write(decToBcd((uint8_t)timeinfo.tm_hour) & 0x3F);
  Wire.write((uint8_t)(timeinfo.tm_wday & 0x07));
  Wire.write(decToBcd((uint8_t)timeinfo.tm_mday) & 0x3F);
  Wire.write(decToBcd((uint8_t)(timeinfo.tm_mon + 1)) & 0x1F);
  Wire.write(decToBcd(year2d));
  if (Wire.endTransmission() == 0) {
    Serial.printf("RX8025 synced from NTP: %04d-%02d-%02d %02d:%02d:%02d\n",
                  timeinfo.tm_year + 1900, timeinfo.tm_mon + 1, timeinfo.tm_mday,
                  timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);
  } else {
    Serial.println("Failed to write time to RX8025!");
  }
}

// Get time from RTC (fallback when WiFi is down)
bool getRTCTime(struct tm& timeinfo) {
  if (!rtcReady) return false;

  uint8_t buf[7];
  if (!rx8025ReadRegs(RX8025_REG_SEC, buf, 7)) {
    Serial.println("Failed to read RX8025 registers!");
    return false;
  }

  uint8_t sec   = bcdToDec(buf[0] & 0x7F);
  uint8_t min   = bcdToDec(buf[1] & 0x7F);
  uint8_t hour  = bcdToDec(buf[2] & 0x3F);
  uint8_t wday  = buf[3] & 0x07;
  uint8_t mday  = bcdToDec(buf[4] & 0x3F);
  uint8_t month = bcdToDec(buf[5] & 0x1F);
  uint8_t year  = bcdToDec(buf[6]);

  if (sec > 59 || min > 59 || hour > 23 || mday < 1 || mday > 31 || month < 1 || month > 12) {
    Serial.println("RX8025 DateTime is not valid!");
    return false;
  }

  timeinfo.tm_year = (2000 + year) - 1900;
  timeinfo.tm_mon = month - 1;
  timeinfo.tm_mday = mday;
  timeinfo.tm_hour = hour;
  timeinfo.tm_min = min;
  timeinfo.tm_sec = sec;
  timeinfo.tm_wday = wday;
  timeinfo.tm_yday = -1;
  timeinfo.tm_isdst = 0;

  return true;
}

// Check if RTC is valid and running
bool isRTCValid() {
  if (!rtcReady) return false;
  struct tm dummy;
  return getRTCTime(dummy);
}
