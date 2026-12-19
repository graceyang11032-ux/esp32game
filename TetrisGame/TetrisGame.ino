#include <Arduino.h>
#include <Wire.h>
#include <TFT_eSPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// Hardware mapping confirmed for this project.
static constexpr uint8_t PIN_TFT_CS   = 14;
static constexpr uint8_t PIN_TFT_RST  = 22;
static constexpr uint8_t PIN_TFT_DC   = 21;
static constexpr uint8_t PIN_TFT_MOSI = 23;
static constexpr uint8_t PIN_TFT_SCK  = 18;
static constexpr uint8_t PIN_TFT_MISO = 19;

static constexpr uint8_t PIN_JOY_X    = 34;
static constexpr uint8_t PIN_JOY_Y    = 35;
static constexpr uint8_t PIN_JOY_SW   = 25;
static constexpr uint8_t PIN_BUTTON_A = 26;
static constexpr uint8_t PIN_BUTTON_B = 27;
static constexpr uint8_t PIN_BUTTON_C = 33;
static constexpr uint8_t PIN_BUZZER   = 13;
static constexpr uint8_t PIN_OLED_SDA = 32;
static constexpr uint8_t PIN_OLED_SCL = 17;

static constexpr uint8_t BOARD_W = 10;
static constexpr uint8_t BOARD_H = 20;
static constexpr uint8_t CELL = 14;
static constexpr int FIELD_X = 170;
static constexpr int FIELD_Y = 20;
static constexpr uint16_t DEBOUNCE_MS = 28;
static constexpr int JOY_DEADZONE = 850;
static constexpr uint16_t LOCK_DELAY_MS = 800;
static constexpr uint8_t MAX_LOCK_RESETS = 8;

// Set either option true if that control direction is reversed on your joystick.
static constexpr bool INVERT_JOY_X = true;
static constexpr bool JOY_Y_DOWN_IS_HIGH = false;

TFT_eSPI tft;
TFT_eSprite fieldSprite = TFT_eSprite(&tft);
bool fieldSpriteReady = false;
Adafruit_SSD1306 oled(128, 64, &Wire, -1);
bool oledReady = false;
bool sidePanelStaticDirty = true;
uint32_t shownScore = UINT32_MAX;
uint16_t shownLines = UINT16_MAX;
uint8_t shownLevel = UINT8_MAX;
uint8_t shownNextPiece = UINT8_MAX;

enum GameState : uint8_t { TITLE, PLAYING, PAUSED, GAME_OVER };
GameState gameState = TITLE;

struct DebouncedButton {
  uint8_t pin;
  bool stableHigh = true;
  bool lastRawHigh = true;
  uint32_t changedAt = 0;

  void begin(uint8_t gpio) {
    pin = gpio;
    pinMode(pin, INPUT_PULLUP);
    stableHigh = lastRawHigh = digitalRead(pin) == HIGH;
    changedAt = millis();
  }

  bool pressed() {
    const bool rawHigh = digitalRead(pin) == HIGH;
    const uint32_t now = millis();
    if (rawHigh != lastRawHigh) {
      lastRawHigh = rawHigh;
      changedAt = now;
    }
    if (rawHigh != stableHigh && now - changedAt >= DEBOUNCE_MS) {
      stableHigh = rawHigh;
      return !stableHigh;
    }
    return false;
  }
};

DebouncedButton joyButton, buttonA, buttonB, buttonC;

// Shape rows use the high bit as the left-most cell.
const uint8_t SHAPES[7][4] = {
  {0b0000, 0b1111, 0b0000, 0b0000}, // I
  {0b0110, 0b0110, 0b0000, 0b0000}, // O
  {0b0100, 0b1110, 0b0000, 0b0000}, // T
  {0b0110, 0b1100, 0b0000, 0b0000}, // S
  {0b1100, 0b0110, 0b0000, 0b0000}, // Z
  {0b1000, 0b1110, 0b0000, 0b0000}, // J
  {0b0010, 0b1110, 0b0000, 0b0000}  // L
};

