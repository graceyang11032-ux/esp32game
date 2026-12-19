#include <Arduino.h>
#include <TFT_eSPI.h>

TFT_eSPI tft;

void setup() {
  Serial.begin(115200);
  Serial.println(F("ST7796S display diagnostic starting"));
  tft.init();
  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);
  tft.fillRect(0, 0, 480, 48, tft.color565(10, 24, 46));
  tft.fillRect(16, 70, 104, 54, TFT_RED);
  tft.fillRect(132, 70, 104, 54, TFT_GREEN);
  tft.fillRect(248, 70, 104, 54, TFT_BLUE);
  tft.fillRect(364, 70, 100, 54, TFT_YELLOW);
  tft.drawRect(8, 8, 464, 304, TFT_CYAN);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, tft.color565(10, 24, 46));
  tft.drawString("DISPLAY TEST", 240, 24, 4);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("ST7796S  /  480 x 320", 240, 165, 4);
  tft.drawString("If you can read this, TFT wiring and driver work", 240, 205, 2);
  tft.setTextDatum(TL_DATUM);
  Serial.println(F("Display diagnostic complete"));
}

void loop() {
  delay(1000);
}
