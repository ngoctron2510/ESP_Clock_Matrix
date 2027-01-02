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

// Draw custom Vietnamese character "Thá»©" (15x8 base)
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

// Draw custom Vietnamese character "áº­" (6x9 base)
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

// -----------------------------------------------------------------------------
// Ve chu so dong ho Gio:Phut.
// Cac kieu 7-doan duoc thiet ke tren luoi 11x19 roi gian ra o cellW x cellH
// (don vi man 64x32, nhan them `scale` cho 128x64). Font tieng Viet duoc
// phong/thu (nearest neighbour) sao cho chu so cao dung cellH.
// -----------------------------------------------------------------------------

// Ve 1 hinh chu nhat trong luoi thiet ke 11x19, gian ra o dich (x, y, W, H)
static void clockRect(int16_t x, int16_t y, int16_t W, int16_t H, int16_t ax, int16_t ay, int16_t aw,
                      int16_t ah, uint16_t color) {
  int16_t x0 = x + (ax * W + 5) / 11;
  int16_t x1 = x + ((ax + aw) * W + 5) / 11;
  int16_t y0 = y + (ay * H + 9) / 19;
  int16_t y1 = y + ((ay + ah) * H + 9) / 19;
  if (x1 > x0 && y1 > y0) dma_display->fillRect(x0, y0, x1 - x0, y1 - y0, color);
}

// Thong so chu so 0..9 cua 1 font tieng Viet (cache theo chi so font)
struct VnDigitMetrics {
  uint8_t font;
  uint8_t maxW;
  uint8_t top;     // hang tren cung cua cac chu so
  uint8_t height;  // chieu cao chung cua cac chu so
};

static const VnDigitMetrics &vnDigitMetrics(uint8_t vnFontId) {
  static VnDigitMetrics m = {0xFF, 0, 0, 0};
  if (m.font == vnFontId) return m;
  uint8_t maxW = 1, top = 255, bottom = 0;
  for (uint8_t d = 0; d < 10; d++) {
    uint8_t idx = (uint8_t)('0' + d);
    uint8_t gw = vnFontGetCharWidthAt(vnFontId, idx);
    uint8_t gh = vnFontGetCharHeightAt(vnFontId, idx);
    uint8_t gt = vnFontGetCharTopAt(vnFontId, idx);
    if (gw > maxW) maxW = gw;
    if (gh == 0) continue;
    if (gt < top) top = gt;
    if (gt + gh > bottom) bottom = gt + gh;
  }
  if (top == 255) { top = 0; bottom = 1; }
  m.font = vnFontId;
  m.maxW = maxW;
  m.top = top;
  m.height = bottom - top;
  return m;
}

