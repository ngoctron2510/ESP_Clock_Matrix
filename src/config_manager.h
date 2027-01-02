#ifndef CONFIG_MANAGER_H
#define CONFIG_MANAGER_H

#include <Arduino.h>

// Configuration data structure
struct ConfigData {
  char ssid[64];
  char password[64];
  float latitude;
  float longitude;
  bool isValid;
  
  // Display settings
  uint8_t panelSize;            // 0 = 64x32 (P5), 1 = 128x64 (P2.5)
  uint8_t brightness;           // Screen brightness: 10-100% (default: 100)
  bool autoBrightness;          // Auto brightness via LDR (default: false)
  bool showSeconds;             // Show seconds on clock: true/false (default: false)
  uint8_t clockFont;            // 0..6: font styles for HH:MM
  uint8_t clockVnFont;          // vn_font index used when clockFont == 5 (height >= 16)
  uint8_t clockFontSize;        // 19 (11x19) or 21 (13x21, default)
  uint8_t row2Transition;       // 0..4: Transition effect for bottom row
  uint16_t ntpSyncMinutes;      // Auto NTP->RTC sync interval in minutes (0=off, default=60)
  bool rainbowEffect;           // Legacy global rainbow flag (kept for compatibility)
  bool showWeekday;             // Show weekday (default: true)
  bool showSolarDate;           // Show DD/MM/YYYY (default: true)
  bool showOutdoorWeather;      // Show outdoor weather (default: true)
  bool showIndoorTemp;          // Show indoor temperature (default: true)
  bool showLunarDate;           // Show lunar date AL: DD/MM (default: true)
  uint8_t lunarFormat;          // 0 = "Âm lịch: DD/MM" (day du), 1 = "ÂL: DD/MM" (gon)

  // Marquee (scrolling text) settings
  bool marqueeEnabled;          // Enable scrolling text (default: false)
  char marqueeText[128];        // Scrolling text content
  uint8_t marqueeSpeed;         // Speed 1..10 (default: 5)
  uint8_t marqueeFont;          // vn_font index for scrolling text (default: Ve8)

  // Custom colors (RGB888, e.g. 0x00FFFF)
  uint32_t colorClock;          // Clock HH:MM color
  uint32_t colorWeekday;        // Weekday color
  uint32_t colorSolarDate;      // Solar date color
  uint32_t colorOutdoorWeather; // Outdoor weather color
  uint32_t colorIndoorTemp;     // Indoor temp color
  uint32_t colorLunarDate;      // Lunar date color
  uint32_t colorMarquee;        // Marquee text color

  // Per-item color effect (0..9)
  uint8_t effectClock;
  uint8_t effectWeekday;
  uint8_t effectSolarDate;
  uint8_t effectOutdoorWeather;
  uint8_t effectIndoorTemp;
  uint8_t effectLunarDate;
  uint8_t effectMarquee;
  
  // Sleep mode settings
  bool sleepEnabled;            // Enable/disable sleep mode (default: false)
  uint16_t sleepStartMinute;    // Sleep start time in minutes from midnight 0-1439 (default: 1320 = 22:00)
  uint16_t sleepEndMinute;      // Sleep end time in minutes from midnight 0-1439 (default: 420 = 07:00)
  uint8_t sleepBrightness;      // Brightness during sleep 0-100%, 0=off (default: 0)
};

// Configuration management functions
uint8_t defaultVnFontIndex(void); // "Ve8" index in vn_font
uint8_t defaultClockVnFontIndex(void); // font dau tien co chieu cao >= 16 (dung cho Gio:Phut)
uint8_t sanitizeMarqueeFont(uint8_t idx);       // chi font < 16 hang, nguoc lai -> Ve8
uint8_t sanitizeClockFontStyle(uint8_t style);  // bo Font 5 (cham bi) -> Font 1
uint8_t sanitizeClockFontSize(uint8_t size);    // chi chap nhan 19 hoac 21 (mac dinh 21)
void loadConfig(ConfigData &config);
bool saveConfig(const ConfigData &config);
void clearConfig();
bool isConfigValid(const ConfigData &config);

#endif // CONFIG_MANAGER_H
