#ifndef VN_FONT_H
#define VN_FONT_H

#include <stdint.h>

#define VN_FONT_INVALID 0xFF

// Font co chieu cao <= 16 hang: vua o hien thi 16 hang (chay chu, font dong ho thu nho)
// Font cao hon (> 16 hang) chi dung cho dong ho Gio:Phut (o 11x19).
#define VN_FONT_SMALL_HEIGHT 16

// Chieu cao toi thieu de mot font tieng Viet duoc phep dung cho Gio:Phut
// (cac font nho hon 16 hang bi loai khoi tuy chon font cua Gio:Phut)
#define VN_FONT_CLOCK_MIN_HEIGHT 16

// --- Chon font (rut gon tu IOT47 FontMaker: 5 font nho cho chay chu + 17 font lon cho Gio:Phut) ---
uint8_t vnFontGetFontCount(void);
const char *vnFontGetFontName(uint8_t fontIdx);
uint8_t vnFontFindFont(const char *name); // tra ve chi so font hoac VN_FONT_INVALID
bool vnFontSetFont(uint8_t fontIdx);      // true neu chi so hop le
uint8_t vnFontGetFont(void);
uint8_t vnFontGetFontHeight(void);        // so hang cao nhat ma font chiem (1..32)

// Decode 1 UTF-8 character to IOT47 font index; sets char_offset to byte length (1..4)
uint8_t vnFontGetAddr(const unsigned char *utf8_char, uint8_t *char_offset);

// Get pixel width / height / top offset of a single font index
uint8_t vnFontGetCharWidth(uint8_t idx);
uint8_t vnFontGetCharHeight(uint8_t idx);
uint8_t vnFontGetCharTop(uint8_t idx);

// Read pixel at (x, y) of a glyph; y is the absolute row inside the font cell (0..31)
uint16_t vnFontReadPixel(int x, int y, uint8_t idx);

// Total pixel width of a UTF-8 Vietnamese string at given scale (1 or 2)
int16_t vnFontGetStringWidth(const char *s, uint8_t scale);

// --- Bien the theo chi so font (dung khi ve nhieu font cung luc) ---
uint8_t vnFontGetFontHeightAt(uint8_t fontIdx);
uint8_t vnFontGetCharWidthAt(uint8_t fontIdx, uint8_t idx);
uint8_t vnFontGetCharHeightAt(uint8_t fontIdx, uint8_t idx);
uint8_t vnFontGetCharTopAt(uint8_t fontIdx, uint8_t idx);
uint16_t vnFontReadPixelAt(uint8_t fontIdx, int x, int y, uint8_t idx);
int16_t vnFontGetStringWidthAt(uint8_t fontIdx, const char *s, uint8_t scale);

#endif // VN_FONT_H
