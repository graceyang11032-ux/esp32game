#pragma once
#include <Arduino.h>
#include "ChineseGlyphs.h"

namespace ChineseText {
uint32_t nextCodepoint(const char *&s) {
  const uint8_t lead = static_cast<uint8_t>(*s++);
  if (lead < 0x80) return lead;
  if ((lead & 0xE0) == 0xC0 && *s) {
    const uint8_t b = static_cast<uint8_t>(*s++);
    return ((lead & 0x1F) << 6) | (b & 0x3F);
  }
  if ((lead & 0xF0) == 0xE0 && s[0] && s[1]) {
    const uint8_t b = static_cast<uint8_t>(*s++);
    const uint8_t c = static_cast<uint8_t>(*s++);
    return ((lead & 0x0F) << 12) | ((b & 0x3F) << 6) | (c & 0x3F);
  }
  return '?';
}
int width(const char *text) {
  int w = 0;
  while (*text) w += nextCodepoint(text) < 0x80 ? 8 : 16;
  return w;
}
template <typename Display>
void draw(Display &display, int x, int y, const char *text, uint16_t color) {
  while (*text) {
    const uint32_t cp = nextCodepoint(text);
    if (cp < 0x80) {
      display.drawChar(x, y + 4, (uint8_t)cp, color, color, 1);
      x += 8;
      continue;
    }
    const ChineseGlyph *glyph = nullptr;
    for (size_t i = 0; i < CHINESE_GLYPH_COUNT; ++i) {
      if (CHINESE_GLYPHS[i].codepoint == cp) { glyph = &CHINESE_GLYPHS[i]; break; }
    }
    if (glyph) {
      for (int row = 0; row < 16; ++row) {
        const uint16_t bits = glyph->rows[row];
        int col = 0;
        while (col < 16) {
          while (col < 16 && !(bits & (0x8000u >> col))) ++col;
          const int start = col;
          while (col < 16 && (bits & (0x8000u >> col))) ++col;
          if (col > start) display.drawFastHLine(x + start, y + row, col - start, color);
        }
      }
    }
    x += 16;
  }
}
template <typename Display>
void centered(Display &display, int centerX, int y, const char *text, uint16_t color) {
  draw(display, centerX - width(text) / 2, y, text, color);
}
} // namespace ChineseText
