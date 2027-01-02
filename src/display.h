#ifndef DISPLAY_H
#define DISPLAY_H

#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
#include <stdint.h>

// Global variables
extern MatrixPanel_I2S_DMA *dma_display;
extern uint8_t globalHue;
extern uint16_t panelWidth;
extern uint16_t panelHeight;

// Initialize display with panelSize: 0 = 64x32 (P5), 1 = 128x64 (P2.5)
void initDisplay(uint8_t panelSize = 0);

// Color conversion utility
uint16_t hsvToRgb565(uint8_t hue, uint8_t sat, uint8_t val);

// Custom Vietnamese character drawing functions (supports scale=1 or 2)
void drawThu(int16_t x, int16_t y, uint16_t color, uint8_t scale = 1);
void drawACircumflexDotBelow(int16_t x, int16_t y, uint16_t color, uint8_t scale = 1);

// Weather icon drawing functions (supports scale=1 or 2)
void drawOutdoorIcon(int16_t x, int16_t y, uint16_t color, uint8_t scale = 1);
void drawIndoorIcon(int16_t x, int16_t y, uint16_t color, uint8_t scale = 1);

// Clock digit styles. Designed on an 11x19 grid, stretched to a cellW x cellH cell
// (panel units of 64x32, multiplied by `scale` for 128x64).
// vnFontId: chi so font tieng Viet trong vn_font, chi dung cho fontId = 5
// (chu so duoc phong/thu cho cao dung cellH).
#define CLOCK_CELL_W 13
#define CLOCK_CELL_H 21
void drawClockDigit(int16_t x, int16_t y, uint8_t digit, uint8_t fontId, uint8_t scale, uint16_t color,
                    uint8_t vnFontId, uint8_t cellW = 11, uint8_t cellH = 19);
void drawLargeDigit(int16_t x, int16_t y, uint8_t digit, uint16_t color);

// Display brightness control
void setDisplayBrightness(uint8_t brightness); // Set brightness 10-100%

#endif