uint8_t grid[BOARD_H][BOARD_W] = {};
uint16_t blockColor[8];
uint8_t piece = 0;
uint8_t nextPiece = 0;
uint8_t rotation = 0;
int8_t pieceX = 3;
int8_t pieceY = -1;
uint32_t score = 0;
uint16_t totalLines = 0;
uint8_t level = 1;
uint32_t lastFallAt = 0;
uint32_t nextHorizontalAt = 0;
uint32_t nextSoftDropAt = 0;
int joyXCenter = 2048;
int joyYCenter = 2048;
bool needsRedraw = true;
bool pieceGrounded = false;
uint32_t groundedAt = 0;
uint8_t lockResetCount = 0;

bool shapeCell(uint8_t type, uint8_t rot, int x, int y) {
  int bx = x;
  int by = y;
  switch (rot & 3) {
    case 1: bx = y;     by = 3 - x; break;
    case 2: bx = 3 - x; by = 3 - y; break;
    case 3: bx = 3 - y; by = x;     break;
    default: break;
  }
  if (bx < 0 || bx > 3 || by < 0 || by > 3) return false;
  return (SHAPES[type][by] & (0x08 >> bx)) != 0;
}

bool collides(int nx, int ny, uint8_t nr) {
  for (int y = 0; y < 4; ++y) {
    for (int x = 0; x < 4; ++x) {
      if (!shapeCell(piece, nr, x, y)) continue;
      const int gx = nx + x;
      const int gy = ny + y;
      if (gx < 0 || gx >= BOARD_W || gy >= BOARD_H) return true;
      if (gy >= 0 && grid[gy][gx] != 0) return true;
    }
  }
  return false;
}

void sound(uint16_t frequency, uint16_t duration) {
  tone(PIN_BUZZER, frequency, duration);
}

void spawnPiece() {
  piece = nextPiece;
  nextPiece = random(0, 7);
  rotation = 0;
  pieceX = 3;
  pieceY = -1;
  pieceGrounded = false;
  groundedAt = 0;
  lockResetCount = 0;
  if (collides(pieceX, pieceY, rotation)) {
    gameState = GAME_OVER;
    sound(180, 260);
  }
  lastFallAt = millis();
  needsRedraw = true;
}

void resetGame() {
  memset(grid, 0, sizeof(grid));
  score = 0;
  totalLines = 0;
  level = 1;
  nextPiece = random(0, 7);
  gameState = PLAYING;
  spawnPiece();
  sound(880, 55);
}

void moveHorizontal(int8_t dx) {
  if (gameState != PLAYING) return;
  if (!collides(pieceX + dx, pieceY, rotation)) {
    pieceX += dx;
    if (collides(pieceX, pieceY + 1, rotation)) {
      if (!pieceGrounded) {
        pieceGrounded = true;
        groundedAt = millis();
      } else if (lockResetCount < MAX_LOCK_RESETS) {
        ++lockResetCount;
        groundedAt = millis();
      }
    } else {
      pieceGrounded = false;
    }
    needsRedraw = true;
  }
}

void rotatePiece() {
  if (gameState != PLAYING) return;
  const uint8_t candidate = (rotation + 1) & 3;
  if (!collides(pieceX, pieceY, candidate)) {
    rotation = candidate;
  } else if (!collides(pieceX - 1, pieceY, candidate)) {
    --pieceX;
    rotation = candidate;
  } else if (!collides(pieceX + 1, pieceY, candidate)) {
    ++pieceX;
    rotation = candidate;
  }
  if (collides(pieceX, pieceY + 1, rotation)) {
    if (!pieceGrounded) {
      pieceGrounded = true;
      groundedAt = millis();
    } else if (lockResetCount < MAX_LOCK_RESETS) {
      ++lockResetCount;
      groundedAt = millis();
    }
  } else {
    pieceGrounded = false;
  }
  sound(680, 35);
  needsRedraw = true;
}

void clearCompletedLines() {
  uint8_t cleared = 0;
  for (int y = BOARD_H - 1; y >= 0; --y) {
    bool full = true;
    for (int x = 0; x < BOARD_W; ++x) {
      if (grid[y][x] == 0) { full = false; break; }
    }
    if (!full) continue;
    ++cleared;
    for (int yy = y; yy > 0; --yy) {
      memcpy(grid[yy], grid[yy - 1], BOARD_W);
    }
    memset(grid[0], 0, BOARD_W);
    ++y;
  }
  if (cleared == 0) return;

  static const uint16_t award[5] = {0, 100, 300, 500, 800};
  score += award[cleared] * level;
  totalLines += cleared;
  level = 1 + totalLines / 10;
  sound(cleared == 4 ? 1300 : 980, 120);
}

