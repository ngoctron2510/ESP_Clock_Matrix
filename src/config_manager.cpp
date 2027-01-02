#include "config_manager.h"
#include "vn_font.h"
#include <Preferences.h>

Preferences preferences;

uint8_t defaultVnFontIndex(void) {
  uint8_t idx = vnFontFindFont("Ve8");
  return (idx == VN_FONT_INVALID) ? 0 : idx;
}

// Font mac dinh cho dong ho Gio:Phut: font dau tien co chieu cao >= VN_FONT_CLOCK_MIN_HEIGHT
uint8_t defaultClockVnFontIndex(void) {
  for (uint8_t i = 0; i < vnFontGetFontCount(); i++) {
    if (vnFontGetFontHeightAt(i) >= VN_FONT_CLOCK_MIN_HEIGHT) return i;
  }
  return defaultVnFontIndex();
}

// Font dong ho: chi chap nhan font co chieu cao >= 16 hang (font nho hon bi loai)
static uint8_t sanitizeClockVnFont(uint8_t idx) {
  if (idx < vnFontGetFontCount() && vnFontGetFontHeightAt(idx) >= VN_FONT_CLOCK_MIN_HEIGHT) {
    return idx;
  }
  return defaultClockVnFontIndex();
}

// Font chay chu: chi chap nhan font nho (< 16 hang: Po8, Ta7, He8, SegoeUI, Ve8)
uint8_t sanitizeMarqueeFont(uint8_t idx) {
  if (idx < vnFontGetFontCount() && vnFontGetFontHeightAt(idx) < VN_FONT_CLOCK_MIN_HEIGHT) return idx;
  return defaultVnFontIndex();
}

// Kieu font Gio:Phut: 0..3 (Font 1..4), 5 (font tieng Viet), 6 (Font 7).
// Font 5 (cham bi LED, gia tri 4) da bi bo -> ve Font 1.
uint8_t sanitizeClockFontStyle(uint8_t style) {
  if (style <= 3 || style == 5 || style == 6) return style;
  return 0;
}

// Kich thuoc font Gio:Phut: 19 (o 11x19) hoac 21 (o 13x21, mac dinh)
uint8_t sanitizeClockFontSize(uint8_t size) {
  return (size == 19) ? 19 : 21;
}

