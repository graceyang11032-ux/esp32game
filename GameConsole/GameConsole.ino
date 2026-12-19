#include <Arduino.h>
#include <Wire.h>
#include <TFT_eSPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#include "TetrisModule.h"
#include "MarioModule.h"
#include "BluffModule.h"

static constexpr uint8_t PIN_JOY_X = 34;
static constexpr uint8_t PIN_JOY_Y = 35;
static constexpr uint8_t PIN_JOY_SW = 25;
static constexpr uint8_t PIN_BUTTON_A = 26;
static constexpr uint8_t PIN_BUTTON_B = 27;
static constexpr uint8_t PIN_BUTTON_C = 33;
static constexpr uint8_t PIN_OLED_SDA = 32;
static constexpr uint8_t PIN_OLED_SCL = 17;
static constexpr int MENU_DEADZONE = 850;
static constexpr uint16_t BUTTON_DEBOUNCE_MS = 28;

TFT_eSPI menuTft;
Adafruit_SSD1306 menuOled(128, 64, &Wire, -1);
bool menuOledReady = false;

struct MenuButton {
  uint8_t pin = 0;
  bool stableHigh = true;
  bool rawHigh = true;
  uint32_t changedAt = 0;
  void begin(uint8_t gpio) {
    pin = gpio;
    pinMode(pin, INPUT_PULLUP);
    stableHigh = rawHigh = digitalRead(pin) == HIGH;
    changedAt = millis();
  }
  bool pressed() {
    const bool raw = digitalRead(pin) == HIGH;
    const uint32_t now = millis();
    if (raw != rawHigh) { rawHigh = raw; changedAt = now; }
    if (raw != stableHigh && now - changedAt >= BUTTON_DEBOUNCE_MS) {
      stableHigh = raw;
      return !stableHigh;
    }
    return false;
  }
};

MenuButton menuJoy, menuA, menuB, menuC;
uint8_t selectedGame = 0; // 0 = Tetris, 1 = Super Mario, 2 = Bluff
int joystickYCenter = 2048;
bool menuAxisArmed = true;
bool menuDirty = true;
bool gameSelected = false;

void drawMenu() {
  const uint16_t bg = menuTft.color565(8, 17, 34);
  const uint16_t card = menuTft.color565(20, 39, 66);
  menuTft.fillScreen(bg);
  menuTft.setTextDatum(MC_DATUM);
  menuTft.setTextColor(TFT_CYAN, bg);
  menuTft.drawString("ESP32 GAME BOX", 240, 31, 4);
  menuTft.setTextColor(TFT_WHITE, bg);
  menuTft.drawString("SELECT A GAME", 240, 65, 2);

  const char *gameNames[] = {"1. TETRIS", "2. SUPER MARIO", "3. BLUFF"};
  const int y0 = 83;
  for (uint8_t i = 0; i < 3; ++i) {
    const int y = y0 + i * 54;
    const uint16_t panel = (selectedGame == i) ? menuTft.color565(28, 94, 123) : card;
    menuTft.fillRoundRect(86, y, 308, 46, 8, panel);
    menuTft.drawRoundRect(86, y, 308, 46, 8,
                          (selectedGame == i) ? TFT_YELLOW : menuTft.color565(64, 91, 121));
    menuTft.setTextColor((selectedGame == i) ? TFT_YELLOW : TFT_WHITE, panel);
    if (i == 2) {
      ChineseText::centered(menuTft, 240, y + 15, "3. 撲克牌吹牛", (selectedGame == i) ? TFT_YELLOW : TFT_WHITE);
    } else {
      menuTft.drawString(gameNames[i], 240, y + 23, 4);
    }
  }
  menuTft.setTextColor(TFT_LIGHTGREY, bg);
  menuTft.drawString("Joystick UP / DOWN to choose", 240, 265, 2);
  menuTft.drawString("Press stick, A, B or C to start", 240, 291, 2);
  menuTft.setTextDatum(TL_DATUM);

  if (menuOledReady) {
    menuOled.clearDisplay();
    menuOled.setTextColor(SSD1306_WHITE);
    menuOled.setTextSize(1);
    menuOled.setCursor(0, 0);
    menuOled.println(F("ESP32 GAME BOX"));
    menuOled.println(F("--------------"));
    menuOled.println(selectedGame == 0 ? F("> 1 Tetris") : F("  1 Tetris"));
    menuOled.println(selectedGame == 1 ? F("> 2 Mario") : F("  2 Mario"));
    ChineseText::draw(menuOled, 0, 32, selectedGame == 2 ? "> 3 吹牛" : "  3 吹牛", SSD1306_WHITE);
    menuOled.setCursor(0, 48);
    menuOled.println(F("Move stick"));
    menuOled.println(F("Press any key"));
    menuOled.display();
  }
  menuDirty = false;
}

void launchSelectedGame() {
  gameSelected = true;
  Serial.println(selectedGame == 0 ? F("Launching Tetris") :
                 selectedGame == 1 ? F("Launching Super Mario") : F("Launching Bluff"));
  if (selectedGame == 0) {
    TetrisGame::begin();
    TetrisGame::resetGame();
  } else if (selectedGame == 1) {
    MarioGame::begin();
    MarioGame::startPlatformer();
  } else {
    BluffGame::begin();
    BluffGame::joyYCenter = joystickYCenter;
  }
}

void setup() {
  Serial.begin(115200);
  menuJoy.begin(PIN_JOY_SW);
  menuA.begin(PIN_BUTTON_A);
  menuB.begin(PIN_BUTTON_B);
  menuC.begin(PIN_BUTTON_C);
  analogReadResolution(12);

  uint32_t sumY = 0;
  for (uint8_t i = 0; i < 32; ++i) {
    sumY += analogRead(PIN_JOY_Y);
    delay(3);
  }
  joystickYCenter = sumY / 32;

  menuTft.init();
  menuTft.setRotation(1);
  Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL);
  Wire.setClock(400000);
  menuOledReady = menuOled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  if (menuOledReady) menuOled.clearDisplay();
  drawMenu();
  Serial.printf("Game selector ready. Joystick Y center=%d\n", joystickYCenter);
}

void loop() {
  if (gameSelected) {
    if (selectedGame == 0) TetrisGame::tick();
    else if (selectedGame == 1) MarioGame::tick();
    else BluffGame::tick();
    return;
  }

  // A serial key is useful for testing when the physical controls are not connected.
  while (Serial.available()) {
    const char key = (char)Serial.read();
    if (key >= '1' && key <= '3') {
      selectedGame = (uint8_t)(key - '1');
      launchSelectedGame();
      return;
    }
  }

  const int dy = analogRead(PIN_JOY_Y) - joystickYCenter;
  const bool up = dy < -MENU_DEADZONE;
  const bool down = dy > MENU_DEADZONE;
  if (!up && !down) menuAxisArmed = true;
  if (menuAxisArmed && (up || down)) {
    if (up && selectedGame > 0) --selectedGame;
    if (down && selectedGame < 2) ++selectedGame;
    menuAxisArmed = false;
    menuDirty = true;
  }

  const bool choose = menuJoy.pressed() || menuA.pressed() || menuB.pressed() || menuC.pressed();
  if (choose) launchSelectedGame();
  else if (menuDirty) drawMenu();
  delay(2);
}
