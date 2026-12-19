#include <Arduino.h>
#include <Wire.h>
#include <TFT_eSPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "../GameConsole/TetrisModule.h"
#include <cassert>
#include <cstdio>

using namespace TetrisGame;

int main() {
  mockAnalog.state[34] = 2048;
  mockAnalog.state[35] = 2048;
  begin();
  resetGame();
  const int startY = pieceY;
  mockAnalog.state[35] = 400;
  for (int i = 0; i < 100; ++i) tick();
  assert(pieceY >= startY + 2 && score >= 2);

  resetGame();
  nextSoftDropAt = 0;
  const int upStartY = pieceY;
  mockAnalog.state[35] = 3800;
  for (int i = 0; i < 100; ++i) tick();
  assert(score == 0 && pieceY == upStartY);

  mockAnalog.state[35] = 2048;
  hardDrop();
  assert(pieceGrounded && collides(pieceX, pieceY + 1, rotation));
  const int landedY = pieceY;
  moveHorizontal(-1);
  assert(pieceY == landedY);
  puts("PASS: down soft drop, up ignored and B hard-drop landing adjustment");
}