void lockPiece() {
  for (int y = 0; y < 4; ++y) {
    for (int x = 0; x < 4; ++x) {
      if (!shapeCell(piece, rotation, x, y)) continue;
      const int gx = pieceX + x;
      const int gy = pieceY + y;
      if (gy < 0) {
        gameState = GAME_OVER;
        sound(180, 260);
        needsRedraw = true;
        return;
      }
      if (gx >= 0 && gx < BOARD_W && gy < BOARD_H) grid[gy][gx] = piece + 1;
    }
  }
  clearCompletedLines();
  spawnPiece();
}

void stepDown(bool softDrop) {
  if (gameState != PLAYING) return;
  if (!collides(pieceX, pieceY + 1, rotation)) {
    ++pieceY;
    if (softDrop) ++score;
    pieceGrounded = false;
    needsRedraw = true;
  } else {
    if (!pieceGrounded) {
      pieceGrounded = true;
      groundedAt = millis();
    }
  }
  lastFallAt = millis();
}

void hardDrop() {
  if (gameState != PLAYING) return;
  if (pieceGrounded) {
    lockPiece();
    return;
  }
  uint8_t distance = 0;
  while (!collides(pieceX, pieceY + 1, rotation)) {
    ++pieceY;
    ++distance;
  }
  score += (uint32_t)distance * 2;
  sound(420, 45);
  pieceGrounded = true;
  groundedAt = millis();
  lockResetCount = 0;
  lastFallAt = groundedAt;
  needsRedraw = true;
}

void drawCell(int px, int py, uint16_t color) {
  if (fieldSpriteReady) {
    fieldSprite.fillRect(px + 1, py + 1, CELL - 2, CELL - 2, color);
    fieldSprite.drawFastHLine(px + 2, py + 2, CELL - 4, tft.color565(255, 255, 255));
    fieldSprite.drawFastVLine(px + 2, py + 2, CELL - 4, tft.color565(255, 255, 255));
    fieldSprite.drawFastHLine(px + 2, py + CELL - 3, CELL - 4, tft.color565(30, 40, 55));
  } else {
    px += FIELD_X;
    py += FIELD_Y;
    tft.fillRect(px + 1, py + 1, CELL - 2, CELL - 2, color);
    tft.drawFastHLine(px + 2, py + 2, CELL - 4, tft.color565(255, 255, 255));
    tft.drawFastVLine(px + 2, py + 2, CELL - 4, tft.color565(255, 255, 255));
    tft.drawFastHLine(px + 2, py + CELL - 3, CELL - 4, tft.color565(30, 40, 55));
  }
}

void drawPreview() {
  const int x0 = 345;
  const int y0 = 114;
  const int c = 13;
  for (int y = 0; y < 4; ++y) {
    for (int x = 0; x < 4; ++x) {
      if (shapeCell(nextPiece, 0, x, y)) {
        tft.fillRoundRect(x0 + x * c, y0 + y * c, c - 1, c - 1, 2, blockColor[nextPiece + 1]);
      }
    }
  }
}

void drawSidePanel() {
  const uint16_t panelBg = tft.color565(15, 27, 45);
  if (sidePanelStaticDirty) {
    tft.fillRoundRect(8, 10, 150, 300, 8, panelBg);
    tft.drawRoundRect(8, 10, 150, 300, 8, tft.color565(50, 86, 122));
    tft.setTextColor(TFT_CYAN, panelBg);
    tft.drawString("SPACE BLOCKS", 18, 22, 2);
    tft.setTextColor(TFT_WHITE, panelBg);
    tft.drawString("SCORE", 20, 72, 2);
    tft.drawString("LINES", 20, 158, 2);
    tft.drawString("LEVEL", 20, 238, 2);

    tft.fillRoundRect(322, 10, 150, 300, 8, panelBg);
    tft.drawRoundRect(322, 10, 150, 300, 8, tft.color565(50, 86, 122));
    tft.setTextColor(TFT_YELLOW, panelBg);
    tft.drawString("NEXT", 337, 24, 4);
    tft.setTextColor(TFT_LIGHTGREY, panelBg);
    tft.drawString("A: PAUSE", 337, 190, 2);
    tft.drawString("B: DROP/LOCK", 337, 216, 2);
    tft.drawString("C: ROTATE", 337, 242, 2);

    sidePanelStaticDirty = false;
    shownScore = UINT32_MAX;
    shownLines = UINT16_MAX;
    shownLevel = UINT8_MAX;
    shownNextPiece = UINT8_MAX;
  }

  tft.setTextColor(TFT_WHITE, panelBg);
  if (shownScore != score) {
    tft.fillRect(18, 94, 132, 44, panelBg);
    tft.drawNumber(score, 20, 95, 4);
    shownScore = score;
  }
  if (shownLines != totalLines) {
    tft.fillRect(18, 180, 132, 44, panelBg);
    tft.drawNumber(totalLines, 20, 181, 4);
    shownLines = totalLines;
  }
  if (shownLevel != level) {
    tft.fillRect(18, 260, 132, 44, panelBg);
    tft.drawNumber(level, 20, 261, 4);
    shownLevel = level;
  }
  if (shownNextPiece != nextPiece) {
    tft.fillRect(337, 96, 74, 78, panelBg);
    drawPreview();
    shownNextPiece = nextPiece;
  }
}

