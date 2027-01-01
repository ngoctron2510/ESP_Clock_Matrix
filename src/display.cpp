#include "display.h"
#include "pins.h"
#include "vn_font.h"
#include <FastLED.h>

// Global variables
MatrixPanel_I2S_DMA *dma_display = nullptr;
uint8_t globalHue = 0;
uint16_t panelWidth = 64;
uint16_t panelHeight = 32;

static inline void plotPx(int16_t x, int16_t y, uint8_t scale, uint16_t color) {
  if (scale <= 1) {
    dma_display->drawPixel(x, y, color);
  } else {
    dma_display->fillRect(x, y, scale, scale, color);
  }
}

static inline void drawHLineScaled(int16_t x, int16_t y, int16_t len, uint8_t scale, uint16_t color) {
  dma_display->fillRect(x, y, len * scale, scale, color);
}

static inline void drawVLineScaled(int16_t x, int16_t y, int16_t len, uint8_t scale, uint16_t color) {
  dma_display->fillRect(x, y, scale, len * scale, color);
}

// Do sau mau (bit cho moi kenh R/G/B) cua HUB75. Frame buffer ton:
//   (height/2) hang * width pixel * 2 byte * do sau * 2 (double buffer)
//   64x32  - 8-bit -> 32 KB
//   128x64 - 8-bit -> 128 KB (het RAM, WiFi/Web/HTTPS khong duoc cap phat)
//   128x64 - 5-bit -> 80 KB  (giam 48 KB, van du cho WiFi + Web + Weather TLS)
#define HUB75_COLOR_DEPTH_64x32 8
#define HUB75_COLOR_DEPTH_128x64 5

// Initialize LED Matrix display with HUB75 configuration
void initDisplay(uint8_t panelSize) {
  panelWidth = (panelSize == 1) ? 128 : 64;
  panelHeight = (panelSize == 1) ? 64 : 32;

  uint8_t colorDepth = (panelSize == 1) ? HUB75_COLOR_DEPTH_128x64 : HUB75_COLOR_DEPTH_64x32;

  HUB75_I2S_CFG mxconfig(panelWidth, panelHeight, 1);
  mxconfig.gpio.r1 = HUB75_R1_PIN;
  mxconfig.gpio.g1 = HUB75_G1_PIN;
  mxconfig.gpio.b1 = HUB75_B1_PIN;
  mxconfig.gpio.r2 = HUB75_R2_PIN;
  mxconfig.gpio.g2 = HUB75_G2_PIN;
  mxconfig.gpio.b2 = HUB75_B2_PIN;
  mxconfig.gpio.a = HUB75_A_PIN;
  mxconfig.gpio.b = HUB75_B_PIN;
  mxconfig.gpio.c = HUB75_C_PIN;
  mxconfig.gpio.d = HUB75_D_PIN;
  mxconfig.gpio.e = (panelSize == 1) ? HUB75_E_PIN : -1;
  mxconfig.gpio.clk = HUB75_CLK_PIN;
  mxconfig.gpio.lat = HUB75_LAT_PIN;
  mxconfig.gpio.oe = HUB75_OE_PIN;

  mxconfig.double_buff = true;
  mxconfig.clkphase = false;

  // Neu khong du RAM (begin() tra ve false) -> thu lai voi do sau mau thap hon
  bool displayReady = false;
  for (uint8_t depth = colorDepth; depth >= 2; depth--) {
    mxconfig.setPixelColorDepthBits(depth);
    dma_display = new MatrixPanel_I2S_DMA(mxconfig);
    if (dma_display->begin()) {
      colorDepth = depth;
      displayReady = true;
      break;
    }
    delete dma_display;
    dma_display = nullptr;
    Serial.printf("[Display] begin() failed at %u-bit color, retrying lower depth...\n", depth);
  }
  if (!displayReady) {
    Serial.println("Failed to initialize DMA Display!");
    return;
  }
  Serial.printf("[Display] %ux%u, %u-bit color, double buffer - free heap: %u bytes\n",
                panelWidth, panelHeight, colorDepth, (unsigned)ESP.getFreeHeap());

  dma_display->setBrightness8(50);
  dma_display->clearScreen();

  uint8_t sc = (panelSize == 1) ? 2 : 1;
  dma_display->setTextSize(sc);
  dma_display->setCursor(2 * sc, 8 * sc);
  dma_display->setTextColor(dma_display->color565(255, 0, 0));
  dma_display->print("BOOTING...");
  dma_display->setCursor(6 * sc, 20 * sc);
  dma_display->print("v 3.0");
  dma_display->flipDMABuffer();
  delay(500);
}