void loadConfig(ConfigData &config) {
  preferences.begin("esp32config", true); // Read-only mode
  
  // Load SSID
  String ssid = preferences.getString("ssid", "");
  ssid.toCharArray(config.ssid, sizeof(config.ssid));
  
  // Load password
  String password = preferences.getString("password", "");
  password.toCharArray(config.password, sizeof(config.password));
  
  // Load latitude and longitude
  config.latitude = preferences.getFloat("latitude", 0.0);
  config.longitude = preferences.getFloat("longitude", 0.0);
  
  // Load brightness & display settings
  config.panelSize = preferences.getUChar("panelSize", 0); // 0=64x32, 1=128x64
  config.brightness = preferences.getUChar("brightness", 100); // Default: 100%
  config.autoBrightness = preferences.getBool("autoBright", false); // Default: OFF
  config.showSeconds = preferences.getBool("showSeconds", false); // Default: OFF
  config.clockFont = sanitizeClockFontStyle(preferences.getUChar("clockFont", 0)); // Default: 0
  config.clockVnFont = sanitizeClockVnFont(preferences.getUChar("clockVnF", defaultClockVnFontIndex()));
  config.clockFontSize = sanitizeClockFontSize(preferences.getUChar("clockSize", 21)); // Default: 21px
  config.row2Transition = preferences.getUChar("row2Trans", 1); // Default: 1 (Slide Up)
  config.ntpSyncMinutes = preferences.getUShort("ntpSyncMin", 60); // Default: 60 min (1 hour)
  config.rainbowEffect = preferences.getBool("rainbow", false); // Default: OFF
  config.showWeekday = preferences.getBool("showWday", true);
  config.showSolarDate = preferences.getBool("showSolar", true);
  config.showOutdoorWeather = preferences.getBool("showWeather", true);
  config.showIndoorTemp = preferences.getBool("showIndoor", true);
  config.showLunarDate = preferences.getBool("showLunar", true);
  config.lunarFormat = preferences.getUChar("lunarFmt", 0); // 0 = Âm lịch: DD/MM, 1 = ÂL: DD/MM

  // Load marquee settings
  config.marqueeEnabled = preferences.getBool("marqEn", false);
  String marq = preferences.getString("marqTxt", "");
  marq.toCharArray(config.marqueeText, sizeof(config.marqueeText));
  config.marqueeSpeed = preferences.getUChar("marqSpd", 5);
  config.marqueeFont = sanitizeMarqueeFont(preferences.getUChar("marqFont", defaultVnFontIndex()));

  // Load custom colors (RGB888)
  config.colorClock = preferences.getUInt("colClock", 0x00FFFF);
  config.colorWeekday = preferences.getUInt("colWday", 0xFFFF00);
  config.colorSolarDate = preferences.getUInt("colSolar", 0x00FF80);
  config.colorOutdoorWeather = preferences.getUInt("colWeather", 0x00FFFF);
  config.colorIndoorTemp = preferences.getUInt("colIndoor", 0xFF8000);
  config.colorLunarDate = preferences.getUInt("colLunar", 0xFFC800);
  config.colorMarquee = preferences.getUInt("colMarq", 0xFF00FF);

  // Load per-item color effects (0..9, default 0 = Static)
  config.effectClock = preferences.getUChar("effClock", 0);
  config.effectWeekday = preferences.getUChar("effWday", 0);
  config.effectSolarDate = preferences.getUChar("effSolar", 0);
  config.effectOutdoorWeather = preferences.getUChar("effWeather", 0);
  config.effectIndoorTemp = preferences.getUChar("effIndoor", 0);
  config.effectLunarDate = preferences.getUChar("effLunar", 0);
  config.effectMarquee = preferences.getUChar("effMarq", 1);
  
  // Load sleep mode settings
  config.sleepEnabled = preferences.getBool("sleepEnabled", false); // Default: disabled
  config.sleepStartMinute = preferences.getUShort("sleepStart", 1320); // Default: 22:00 (1320 minutes)
  config.sleepEndMinute = preferences.getUShort("sleepEnd", 420); // Default: 07:00 (420 minutes)
  config.sleepBrightness = preferences.getUChar("sleepBright", 0); // Default: 0 (off)
  
  preferences.end();
  
  // Validate configuration
  config.isValid = isConfigValid(config);
  
  Serial.println("=== Configuration Loaded ===");
  Serial.printf("SSID: %s\n", config.ssid);
  Serial.printf("Password: %s\n", config.password[0] ? "***" : "(empty)");
  Serial.printf("Latitude: %.4f\n", config.latitude);
  Serial.printf("Longitude: %.4f\n", config.longitude);
  Serial.printf("Brightness: %d%%\n", config.brightness);
  Serial.printf("Show Seconds: %s\n", config.showSeconds ? "YES" : "NO");
  Serial.printf("Sleep Enabled: %s\n", config.sleepEnabled ? "YES" : "NO");
  if (config.sleepEnabled) {
    Serial.printf("  Sleep Start: %02d:%02d (%d minutes from midnight)\n", 
      config.sleepStartMinute / 60, config.sleepStartMinute % 60, config.sleepStartMinute);
    Serial.printf("  Sleep End: %02d:%02d (%d minutes from midnight)\n",
      config.sleepEndMinute / 60, config.sleepEndMinute % 60, config.sleepEndMinute);
    Serial.printf("  Sleep Brightness: %d%%\n", config.sleepBrightness);
  }
  Serial.printf("Valid: %s\n", config.isValid ? "YES" : "NO");
  Serial.println("===========================");
}

