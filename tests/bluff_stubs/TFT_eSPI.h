#pragma once
#include "Arduino.h"
class TFT_eSPI {
public:
  void init() {} void setRotation(int) {} uint16_t color565(int r,int g,int b) { return uint16_t(((r&248)<<8)|((g&252)<<3)|(b>>3)); }
  template<class... A> void fillRoundRect(A...) {} template<class... A> void drawRoundRect(A...) {}
  template<class... A> void drawRect(A...) {} template<class... A> void drawFastHLine(A...) {}
  template<class... A> void drawFastVLine(A...) {} template<class... A> void fillRect(A...) {}
  template<class... A> void fillScreen(A...) {} template<class... A> void setTextColor(A...) {}
  template<class... A> void setTextDatum(A...) {} template<class... A> void drawString(A...) {}
  template<class... A> void drawNumber(A...) {}
  template<class... A> void drawChar(A...) {}
  template<class... A> void drawPixel(A...) {} template<class... A> void drawCircle(A...) {}
  template<class... A> void fillCircle(A...) {} template<class... A> void fillTriangle(A...) {}
};
class TFT_eSprite : public TFT_eSPI {
public:
  explicit TFT_eSprite(TFT_eSPI*) {}
  void setColorDepth(int) {}
  void* createSprite(int,int) { return this; }
  void fillSprite(int) {}
  void pushSprite(int,int) {}
};
