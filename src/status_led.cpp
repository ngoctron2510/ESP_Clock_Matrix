#include "status_led.h"
#include "pins.h"
#include <Arduino.h>

static StatusLedMode currentMode = LED_MODE_OFF;
static bool ledState = false;

static void writeLed(bool on) {
  if (ledState != on) {
    ledState = on;
    digitalWrite(LED_PIN, on ? HIGH : LOW);
  }
}

void initStatusLed() {
  pinMode(LED_PIN, OUTPUT);
  ledState = true;
  digitalWrite(LED_PIN, HIGH);
  currentMode = LED_MODE_ON;
}

void setStatusLedMode(StatusLedMode mode) {
  currentMode = mode;
}

void updateStatusLed() {
  unsigned long now = millis();

  switch (currentMode) {
    case LED_MODE_OFF:
      writeLed(false);
      break;

    case LED_MODE_ON:
      writeLed(true);
      break;

    case LED_MODE_NORMAL: {
      // Chu kỳ 1000ms (1 giây): 500ms sáng, 500ms tắt
      bool on = (now % 1000) < 500;
      writeLed(on);
      break;
    }

    case LED_MODE_CONFIG: {
      // Chế độ cấu hình AP: nháy nhanh 300ms (150ms sáng / 150ms tắt)
      bool on = (now % 300) < 150;
      writeLed(on);
      break;
    }

    case LED_MODE_WIFI_CONNECTING: {
      // Đang kết nối / mất WiFi: nháy kép (2 lần trong 1000ms)
      unsigned long phase = now % 1000;
      bool on = (phase < 100) || (phase >= 200 && phase < 300);
      writeLed(on);
      break;
    }

    case LED_MODE_SLEEP: {
      // Chế độ ngủ: chớp rất ngắn 50ms mỗi 3 giây
      bool on = (now % 3000) < 50;
      writeLed(on);
      break;
    }
  }
}

void blinkStatusLedReset() {
  for (int i = 0; i < 3; i++) {
    digitalWrite(LED_PIN, HIGH);
    delay(100);
    digitalWrite(LED_PIN, LOW);
    delay(100);
  }
}