bool saveConfig(const ConfigData &config) {
  if (!isConfigValid(config)) {
    Serial.println("ERROR: Cannot save invalid configuration");
    return false;
  }
  
  preferences.begin("esp32config", false); // Read-write mode
  
  preferences.putString("ssid", String(config.ssid));
  preferences.putString("password", String(config.password));
  preferences.putFloat("latitude", config.latitude);
  preferences.putFloat("longitude", config.longitude);
  
  // Save brightness & display settings
  preferences.putUChar("panelSize", config.panelSize);
  preferences.putUChar("brightness", config.brightness);
  preferences.putBool("autoBright", config.autoBrightness);
  preferences.putBool("showSeconds", config.showSeconds);
  preferences.putUChar("clockFont", sanitizeClockFontStyle(config.clockFont));
  preferences.putUChar("clockVnF", sanitizeClockVnFont(config.clockVnFont));
  preferences.putUChar("clockSize", sanitizeClockFontSize(config.clockFontSize));
  preferences.putUChar("row2Trans", config.row2Transition);
  preferences.putUShort("ntpSyncMin", config.ntpSyncMinutes);
  preferences.putBool("rainbow", config.rainbowEffect);
  preferences.putBool("showWday", config.showWeekday);
  preferences.putBool("showSolar", config.showSolarDate);
  preferences.putBool("showWeather", config.showOutdoorWeather);
  preferences.putBool("showIndoor", config.showIndoorTemp);
  preferences.putBool("showLunar", config.showLunarDate);
  preferences.putUChar("lunarFmt", config.lunarFormat);

  // Save marquee settings
  preferences.putBool("marqEn", config.marqueeEnabled);
  preferences.putString("marqTxt", String(config.marqueeText));
  preferences.putUChar("marqSpd", config.marqueeSpeed);
  preferences.putUChar("marqFont", sanitizeMarqueeFont(config.marqueeFont));

  // Save custom colors (RGB888)
  preferences.putUInt("colClock", config.colorClock);
  preferences.putUInt("colWday", config.colorWeekday);
  preferences.putUInt("colSolar", config.colorSolarDate);
  preferences.putUInt("colWeather", config.colorOutdoorWeather);
  preferences.putUInt("colIndoor", config.colorIndoorTemp);
  preferences.putUInt("colLunar", config.colorLunarDate);
  preferences.putUInt("colMarq", config.colorMarquee);

  // Save per-item color effects
  preferences.putUChar("effClock", config.effectClock);
  preferences.putUChar("effWday", config.effectWeekday);
  preferences.putUChar("effSolar", config.effectSolarDate);
  preferences.putUChar("effWeather", config.effectOutdoorWeather);
  preferences.putUChar("effIndoor", config.effectIndoorTemp);
  preferences.putUChar("effLunar", config.effectLunarDate);
  preferences.putUChar("effMarq", config.effectMarquee);
  
  // Save sleep mode settings
  preferences.putBool("sleepEnabled", config.sleepEnabled);
  preferences.putUShort("sleepStart", config.sleepStartMinute);
  preferences.putUShort("sleepEnd", config.sleepEndMinute);
  preferences.putUChar("sleepBright", config.sleepBrightness);
  
  preferences.end();
  
  Serial.println("=== Configuration Saved ===");
  Serial.printf("SSID: %s\n", config.ssid);
  Serial.printf("Latitude: %.4f\n", config.latitude);
  Serial.printf("Longitude: %.4f\n", config.longitude);
  Serial.printf("Brightness: %d%%\n", config.brightness);
  Serial.printf("Show Seconds: %s\n", config.showSeconds ? "YES" : "NO");
  Serial.printf("Sleep Enabled: %s\n", config.sleepEnabled ? "YES" : "NO");
  if (config.sleepEnabled) {
    Serial.printf("Sleep Time: %02d:%02d - %02d:%02d\n", 
      config.sleepStartMinute / 60, config.sleepStartMinute % 60,
      config.sleepEndMinute / 60, config.sleepEndMinute % 60);
    Serial.printf("Sleep Brightness: %d%%\n", config.sleepBrightness);
  }
  Serial.println("==========================");
  
  return true;
}

void clearConfig() {
  preferences.begin("esp32config", false); // Read-write mode
  preferences.clear();
  preferences.end();
  
  Serial.println("=== Configuration Cleared ===");
}

bool isConfigValid(const ConfigData &config) {
  // Check if SSID is not empty
  if (strlen(config.ssid) == 0) {
    return false;
  }
  
  // Check if coordinates are valid (not zero)
  if (config.latitude == 0.0 && config.longitude == 0.0) {
    return false;
  }
  
  // Check if coordinates are in valid range
  if (config.latitude < -90.0 || config.latitude > 90.0) {
    return false;
  }
  
  if (config.longitude < -180.0 || config.longitude > 180.0) {
    return false;
  }
  
  return true;
}
