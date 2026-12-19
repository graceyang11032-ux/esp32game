#pragma once
#include "Arduino.h"
#include "Wire.h"
class Adafruit_SSD1306 {
public:
  Adafruit_SSD1306(int,int,WireMock*,int) {} bool begin(int,int) { return false; }
  void clearDisplay() {} void display() {} void setTextSize(int) {} void setTextColor(int) {} void setCursor(int,int) {}
  template<class... A> void print(A...) {} template<class... A> void println(A...) {}
  template<class... A> void drawChar(A...) {} template<class... A> void drawFastHLine(A...) {}
};