uint16_t hsvToRgb565(uint8_t hue, uint8_t sat, uint8_t val) {
  CRGB rgb;
  CHSV hsv(hue, sat, val);
  hsv2rgb_rainbow(hsv, rgb);
  return dma_display->color565(rgb.r, rgb.g, rgb.b);
}

// Draw custom Vietnamese character "Thứ" (15x8 base)
void drawThu(int16_t x, int16_t y, uint16_t color, uint8_t scale) {
  drawHLineScaled(x, y, 5, scale, color);
  drawVLineScaled(x + 2 * scale, y, 7, scale, color);

  drawVLineScaled(x + 6 * scale, y, 7, scale, color);
  plotPx(x + 7 * scale, y + 3 * scale, scale, color);
  plotPx(x + 8 * scale, y + 4 * scale, scale, color);
  plotPx(x + 8 * scale, y + 5 * scale, scale, color);
  plotPx(x + 8 * scale, y + 6 * scale, scale, color);

  drawVLineScaled(x + 10 * scale, y + 3 * scale, 4, scale, color);
  drawVLineScaled(x + 13 * scale, y + 3 * scale, 4, scale, color);
  plotPx(x + 11 * scale, y + 6 * scale, scale, color);
  plotPx(x + 12 * scale, y + 6 * scale, scale, color);
  plotPx(x + 14 * scale, y + 4 * scale, scale, color);

  plotPx(x + 12 * scale, y + 1 * scale, scale, color);
  plotPx(x + 13 * scale, y, scale, color);
}

// Draw custom Vietnamese character "ậ" (6x9 base)
void drawACircumflexDotBelow(int16_t x, int16_t y, uint16_t color, uint8_t scale) {
  plotPx(x + 2 * scale, y, scale, color);
  plotPx(x + 1 * scale, y + 1 * scale, scale, color);
  plotPx(x + 3 * scale, y + 1 * scale, scale, color);

  drawHLineScaled(x + 1 * scale, y + 3 * scale, 4, scale, color);

  plotPx(x, y + 4 * scale, scale, color);
  plotPx(x + 4 * scale, y + 4 * scale, scale, color);
  plotPx(x, y + 5 * scale, scale, color);
  plotPx(x + 4 * scale, y + 5 * scale, scale, color);

  drawHLineScaled(x + 1 * scale, y + 6 * scale, 5, scale, color);
  plotPx(x + 2 * scale, y + 8 * scale, scale, color);
}

// Draw outdoor weather icon (tree - 7x8 base)
void drawOutdoorIcon(int16_t x, int16_t y, uint16_t color, uint8_t scale) {
  plotPx(x + 3 * scale, y - 1 * scale, scale, color);
  plotPx(x + 2 * scale, y, scale, color);
  plotPx(x + 4 * scale, y, scale, color);

  plotPx(x + 1 * scale, y + 1 * scale, scale, color);
  plotPx(x + 5 * scale, y + 1 * scale, scale, color);

  drawHLineScaled(x, y + 2 * scale, 7, scale, color);

  plotPx(x + 2 * scale, y + 3 * scale, scale, color);
  plotPx(x + 4 * scale, y + 3 * scale, scale, color);

  plotPx(x + 1 * scale, y + 4 * scale, scale, color);
  plotPx(x + 5 * scale, y + 4 * scale, scale, color);

  drawHLineScaled(x, y + 5 * scale, 7, scale, color);
  plotPx(x + 3 * scale, y + 6 * scale, scale, color);
}