void drawClockDigit(int16_t x, int16_t y, uint8_t digit, uint8_t fontId, uint8_t scale, uint16_t color,
                    uint8_t vnFontId, uint8_t cellW, uint8_t cellH) {
  static const uint8_t segMap[10] = {
    0b0111111, 0b0000110, 0b1011011, 0b1001111, 0b1100110,
    0b1101101, 0b1111101, 0b0000111, 0b1111111, 0b1101111
  };
  // Hinh chu nhat cua 7 doan (a..g) trong luoi 11x19: {x, y, w, h}
  static const int8_t SEG_ROUND[7][4] = {   // Font 1: 7-doan bo goc (3px)
    {1, 0, 9, 3}, {8, 1, 3, 8}, {8, 10, 3, 8}, {1, 16, 9, 3}, {0, 10, 3, 8}, {0, 1, 3, 8}, {1, 8, 9, 3}};
  static const int8_t SEG_SQUARE[7][4] = {  // Font 2: 7-doan goc vuong (3px)
    {0, 0, 11, 3}, {8, 0, 3, 10}, {8, 9, 3, 10}, {0, 16, 11, 3}, {0, 9, 3, 10}, {0, 0, 3, 10}, {0, 8, 11, 3}};
  static const int8_t SEG_BLOCK[7][4] = {   // Font 3: khoi vuong (ngang 4px, doc 3px)
    {1, 0, 9, 4}, {8, 0, 3, 10}, {8, 9, 3, 10}, {1, 15, 9, 4}, {0, 9, 3, 10}, {0, 0, 3, 10}, {1, 8, 9, 3}};
  static const int8_t SEG_THIN[7][4] = {    // Font 4: net thanh manh (2px)
    {1, 0, 9, 2}, {9, 1, 2, 8}, {9, 10, 2, 8}, {1, 17, 9, 2}, {0, 10, 2, 8}, {0, 1, 2, 8}, {1, 8, 9, 2}};
  static const int8_t SEG_RETRO[7][2][4] = {  // Font 7: 7-doan net dut (moi doan 2 khuc)
    {{1, 0, 4, 3}, {6, 0, 4, 3}},   {{8, 1, 3, 3}, {8, 5, 3, 3}},   {{8, 10, 3, 3}, {8, 14, 3, 3}},
    {{1, 16, 4, 3}, {6, 16, 4, 3}}, {{0, 10, 3, 3}, {0, 14, 3, 3}}, {{0, 1, 3, 3}, {0, 5, 3, 3}},
    {{1, 8, 4, 3}, {6, 8, 4, 3}}};

  if (digit > 9) return;
  if (scale < 1) scale = 1;
  if (cellW < 1) cellW = 11;
  if (cellH < 1) cellH = 19;
  const int16_t W = (int16_t)cellW * scale;
  const int16_t H = (int16_t)cellH * scale;
  uint8_t mask = segMap[digit];

  if (fontId == 4) fontId = 0; // Font cham bi LED da bi bo -> dung Font 1

  if (fontId == 5) {
    // Font tieng Viet IOT47: phong/thu chu so cho cao dung H pixel (uu tien chieu cao),
    // neu qua rong thi ep ngang cho vua o W.
    const VnDigitMetrics &m = vnDigitMetrics(vnFontId);
    uint8_t idx = (uint8_t)('0' + digit);
    uint8_t gw = vnFontGetCharWidthAt(vnFontId, idx);
    float sy = (float)H / (float)m.height;
    float sx = sy;
    if ((float)m.maxW * sx > (float)W) sx = (float)W / (float)m.maxW;
    int16_t dw = (int16_t)(gw * sx + 0.5f);
    if (dw > W) dw = W;
    int16_t ox = x + (W - dw) / 2;
    for (int16_t dy = 0; dy < H; dy++) {
      int16_t py = y + dy;
      if (py < 0 || py >= (int16_t)panelHeight) continue;
      int srcY = m.top + (int)((dy + 0.5f) / sy);
      for (int16_t dx = 0; dx < dw; dx++) {
        int srcX = (int)((dx + 0.5f) / sx);
        if (vnFontReadPixelAt(vnFontId, srcX, srcY, idx)) {
          dma_display->drawPixel(ox + dx, py, color);
        }
      }
    }
    return;
  }

  if (fontId == 6) {
    for (uint8_t s = 0; s < 7; s++) {
      if (!(mask & (1 << s))) continue;
      for (uint8_t k = 0; k < 2; k++) {
        const int8_t *r = SEG_RETRO[s][k];
        clockRect(x, y, W, H, r[0], r[1], r[2], r[3], color);
      }
    }
    return;
  }

  const int8_t (*seg)[4] = SEG_ROUND;
  if (fontId == 1) seg = SEG_SQUARE;
  else if (fontId == 2) seg = SEG_BLOCK;
  else if (fontId == 3) seg = SEG_THIN;
  for (uint8_t s = 0; s < 7; s++) {
    if (mask & (1 << s)) clockRect(x, y, W, H, seg[s][0], seg[s][1], seg[s][2], seg[s][3], color);
  }
}

void drawLargeDigit(int16_t x, int16_t y, uint8_t digit, uint16_t color) {
  drawClockDigit(x, y, digit, 0, 1, color, 0);
}