void drawField() {
  const uint16_t fieldBg = tft.color565(8, 14, 24);
  if (fieldSpriteReady) fieldSprite.fillSprite(fieldBg);
  else tft.fillRect(FIELD_X, FIELD_Y, BOARD_W * CELL, BOARD_H * CELL, fieldBg);

  for (uint8_t y = 0; y < BOARD_H; ++y) {
    for (uint8_t x = 0; x < BOARD_W; ++x) {
      const int px = x * CELL;
      const int py = y * CELL;
      if (grid[y][x]) drawCell(px, py, blockColor[grid[y][x]]);
      else if (fieldSpriteReady) fieldSprite.drawRect(px, py, CELL, CELL, tft.color565(23, 35, 50));
      else tft.drawRect(FIELD_X + px, FIELD_Y + py, CELL, CELL, tft.color565(23, 35, 50));
    }
  }
  if (gameState == PLAYING || gameState == PAUSED) {
    for (int y = 0; y < 4; ++y) {
      for (int x = 0; x < 4; ++x) {
        if (!shapeCell(piece, rotation, x, y)) continue;
        const int gx = pieceX + x;
        const int gy = pieceY + y;
        if (gx >= 0 && gx < BOARD_W && gy >= 0 && gy < BOARD_H) {
          drawCell(gx * CELL, gy * CELL, blockColor[piece + 1]);
        }
      }
    }
  }

  if (fieldSpriteReady) fieldSprite.pushSprite(FIELD_X, FIELD_Y);
  tft.drawRect(FIELD_X - 1, FIELD_Y - 1, BOARD_W * CELL + 2, BOARD_H * CELL + 2, tft.color565(105, 142, 177));
}

void drawOverlay(const char *top, const char *bottom) {
  tft.fillRoundRect(80, 124, 320, 72, 8, tft.color565(7, 15, 28));
  tft.drawRoundRect(80, 124, 320, 72, 8, TFT_CYAN);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, tft.color565(7, 15, 28));
  tft.drawString(top, 240, 148, 4);
  tft.setTextColor(TFT_YELLOW, tft.color565(7, 15, 28));
  tft.drawString(bottom, 240, 177, 2);
  tft.setTextDatum(TL_DATUM);
}

void updateOled() {
  if (!oledReady) return;
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(1);
  oled.setCursor(0, 0);
  oled.println(F("ESP32 TETRIS"));
  oled.println(F("------------"));
  oled.print(F("Score: ")); oled.println(score);
  oled.print(F("Lines: ")); oled.println(totalLines);
  oled.print(F("Level: ")); oled.println(level);
  oled.println();
  switch (gameState) {
    case TITLE:    oled.println(F("Press A to start")); break;
    case PLAYING:  oled.println(F("Playing")); break;
    case PAUSED:   oled.println(F("Paused")); break;
    case GAME_OVER:oled.println(F("Game over - A")); break;
  }
  oled.display();
}

void drawGame() {
  static bool firstDraw = true;
  static GameState lastDrawnState = TITLE;
  if (firstDraw || gameState != lastDrawnState) {
    tft.fillScreen(TFT_BLACK);
    sidePanelStaticDirty = true;
    firstDraw = false;
    lastDrawnState = gameState;
  }
  drawSidePanel();
  drawField();
  if (gameState == TITLE) {
    drawOverlay("TETRIS", "Press A to start");
  } else if (gameState == PAUSED) {
    drawOverlay("PAUSED", "Press A to continue");
  } else if (gameState == GAME_OVER) {
    drawOverlay("GAME OVER", "Press A to play again");
  }
  updateOled();
  needsRedraw = false;
}