// Draw indoor icon (home - 7x7 base)
void drawIndoorIcon(int16_t x, int16_t y, uint16_t color, uint8_t scale) {
  plotPx(x + 3 * scale, y, scale, color);
  plotPx(x + 2 * scale, y + 1 * scale, scale, color);
  plotPx(x + 4 * scale, y + 1 * scale, scale, color);
  plotPx(x + 1 * scale, y + 2 * scale, scale, color);
  plotPx(x + 5 * scale, y + 2 * scale, scale, color);

  plotPx(x, y + 3 * scale, scale, color);
  plotPx(x + 6 * scale, y + 3 * scale, scale, color);

  drawVLineScaled(x + 1 * scale, y + 3 * scale, 4, scale, color);
  drawVLineScaled(x + 5 * scale, y + 3 * scale, 4, scale, color);
  drawHLineScaled(x + 1 * scale, y + 6 * scale, 5, scale, color);

  plotPx(x + 3 * scale, y + 5 * scale, scale, color);
  plotPx(x + 3 * scale, y + 6 * scale, scale, color);
}

void setDisplayBrightness(uint8_t brightness) {
  if (brightness < 10) brightness = 10;
  if (brightness > 100) brightness = 100;
  uint8_t value = (brightness * 255) / 100;
  dma_display->setBrightness8(value);
}

// 5x7 dot-matrix patterns for Font 4 (LED Dot Matrix)
static const uint8_t DOT_FONT_5X7[10][7] = {
  {0b01110, 0b10001, 0b10011, 0b10101, 0b11001, 0b10001, 0b01110}, // 0
  {0b00100, 0b01100, 0b00100, 0b00100, 0b00100, 0b00100, 0b01110}, // 1
  {0b01110, 0b10001, 0b00001, 0b00110, 0b01000, 0b10000, 0b11111}, // 2
  {0b11111, 0b00010, 0b00100, 0b00110, 0b00001, 0b10001, 0b01110}, // 3
  {0b00010, 0b00110, 0b01010, 0b10010, 0b11111, 0b00010, 0b00010}, // 4
  {0b11111, 0b10000, 0b11110, 0b00001, 0b00001, 0b10001, 0b01110}, // 5
  {0b00110, 0b01000, 0b10000, 0b11110, 0b10001, 0b10001, 0b01110}, // 6
  {0b11111, 0b00001, 0b00010, 0b00100, 0b01000, 0b01000, 0b01000}, // 7
  {0b01110, 0b10001, 0b10001, 0b01110, 0b10001, 0b10001, 0b01110}, // 8
  {0b01110, 0b10001, 0b10001, 0b01111, 0b00001, 0b00010, 0b01100}  // 9
};