void handleControls() {
  const bool startPressed = buttonA.pressed();
  const bool rotatePressed = joyButton.pressed() || buttonC.pressed();
  const bool dropPressed = buttonB.pressed();

  if (startPressed) {
    if (gameState == TITLE || gameState == GAME_OVER) resetGame();
    else if (gameState == PLAYING) gameState = PAUSED;
    else if (gameState == PAUSED) { gameState = PLAYING; lastFallAt = millis(); }
    needsRedraw = true;
  }

  if (gameState != PLAYING) return;
  if (rotatePressed) rotatePiece();
  if (dropPressed) hardDrop();

  const uint32_t now = millis();
  int dx = analogRead(PIN_JOY_X) - joyXCenter;
  if (INVERT_JOY_X) dx = -dx;
  int direction = 0;
  if (dx < -JOY_DEADZONE) direction = -1;
  else if (dx > JOY_DEADZONE) direction = 1;
  if (direction != 0 && now >= nextHorizontalAt) {
    moveHorizontal(direction);
    nextHorizontalAt = now + 155;
  }

  const int dy = analogRead(PIN_JOY_Y) - joyYCenter;
  const bool down = JOY_Y_DOWN_IS_HIGH ? dy > JOY_DEADZONE : dy < -JOY_DEADZONE;
  if (down && now >= nextSoftDropAt) {
    stepDown(true);
    nextSoftDropAt = now + 75;
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BUZZER, OUTPUT);
  joyButton.begin(PIN_JOY_SW);
  buttonA.begin(PIN_BUTTON_A);
  buttonB.begin(PIN_BUTTON_B);
  buttonC.begin(PIN_BUTTON_C);
  analogReadResolution(12);
  uint32_t sumX = 0;
  uint32_t sumY = 0;
  for (uint8_t i = 0; i < 32; ++i) {
    sumX += analogRead(PIN_JOY_X);
    sumY += analogRead(PIN_JOY_Y);
    delay(3);
  }
  joyXCenter = sumX / 32;
  joyYCenter = sumY / 32;
  randomSeed((uint32_t)esp_random());

  tft.init();
  tft.setRotation(1);  // Landscape 480 x 320.
  tft.setTextDatum(TL_DATUM);
  fieldSprite.setColorDepth(16);
  fieldSpriteReady = fieldSprite.createSprite(BOARD_W * CELL, BOARD_H * CELL);
  if (!fieldSpriteReady) Serial.println(F("Field sprite allocation failed; using direct TFT drawing."));
  blockColor[1] = tft.color565(28, 194, 220);  // I
  blockColor[2] = tft.color565(244, 202, 61);  // O
  blockColor[3] = tft.color565(168, 91, 220);  // T
  blockColor[4] = tft.color565(78, 202, 115);  // S
  blockColor[5] = tft.color565(237, 78, 91);   // Z
  blockColor[6] = tft.color565(67, 123, 230);  // J
  blockColor[7] = tft.color565(241, 148, 54);  // L
  tft.fillScreen(TFT_BLACK);

  Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL);
  Wire.setClock(400000);
  oledReady = oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  if (oledReady) {
    oled.clearDisplay();
    oled.display();
  }

  nextPiece = random(0, 7);
  gameState = TITLE;
  updateOled();
  needsRedraw = true;
  Serial.printf("Joystick center X=%d Y=%d\n", joyXCenter, joyYCenter);
  Serial.println(F("ESP32 Tetris ready. A=start/pause, C=rotate."));
}

void loop() {
  handleControls();
  const uint32_t now = millis();

  if (gameState == PLAYING) {
    const uint8_t speedStep = (level > 13) ? 12 : (level - 1);
    uint16_t fallMs = 760 - speedStep * 48;
    if (fallMs < 180) fallMs = 180;
    if (pieceGrounded) {
      if (now - groundedAt >= LOCK_DELAY_MS) lockPiece();
    } else if (now - lastFallAt >= fallMs) {
      stepDown(false);
    }
  }

  if (needsRedraw) drawGame();
  delay(2);
}