// Draw 11x19 clock digit (scaled by `scale`) in 7 selectable font styles
void drawClockDigit(int16_t x, int16_t y, uint8_t digit, uint8_t fontId, uint8_t scale, uint16_t color,
                    uint8_t vnFontId) {
  static const uint8_t segMap[10] = {
    0b0111111, 0b0000110, 0b1011011, 0b1001111, 0b1100110,
    0b1101101, 0b1111101, 0b0000111, 0b1111111, 0b1101111
  };
  if (digit > 9) return;
  if (scale < 1) scale = 1;
  uint8_t mask = segMap[digit];

  if (fontId == 0) {
    // Font 0: 7-đoạn bo góc (3px)
    if (mask & 0b0000001) dma_display->fillRect(x + 1 * scale, y, 9 * scale, 3 * scale, color);
    if (mask & 0b0000010) dma_display->fillRect(x + 8 * scale, y + 1 * scale, 3 * scale, 8 * scale, color);
    if (mask & 0b0000100) dma_display->fillRect(x + 8 * scale, y + 10 * scale, 3 * scale, 8 * scale, color);
    if (mask & 0b0001000) dma_display->fillRect(x + 1 * scale, y + 16 * scale, 9 * scale, 3 * scale, color);
    if (mask & 0b0010000) dma_display->fillRect(x, y + 10 * scale, 3 * scale, 8 * scale, color);
    if (mask & 0b0100000) dma_display->fillRect(x, y + 1 * scale, 3 * scale, 8 * scale, color);
    if (mask & 0b1000000) dma_display->fillRect(x + 1 * scale, y + 8 * scale, 9 * scale, 3 * scale, color);
  } else if (fontId == 1) {
    // Font 1: 7-đoạn góc vuông cổ điển (3px)
    if (mask & 0b0000001) dma_display->fillRect(x, y, 11 * scale, 3 * scale, color);
    if (mask & 0b0000010) dma_display->fillRect(x + 8 * scale, y, 3 * scale, 10 * scale, color);
    if (mask & 0b0000100) dma_display->fillRect(x + 8 * scale, y + 9 * scale, 3 * scale, 10 * scale, color);
    if (mask & 0b0001000) dma_display->fillRect(x, y + 16 * scale, 11 * scale, 3 * scale, color);
    if (mask & 0b0010000) dma_display->fillRect(x, y + 9 * scale, 3 * scale, 10 * scale, color);
    if (mask & 0b0100000) dma_display->fillRect(x, y, 3 * scale, 10 * scale, color);
    if (mask & 0b1000000) dma_display->fillRect(x, y + 8 * scale, 11 * scale, 3 * scale, color);
  } else if (fontId == 2) {
    // Font 2: Khối vuông hiện đại (nét siêu dày 4px ngang, 3px dọc)
    if (mask & 0b0000001) dma_display->fillRect(x + 1 * scale, y, 9 * scale, 4 * scale, color);
    if (mask & 0b0000010) dma_display->fillRect(x + 8 * scale, y, 3 * scale, 10 * scale, color);
    if (mask & 0b0000100) dma_display->fillRect(x + 8 * scale, y + 9 * scale, 3 * scale, 10 * scale, color);
    if (mask & 0b0001000) dma_display->fillRect(x + 1 * scale, y + 15 * scale, 9 * scale, 4 * scale, color);
    if (mask & 0b0010000) dma_display->fillRect(x, y + 9 * scale, 3 * scale, 10 * scale, color);
    if (mask & 0b0100000) dma_display->fillRect(x, y, 3 * scale, 10 * scale, color);
    if (mask & 0b1000000) dma_display->fillRect(x + 1 * scale, y + 8 * scale, 9 * scale, 3 * scale, color);
  } else if (fontId == 3) {
    // Font 3: Nét thanh mảnh hiện đại (2px)
    if (mask & 0b0000001) dma_display->fillRect(x + 1 * scale, y, 9 * scale, 2 * scale, color);
    if (mask & 0b0000010) dma_display->fillRect(x + 9 * scale, y + 1 * scale, 2 * scale, 8 * scale, color);
    if (mask & 0b0000100) dma_display->fillRect(x + 9 * scale, y + 10 * scale, 2 * scale, 8 * scale, color);
    if (mask & 0b0001000) dma_display->fillRect(x + 1 * scale, y + 17 * scale, 9 * scale, 2 * scale, color);
    if (mask & 0b0010000) dma_display->fillRect(x, y + 10 * scale, 2 * scale, 8 * scale, color);
    if (mask & 0b0100000) dma_display->fillRect(x, y + 1 * scale, 2 * scale, 8 * scale, color);
    if (mask & 0b1000000) dma_display->fillRect(x + 1 * scale, y + 8 * scale, 9 * scale, 2 * scale, color);
  } else if (fontId == 4) {
    // Font 4: Dot Matrix LED (5x7 chấm bi, mỗi chấm 2x2)
    for (int row = 0; row < 7; row++) {
      uint8_t bits = DOT_FONT_5X7[digit][row];
      for (int col = 0; col < 5; col++) {
        if (bits & (1 << (4 - col))) {
          int16_t dx = x + (col * 2) * scale;
          int16_t dy = y + (row * 3) * scale;
          if (dy + 2 * scale <= y + 19 * scale) {
            dma_display->fillRect(dx, dy, 2 * scale, 2 * scale, color);
          }
        }
      }
    }
  } else if (fontId == 5) {
    // Font 5: Font tiếng Việt IOT47. Font nhỏ (<= 16 hàng) phóng to 2x,
    // font cỡ 19 (cao hơn 16 hàng) vẽ 1:1 cho vừa ô ký tự 11x19
    uint8_t idx = (uint8_t)('0' + digit);
    uint8_t gw = vnFontGetCharWidthAt(vnFontId, idx);
    uint8_t gh = vnFontGetCharHeightAt(vnFontId, idx);
    uint8_t gt = vnFontGetCharTopAt(vnFontId, idx);
    int16_t unit = (vnFontGetFontHeightAt(vnFontId) > VN_FONT_SMALL_HEIGHT) ? scale : 2 * scale;
    int16_t ox = x + (11 * scale - gw * unit) / 2;
    int16_t oy = y + (19 * scale - gh * unit) / 2;
    for (int col = 0; col < gw; col++) {
      for (int row = 0; row < gh; row++) {
        if (vnFontReadPixelAt(vnFontId, col, row + gt, idx)) {
          dma_display->fillRect(ox + col * unit, oy + row * unit, unit, unit, color);
        }
      }
    }
  } else {
    // Font 6: 7-đoạn nét đứt (Retro Digital)
    if (mask & 0b0000001) { dma_display->fillRect(x + 1 * scale, y, 4 * scale, 3 * scale, color); dma_display->fillRect(x + 6 * scale, y, 4 * scale, 3 * scale, color); }
    if (mask & 0b0000010) { dma_display->fillRect(x + 8 * scale, y + 1 * scale, 3 * scale, 3 * scale, color); dma_display->fillRect(x + 8 * scale, y + 5 * scale, 3 * scale, 3 * scale, color); }
    if (mask & 0b0000100) { dma_display->fillRect(x + 8 * scale, y + 10 * scale, 3 * scale, 3 * scale, color); dma_display->fillRect(x + 8 * scale, y + 14 * scale, 3 * scale, 3 * scale, color); }
    if (mask & 0b0001000) { dma_display->fillRect(x + 1 * scale, y + 16 * scale, 4 * scale, 3 * scale, color); dma_display->fillRect(x + 6 * scale, y + 16 * scale, 4 * scale, 3 * scale, color); }
    if (mask & 0b0010000) { dma_display->fillRect(x, y + 10 * scale, 3 * scale, 3 * scale, color); dma_display->fillRect(x, y + 14 * scale, 3 * scale, 3 * scale, color); }
    if (mask & 0b0100000) { dma_display->fillRect(x, y + 1 * scale, 3 * scale, 3 * scale, color); dma_display->fillRect(x, y + 5 * scale, 3 * scale, 3 * scale, color); }
    if (mask & 0b1000000) { dma_display->fillRect(x + 1 * scale, y + 8 * scale, 4 * scale, 3 * scale, color); dma_display->fillRect(x + 6 * scale, y + 8 * scale, 4 * scale, 3 * scale, color); }
  }
}

void drawLargeDigit(int16_t x, int16_t y, uint8_t digit, uint16_t color) {
  drawClockDigit(x, y, digit, 0, 1, color, 0);
}
