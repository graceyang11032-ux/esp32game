#include <Arduino.h>
#include <Wire.h>
#include <TFT_eSPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "../MarioSprite.h"

// Same confirmed wiring as TetrisGame.ino.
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

static constexpr bool INVERT_JOY_X = true;
static constexpr bool JOY_Y_UP_IS_LOW = false; // Physical down reads below centre on this controller.
static constexpr int JOY_DEADZONE = 900;
static constexpr int TILE = 16;
static constexpr int VIEW_W = 480;
static constexpr int VIEW_H = 200;
static constexpr int SCENE_BUFFER_W = 240;
static constexpr int HUD_H = 36;
static constexpr int FOOTER_Y = 252;
static constexpr uint16_t FRAME_INTERVAL_MS = 55;
static constexpr int PLAYER_W = MARIO_HERO_W;
static constexpr int PLAYER_H = MARIO_HERO_H;
static constexpr int WORLD_COLS = 160;
static constexpr int WORLD_W = WORLD_COLS * TILE;
static constexpr int GROUND_ROW = 12;

TFT_eSPI tft;
TFT_eSprite scene = TFT_eSprite(&tft);
bool sceneReady = false;
Adafruit_SSD1306 oled(128, 64, &Wire, -1);
bool oledReady = false;
TFT_eSPI *canvas = &tft;
int canvasXOffset = 0;
int canvasYOffset = HUD_H;

enum GameState : uint8_t { TITLE, RUNNING, PAUSED, GAME_OVER, LEVEL_CLEAR };
GameState state = TITLE;

struct Button {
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
    const bool r = digitalRead(pin) == HIGH;
    const uint32_t now = millis();
    if (r != rawHigh) { rawHigh = r; changedAt = now; }
    if (r != stableHigh && now - changedAt >= 28) {
      stableHigh = r;
      return !stableHigh;
    }
    return false;
  }
  bool down() const { return !stableHigh; }
};

Button joySwitch, buttonA, buttonB, buttonC;

struct Player {
  float x = 40;
  float y = 0;
  float vx = 0;
  float vy = 0;
  bool onGround = false;
  bool big = false;
  bool growthPending = false;
  bool propeller = false;
  bool flightUsed = false;
  uint32_t invulnerableUntil = 0;
};
Player hero;
int playerWidth() { return hero.big ? MARIO_BIG_W : PLAYER_W; }
int playerHeight() { return hero.big ? MARIO_BIG_H : PLAYER_H; }

struct Coin {
  int16_t x;
  int16_t y;
  bool taken;
};

void drawCoin(const Coin &coin, int sx, uint32_t now);

struct Enemy {
  float x;
  float y;
  float minX;
  float maxX;
  float speed;
  int8_t direction;
  bool alive;
};

void drawEnemy(const Enemy &e, int sx, bool flying);

const Coin COIN_START[] = {
  {176, 158, false}, {208, 142, false}, {240, 158, false},
  {392, 142, false}, {424, 126, false}, {456, 142, false},
  {680, 158, false}, {712, 142, false}, {744, 126, false},
  {1000, 142, false}, {1032, 126, false}, {1064, 142, false},
  {1296, 158, false}, {1328, 142, false}, {1360, 126, false},
  {1656, 142, false}, {1688, 126, false}, {1720, 142, false},
  {2032, 158, false}, {2064, 142, false}, {2096, 126, false},
  {2320, 142, false}, {2352, 126, false}, {2384, 142, false},
  {96, 128, false}, {120, 112, false}, {336, 96, false},
  {584, 112, false}, {616, 96, false}, {800, 114, false},
  {1088, 102, false}, {1376, 112, false}, {1568, 110, false},
  {1856, 108, false}, {1984, 96, false}, {2288, 110, false}
};
static constexpr uint8_t COIN_COUNT = sizeof(COIN_START) / sizeof(COIN_START[0]);
Coin coins[COIN_COUNT];
// Three underground rooms use their own collectable coins, kept after exit.
const Coin BONUS_COIN_START[] = {
  {56,158,false}, {84,142,false}, {112,126,false}, {144,110,false},
  {176,126,false}, {208,142,false}, {240,158,false}, {272,142,false},
  {304,126,false}, {336,110,false}, {368,126,false}, {400,142,false}
};
static constexpr uint8_t BONUS_COIN_COUNT = sizeof(BONUS_COIN_START) / sizeof(BONUS_COIN_START[0]);
bool bonusCoinTaken[3][BONUS_COIN_COUNT] = {};
bool inBonusRoom = false;
uint8_t bonusRoom = 0;
uint8_t returnPipe = 0;
static constexpr int BONUS_EXIT_COL = 26;
static constexpr int BONUS_WIDTH = VIEW_W;

const Enemy ENEMY_START[] = {
  {520, GROUND_ROW * TILE - 16, 488, 592, 42, 1, true},
  {904, GROUND_ROW * TILE - 16, 856, 952, 48, -1, true},
  {1224, GROUND_ROW * TILE - 16, 1184, 1296, 54, 1, true},
  {1664, GROUND_ROW * TILE - 16, 1600, 1712, 58, -1, true},
  {2144, GROUND_ROW * TILE - 16, 2080, 2208, 62, 1, true},
  {300, GROUND_ROW * TILE - 16, 280, 330, 34, 1, true},
  {1104, GROUND_ROW * TILE - 16, 1072, 1152, 46, -1, true},
  {1880, GROUND_ROW * TILE - 16, 1840, 1920, 50, 1, true},
  {640, 176, 624, 704, 56, 1, true},
  {1168, 176, 1152, 1200, 64, -1, true},
  {1816, 176, 1808, 1850, 65, 1, true},
  {2420, 176, 2400, 2460, 72, -1, true},
  {400, 125, 380, 480, 46, 1, true},
  {704, 125, 656, 736, 52, -1, true},
  {1200, 125, 1152, 1240, 55, 1, true},
  {1580, 125, 1536, 1640, 58, -1, true},
  {1920, 125, 1872, 1984, 61, 1, true},
  {2250, 125, 2208, 2330, 64, -1, true}
};
static constexpr uint8_t FLYING_ENEMY_START = 12;
static constexpr uint8_t ENEMY_COUNT = sizeof(ENEMY_START) / sizeof(ENEMY_START[0]);
Enemy enemies[ENEMY_COUNT];

// The final arena is on solid ground, beyond the last raised platform.
static constexpr int BOSS_W = 32;
static constexpr int BOSS_H = 30;
static constexpr float BOSS_MIN_X = 2460;
static constexpr float BOSS_MAX_X = 2510;
static constexpr uint8_t BOSS_MAX_HEALTH = 3;
struct Boss {
  float x = 2490;
  float y = GROUND_ROW * TILE - BOSS_H;
  int8_t direction = -1;
  uint8_t health = BOSS_MAX_HEALTH;
  uint32_t invulnerableUntil = 0;
  bool alive = true;
};
Boss boss;

// Question blocks are positioned above clear ground, with room to jump.
struct QuestionBlock { int16_t x; int8_t y; };
const QuestionBlock QUESTION_BLOCKS[] = {
  {5, 7}, {38, 7}, {55, 7}, {84, 7}, {97, 7}, {114, 7}, {143, 7},
  {3, 7}, {27, 7}, {53, 7}, {76, 7}, {86, 7}, {127, 7}, {142, 7}
};
static constexpr uint8_t QUESTION_COUNT = sizeof(QUESTION_BLOCKS) / sizeof(QUESTION_BLOCKS[0]);
bool questionUsed[QUESTION_COUNT] = {};
struct PowerUp { float x; float y; float vx; float vy; bool active; bool propeller = false; };
void drawPowerUp(const PowerUp &item, int sx);
PowerUp powerUps[QUESTION_COUNT] = {};
uint32_t rewardNoticeUntil = 0;
bool rewardWasExtraLife = false;
bool rewardIsTreasure = false;
bool rewardIsPropeller = false;
struct Treasure { int16_t x; int16_t y; bool taken; };
const Treasure TREASURE_START[] = {
  {448,174,false}, {848,174,false}, {1120,174,false}, {1376,174,false},
  {1808,174,false}, {2096,174,false}, {2448,174,false}
};
static constexpr uint8_t TREASURE_COUNT = sizeof(TREASURE_START) / sizeof(TREASURE_START[0]);
Treasure treasures[TREASURE_COUNT];
bool bonusChestTaken[3] = {};
uint32_t warpNoticeUntil = 0;

int questionBlockIndex(int tx, int ty) {
  for (uint8_t i = 0; i < QUESTION_COUNT; ++i)
    if (QUESTION_BLOCKS[i].x == tx && QUESTION_BLOCKS[i].y == ty) return i;
  return -1;
}

uint32_t score = 0;
uint8_t lives = 3;
uint8_t coinCount = 0;
int joyXCenter = 2048;
int joyYCenter = 2048;
float cameraX = 0;
float checkpointX = 40;
uint32_t lastPhysicsAt = 0;
uint32_t lastFrameAt = 0;
uint32_t lastOledAt = 0;
uint8_t animationFrame = 0;
bool sceneDirty = true;
bool hudInitialized = false;
uint32_t hudScore = UINT32_MAX;
uint8_t hudCoins = UINT8_MAX;
uint8_t hudLives = UINT8_MAX;
bool hudRunning = false;

bool inPit(int tx) {
  if (inBonusRoom) return false;
  return (tx >= 22 && tx <= 25) || (tx >= 47 && tx <= 51) ||
         (tx >= 78 && tx <= 81) || (tx >= 108 && tx <= 112) ||
         (tx >= 137 && tx <= 140);
}

const int16_t PIPE_COLUMNS[] = {15, 36, 64, 95, 123, 145};
void beep(uint16_t hz, uint16_t ms);
bool isPipeTile(int tx, int ty) {
  if (ty != GROUND_ROW - 1 && ty != GROUND_ROW - 2) return false;
  if (inBonusRoom) return tx == BONUS_EXIT_COL || tx == BONUS_EXIT_COL + 1;
  for (uint8_t i = 0; i < sizeof(PIPE_COLUMNS) / sizeof(PIPE_COLUMNS[0]); ++i)
    if (tx == PIPE_COLUMNS[i] || tx == PIPE_COLUMNS[i] + 1) return true;
  return false;
}

int pipeAtHero() {
  const float feet = hero.y + playerHeight();
  const float pipeTop = (GROUND_ROW - 2) * TILE;
  if (fabsf(feet - pipeTop) > 4.0f || hero.vy < -5.0f) return -1;
  const int count = inBonusRoom ? 1 : sizeof(PIPE_COLUMNS) / sizeof(PIPE_COLUMNS[0]);
  for (int i = 0; i < count; ++i) {
    const int start = (inBonusRoom ? BONUS_EXIT_COL : PIPE_COLUMNS[i]) * TILE;
    if (hero.x + playerWidth() > start + 3 && hero.x < start + 2 * TILE - 3) return i;
  }
  return -1;
}

// A pressed joystick can enter from the ground alongside the pipe as well.
int pipeNearHero() {
  const float feet = hero.y + playerHeight();
  if (feet < (GROUND_ROW - 2) * TILE - 32 || feet > GROUND_ROW * TILE + 8) return -1;
  const int count = inBonusRoom ? 1 : sizeof(PIPE_COLUMNS) / sizeof(PIPE_COLUMNS[0]);
  for (int i = 0; i < count; ++i) {
    const int start = (inBonusRoom ? BONUS_EXIT_COL : PIPE_COLUMNS[i]) * TILE;
    if (hero.x + playerWidth() >= start - 12 && hero.x <= start + 2 * TILE + 12) return i;
  }
  return -1;
}

bool tryEnterPipe(int requestedPipe = -1) {
  const int i = requestedPipe >= 0 ? requestedPipe : pipeAtHero();
  if (i < 0) return false;
  const float pipeTop = (GROUND_ROW - 2) * TILE;
  {
    if (!inBonusRoom) {
      returnPipe = i;
      bonusRoom = i / 2;
      inBonusRoom = true;
      hero.x = 24;
      hero.y = GROUND_ROW * TILE - playerHeight();
      cameraX = 0;
    } else {
      inBonusRoom = false;
      hero.x = PIPE_COLUMNS[returnPipe] * TILE + (2 * TILE - playerWidth()) / 2.0f;
      hero.y = pipeTop - playerHeight();
      cameraX = constrain(hero.x - 145, 0.0f, (float)(WORLD_W - VIEW_W));
    }
    hero.vx = hero.vy = 0;
    hero.onGround = true;
    hero.flightUsed = false;
    hero.invulnerableUntil = millis() + 1500;
    warpNoticeUntil = millis() + 1400;
    hudInitialized = false;
    beep(920, 100);
    sceneDirty = true;
    Serial.printf("Mario: %s bonus room %u\n", inBonusRoom ? "entered" : "left", bonusRoom + 1);
    return true;
  }
  return false;
}

bool solidTile(int tx, int ty) {
  if (tx < 0) return true;
  if (tx >= WORLD_COLS || ty < 0 || ty >= 14) return false;
  if (ty == GROUND_ROW) return !inPit(tx);
  if (ty > GROUND_ROW) return false;
  if (isPipeTile(tx, ty)) return true;
  if (inBonusRoom) {
    if (tx < 0 || tx >= BONUS_WIDTH / TILE) return true;
    if (bonusRoom == 0) return (ty == 10 && tx >= 7 && tx <= 9) || (ty == 9 && tx >= 16 && tx <= 18);
    if (bonusRoom == 1) return (ty == 11 && tx >= 6 && tx <= 8) || (ty == 9 && tx >= 12 && tx <= 15) || (ty == 11 && tx >= 20 && tx <= 22);
    return (ty == 10 && tx >= 5 && tx <= 7) || (ty == 8 && tx >= 11 && tx <= 13) || (ty == 10 && tx >= 18 && tx <= 21);
  }

  // Raised platforms and floating blocks.
  if (ty == 10 && tx >= 8 && tx <= 13) return true;
  if (ty == 8  && tx >= 17 && tx <= 21) return true;
  if (ty == 11 && tx >= 29 && tx <= 35) return true;
  if (ty == 8  && tx >= 40 && tx <= 46) return true;
  if (ty == 10 && tx >= 58 && tx <= 63) return true;
  if (ty == 7  && tx >= 68 && tx <= 73) return true;
  if (ty == 11 && tx >= 88 && tx <= 94) return true;
  if (ty == 8  && tx >= 100 && tx <= 106) return true;
  if (ty == 10 && tx >= 116 && tx <= 122) return true;
  if (ty == 8  && tx >= 131 && tx <= 137) return true;
  if (ty == 10 && tx >= 147 && tx <= 152) return true;

  if (questionBlockIndex(tx, ty) >= 0) return true;
  return false;
}

bool overlapsSolidSized(float x, float y, int width, int height) {
  const int left = (int)floorf(x / TILE);
  const int right = (int)floorf((x + width - 1) / TILE);
  const int top = (int)floorf(y / TILE);
  const int bottom = (int)floorf((y + height - 1) / TILE);
  for (int ty = top; ty <= bottom; ++ty)
    for (int tx = left; tx <= right; ++tx)
      if (solidTile(tx, ty)) return true;
  return false;
}
bool overlapsSolid(float x, float y) { return overlapsSolidSized(x, y, playerWidth(), playerHeight()); }

bool tryGrow() {
  if (hero.big) { hero.growthPending = false; return true; }
  const float grownY = hero.y - (MARIO_BIG_H - PLAYER_H);
  if (overlapsSolidSized(hero.x, grownY, MARIO_BIG_W, MARIO_BIG_H)) return false;
  hero.y = grownY;
  hero.big = true;
  hero.growthPending = false;
  return true;
}

bool powerUpOverlapsSolid(float x, float y) {
  const int left = (int)floorf(x / TILE);
  const int right = (int)floorf((x + 13) / TILE);
  const int top = (int)floorf(y / TILE);
  const int bottom = (int)floorf((y + 13) / TILE);
  for (int ty = top; ty <= bottom; ++ty)
    for (int tx = left; tx <= right; ++tx)
      if (solidTile(tx, ty)) return true;
  return false;
}

void beep(uint16_t hz, uint16_t ms) { tone(PIN_BUZZER, hz, ms); }

void setCanvas() {
  canvas = sceneReady ? static_cast<TFT_eSPI *>(&scene) : &tft;
  canvasXOffset = 0;
  canvasYOffset = sceneReady ? 0 : HUD_H;
}

void resetLevel() {
  memcpy(coins, COIN_START, sizeof(COIN_START));
  memcpy(enemies, ENEMY_START, sizeof(ENEMY_START));
  boss = Boss{};
  memset(questionUsed, 0, sizeof(questionUsed));
  memset(powerUps, 0, sizeof(powerUps));
  memset(bonusCoinTaken, 0, sizeof(bonusCoinTaken));
  memset(bonusChestTaken, 0, sizeof(bonusChestTaken));
  memcpy(treasures, TREASURE_START, sizeof(TREASURE_START));
  inBonusRoom = false;
  rewardNoticeUntil = 0;
  warpNoticeUntil = 0;
  score = 0;
  lives = 3;
  coinCount = 0;
  checkpointX = 40;
  hero = Player{};
  hero.x = 40;
  hero.y = GROUND_ROW * TILE - PLAYER_H;
  cameraX = 0;
  state = RUNNING;
  lastPhysicsAt = millis();
  sceneDirty = true;
  beep(880, 65);
}

void jump() {
  const bool supported = hero.onGround || (hero.vy >= 0 && overlapsSolid(hero.x, hero.y + 1.1f));
  if (state != RUNNING) return;
  if (supported) {
    hero.vy = -390;
    hero.onGround = false;
    beep(760, 50);
  } else if (hero.propeller && !hero.flightUsed) {
    hero.vy = -350;
    hero.flightUsed = true;
    beep(1250, 100);
  }
}

void respawn() {
  if (lives > 0) --lives;
  if (lives == 0) {
    state = GAME_OVER;
  } else {
    hero.big = false;
    hero.growthPending = false;
    hero.propeller = false;
    hero.flightUsed = false;
    hero.x = checkpointX;
    hero.y = GROUND_ROW * TILE - PLAYER_H;
    hero.vx = hero.vy = 0;
    hero.onGround = true;
    hero.invulnerableUntil = millis() + 1500;
    cameraX = constrain(hero.x - 120, 0.0f, (float)(WORLD_W - VIEW_W));
  }
  beep(220, 180);
  sceneDirty = true;
}

void updateCoins() {
  const float px = hero.x + playerWidth() * 0.5f;
  const float py = hero.y + playerHeight() * 0.5f;
  if (inBonusRoom) {
    for (uint8_t i = 0; i < BONUS_COIN_COUNT; ++i) {
      if (bonusCoinTaken[bonusRoom][i]) continue;
      if (fabsf(px - BONUS_COIN_START[i].x - 8) < 18 && fabsf(py - BONUS_COIN_START[i].y - 8) < 20) {
        bonusCoinTaken[bonusRoom][i] = true;
        ++coinCount; score += 20; beep(1180, 45); sceneDirty = true;
      }
    }
    return;
  }
  for (uint8_t i = 0; i < COIN_COUNT; ++i) {
    if (coins[i].taken) continue;
    const float cx = coins[i].x + 8;
    const float cy = coins[i].y + 8;
    if (fabsf(px - cx) < 18 && fabsf(py - cy) < 20) {
      coins[i].taken = true;
      ++coinCount;
      score += 10;
      beep(1180, 45);
      sceneDirty = true;
    }
  }
}

void updatePowerUps(float dt) {
  for (uint8_t i = 0; i < QUESTION_COUNT; ++i) {
    PowerUp &item = powerUps[i];
    if (!item.active) continue;
    const float nextX = item.x + item.vx * dt;
    if (!powerUpOverlapsSolid(nextX, item.y)) item.x = nextX;
    else item.vx = -item.vx;
    item.vy += 800.0f * dt;
    if (item.vy > 300.0f) item.vy = 300.0f;
    const float nextY = item.y + item.vy * dt;
    if (!powerUpOverlapsSolid(item.x, nextY)) item.y = nextY;
    else if (item.vy >= 0) {
      const int bottomTile = (int)floorf((nextY + 14) / TILE);
      item.y = bottomTile * TILE - 14;
      item.vy = 0;
    } else item.vy = 0;

    if (item.y > VIEW_H + 30) { item.active = false; continue; }
    if (hero.x < item.x + 14 && hero.x + playerWidth() > item.x &&
        hero.y < item.y + 14 && hero.y + playerHeight() > item.y) {
      item.active = false;
      rewardIsTreasure = false;
      rewardIsPropeller = item.propeller;
      rewardWasExtraLife = !item.propeller && (hero.big || hero.growthPending);
      if (item.propeller) {
        hero.propeller = true;
        hero.flightUsed = false;
        if (!hero.big) { hero.growthPending = true; tryGrow(); }
      } else if (rewardWasExtraLife) {
        if (lives < 9) ++lives;
      } else {
        hero.growthPending = true;
        tryGrow();
      }
      score += 200;
      rewardNoticeUntil = millis() + 1800;
      beep(1320, 130);
      sceneDirty = true;
      Serial.println(item.propeller ? F("Mario: propeller mushroom collected") : F("Mario: mushroom collected"));
    }
  }
}

void updateEnemies(float dt, float oldBottom) {
  for (uint8_t i = 0; i < ENEMY_COUNT; ++i) {
    Enemy &e = enemies[i];
    if (!e.alive) continue;
    if (i >= FLYING_ENEMY_START) e.y = 125.0f + 12.0f * sinf((millis() + i * 350) * 0.003f);
    e.x += e.direction * e.speed * dt;
    if (e.x < e.minX) { e.x = e.minX; e.direction = 1; }
    if (e.x > e.maxX) { e.x = e.maxX; e.direction = -1; }

    const bool hit = hero.x < e.x + 18 && hero.x + playerWidth() > e.x &&
                     hero.y < e.y + 16 && hero.y + playerHeight() > e.y;
    if (!hit || millis() < hero.invulnerableUntil) continue;
    if (hero.vy > 20 && oldBottom <= e.y + 7) {
      e.alive = false;
      hero.vy = -225;
      score += 100;
      beep(1000, 75);
    } else if (hero.big || hero.propeller) {
      if (hero.big) hero.y += MARIO_BIG_H - PLAYER_H;
      hero.big = false;
      hero.growthPending = false;
      hero.propeller = false;
      hero.flightUsed = false;
      hero.invulnerableUntil = millis() + 1500;
      beep(250, 120);
    } else {
      respawn();
    }
    sceneDirty = true;
  }
}

void updateBoss(float dt, float oldBottom) {
  if (inBonusRoom || !boss.alive || state != RUNNING) return;
  boss.x += boss.direction * 32.0f * dt;
  if (boss.x < BOSS_MIN_X) { boss.x = BOSS_MIN_X; boss.direction = 1; }
  if (boss.x > BOSS_MAX_X) { boss.x = BOSS_MAX_X; boss.direction = -1; }

  const bool hit = hero.x < boss.x + BOSS_W && hero.x + playerWidth() > boss.x &&
                   hero.y < boss.y + BOSS_H && hero.y + playerHeight() > boss.y;
  const uint32_t now = millis();
  if (!hit || (int32_t)(hero.invulnerableUntil - now) > 0 ||
      (int32_t)(boss.invulnerableUntil - now) > 0) return;

  if (hero.vy > 20 && oldBottom <= boss.y + 7) {
    --boss.health;
    hero.y = boss.y - playerHeight();
    hero.vy = -260;
    hero.onGround = false;
    boss.invulnerableUntil = now + 850;
    score += 300;
    if (boss.health == 0) {
      boss.alive = false;
      score += 1000;
      beep(1500, 180);
      Serial.println(F("Mario: boss defeated; exit unlocked"));
    } else {
      beep(1050, 100);
      Serial.printf("Mario: boss hit, health=%u\n", boss.health);
    }
  } else if (hero.big || hero.propeller) {
    if (hero.big) hero.y += MARIO_BIG_H - PLAYER_H;
    hero.big = false;
    hero.growthPending = false;
    hero.propeller = false;
    hero.flightUsed = false;
    hero.invulnerableUntil = now + 1500;
    beep(250, 120);
  } else {
    respawn();
  }
  sceneDirty = true;
}

void updateTreasures() {
  for (uint8_t i = 0; i < (inBonusRoom ? 1 : TREASURE_COUNT); ++i) {
    const int x = inBonusRoom ? 368 : treasures[i].x;
    const int y = inBonusRoom ? 174 : treasures[i].y;
    if (inBonusRoom ? bonusChestTaken[bonusRoom] : treasures[i].taken) continue;
    if (hero.x >= x + 18 || hero.x + playerWidth() <= x ||
        hero.y >= y + 18 || hero.y + playerHeight() <= y) continue;
    if (inBonusRoom) bonusChestTaken[bonusRoom] = true;
    else treasures[i].taken = true;
    rewardIsTreasure = true;
    rewardIsPropeller = false;
    rewardWasExtraLife = inBonusRoom || (i % 2 == 0);
    if (rewardWasExtraLife && lives < 9) ++lives;
    if (!rewardWasExtraLife) coinCount += 5;
    score += 500;
    rewardNoticeUntil = millis() + 1800;
    beep(1500, 130);
    sceneDirty = true;
    Serial.println(F("Mario: treasure collected"));
  }
}

void updateGame(float dt) {
  if (hero.growthPending) tryGrow();
  const float oldBottom = hero.y + playerHeight();
  const float nextX = constrain(hero.x + hero.vx * dt, 0.0f,
                                (float)((inBonusRoom ? BONUS_WIDTH : WORLD_W) - playerWidth()));
  if (!overlapsSolid(nextX, hero.y)) hero.x = nextX;
  else hero.vx = 0;

  hero.vy += 920.0f * dt;
  if (hero.propeller && buttonC.down() && hero.vy > 100) hero.vy = 100;
  if (hero.vy > 780) hero.vy = 780;
  const float nextY = hero.y + hero.vy * dt;
  if (nextY < 0) {
    hero.y = 0;
    hero.vy = 0;
    hero.onGround = false;
  } else if (!overlapsSolid(hero.x, nextY)) {
    hero.y = nextY;
    hero.onGround = false;
  } else if (hero.vy >= 0) {
    const int tileBottom = (int)floorf((nextY + playerHeight()) / TILE);
    hero.y = tileBottom * TILE - playerHeight();
    hero.vy = 0;
    hero.onGround = true;
    hero.flightUsed = false;
  } else {
    const int tileTop = (int)floorf(nextY / TILE);
    const int left = (int)floorf(hero.x / TILE);
    const int right = (int)floorf((hero.x + playerWidth() - 1) / TILE);
    for (int tx = left; tx <= right; ++tx) {
      const int blockIndex = questionBlockIndex(tx, tileTop);
      if (blockIndex >= 0 && !questionUsed[blockIndex]) {
        questionUsed[blockIndex] = true;
        ++coinCount;
        score += 100;
        const bool propeller = blockIndex == 1 || random(5) == 0;
        powerUps[blockIndex] = {tx * (float)TILE + 1, tileTop * (float)TILE - 14,
                                (tx % 2 == 0 ? -36.0f : 36.0f), -75.0f, true, propeller};
        beep(1180, 80);
        sceneDirty = true;
        Serial.printf("Mario: question block %d hit, mushroom spawned\n", blockIndex);
      }
    }
    hero.y = (tileTop + 1) * TILE;
    hero.vy = 0;
  }

  if (!inBonusRoom && hero.x > 760 && checkpointX < 760) checkpointX = 760;
  if (!inBonusRoom && hero.x > 1500 && checkpointX < 1500) checkpointX = 1500;
  if (!inBonusRoom && hero.x > 2400 && checkpointX < 2288) checkpointX = 2288;
  if (hero.y > VIEW_H + 20) { respawn(); return; }

  updateCoins();
  updateTreasures();
  if (!inBonusRoom) { updatePowerUps(dt); updateEnemies(dt, oldBottom); updateBoss(dt, oldBottom); }

  const float desiredCamera = hero.x - 145;
  cameraX = inBonusRoom ? 0 : constrain(desiredCamera, 0.0f, (float)(WORLD_W - VIEW_W));
  if (!inBonusRoom && state == RUNNING && !boss.alive && hero.x > WORLD_W - 54) {
    state = LEVEL_CLEAR;
    beep(1320, 180);
  }
  sceneDirty = true;
}

void drawCloud(int x, int y) {
  x += canvasXOffset;
  canvas->fillCircle(x + 12, y + 12 + canvasYOffset, 12, tft.color565(232, 247, 255));
  canvas->fillCircle(x + 26, y + 8 + canvasYOffset, 15, tft.color565(232, 247, 255));
  canvas->fillCircle(x + 42, y + 13 + canvasYOffset, 11, tft.color565(232, 247, 255));
  canvas->fillRect(x + 12, y + 12 + canvasYOffset, 30, 13, tft.color565(232, 247, 255));
}

void drawHero(int x, int y, uint32_t now) {
  if (now < hero.invulnerableUntil && ((now / 110) & 1)) return;
  const int yy = y + canvasYOffset;
  const uint16_t *sprite = hero.big ?
    (hero.vx < -10 ? MARIO_BIG_LEFT_PIXELS : MARIO_BIG_PIXELS) :
    (hero.vx < -10 ? MARIO_HERO_LEFT_PIXELS : MARIO_HERO_PIXELS);
  const int spriteW = playerWidth();
  const int spriteH = playerHeight();
  // pushImage is not virtual in TFT_eSPI. Drawing the transparent pixels via
  // the selected canvas keeps the sprite on the off-screen buffer.
  for (int row = 0; row < spriteH; ++row) {
    for (int col = 0; col < spriteW; ++col) {
      const uint16_t pixel = sprite[row * spriteW + col];
      if (pixel != MARIO_TRANSPARENT) canvas->drawPixel(x + col, yy + row, pixel);
    }
  }
  if (hero.propeller) {
    const int middle = x + spriteW / 2;
    canvas->fillRect(middle - 1, yy - 4, 3, 5, tft.color565(246, 195, 46));
    canvas->fillRect(middle - ((animationFrame & 1) ? 7 : 4), yy - 6,
                     (animationFrame & 1) ? 14 : 8, 3, tft.color565(255, 217, 63));
  }
}

void drawTile(int sx, int ty, int worldTx) {
  const int sy = ty * TILE + canvasYOffset;
  if (isPipeTile(worldTx, ty)) {
    const bool top = ty == GROUND_ROW - 2;
    canvas->fillRect(sx, sy, TILE, TILE, tft.color565(38, 163, 72));
    canvas->fillRect(sx + 2, sy, 4, TILE, tft.color565(110, 224, 119));
    canvas->fillRect(sx + 13, sy, 3, TILE, tft.color565(22, 106, 55));
    if (top) {
      canvas->fillRect(sx, sy, TILE, 3, tft.color565(130, 236, 133));
      canvas->drawFastHLine(sx, sy + 6, TILE, tft.color565(17, 98, 50));
    }
    return;
  }
  if (ty == GROUND_ROW) {
    const uint16_t soil = (worldTx % 3 == 0) ? tft.color565(145, 86, 47) : tft.color565(128, 73, 42);
    canvas->fillRect(sx, sy, TILE, TILE, soil);
    canvas->fillRect(sx, sy, TILE, 4, tft.color565(63, 177, 69));
    canvas->fillRect(sx, sy + 4, TILE, 2, tft.color565(106, 210, 78));
    canvas->drawFastHLine(sx, sy + 7, TILE, tft.color565(183, 122, 68));
    if ((worldTx & 1) == 0) canvas->drawPixel(sx + 5, sy + 12, tft.color565(201, 148, 87));
  } else {
    const int question = questionBlockIndex(worldTx, ty);
    const bool bonus = question >= 0 && !questionUsed[question];
    const uint16_t block = bonus ? tft.color565(238, 168, 42) : tft.color565(169, 101, 55);
    const uint16_t edge = bonus ? tft.color565(133, 83, 36) : tft.color565(104, 60, 38);
    canvas->fillRect(sx, sy, TILE, TILE, block);
    canvas->drawRect(sx, sy, TILE, TILE, edge);
    canvas->drawFastHLine(sx + 1, sy + 8, TILE - 2, bonus ? tft.color565(255, 212, 93) : tft.color565(126, 74, 46));
    if (bonus) {
      canvas->setTextDatum(MC_DATUM);
      canvas->setTextColor(TFT_WHITE, block);
      canvas->drawString("?", sx + TILE / 2, sy + TILE / 2, 2);
      canvas->setTextDatum(TL_DATUM);
    }
    if (question < 0 && !solidTile(worldTx, ty + 1))
      canvas->fillRect(sx, sy, TILE, 3, tft.color565(63, 177, 69));
  }
}

void drawCoin(const Coin &coin, int sx, uint32_t now) {
  const int sy = coin.y - 2 + ((now / 220) % 2) + canvasYOffset;
  const uint16_t gold = tft.color565(255, 205, 47);
  canvas->fillCircle(sx + 8, sy + 8, 7, gold);
  canvas->drawCircle(sx + 8, sy + 8, 7, tft.color565(255, 245, 151));
  canvas->drawFastVLine(sx + 8, sy + 4, 9, tft.color565(219, 135, 24));
}

void drawPowerUp(const PowerUp &item, int sx) {
  const int y = (int)item.y + canvasYOffset;
  canvas->fillRoundRect(sx + 3, y + 7, 8, 7, 2, tft.color565(255, 229, 185));
  const uint16_t cap = item.propeller ? tft.color565(41, 145, 235) : tft.color565(220, 52, 46);
  canvas->fillCircle(sx + 7, y + 6, 7, cap);
  canvas->fillRect(sx, y + 6, 14, 3, cap);
  if (item.propeller) {
    canvas->fillRect(sx + 6, y - 3, 2, 4, TFT_YELLOW);
    canvas->fillRect(sx + 1, y - 4, 12, 2, TFT_YELLOW);
  }
  canvas->fillCircle(sx + 7, y + 4, 3, TFT_WHITE);
  canvas->drawPixel(sx + 5, y + 10, TFT_BLACK);
  canvas->drawPixel(sx + 9, y + 10, TFT_BLACK);
}

void drawEnemy(const Enemy &e, int sx, bool flying) {
  const int sy = (int)e.y + canvasYOffset;
  const bool step = (animationFrame & 1) != 0;
  if (flying) {
    const uint16_t wing = tft.color565(235, 230, 255);
    canvas->fillTriangle(sx + 4, sy + 8, sx - 4, sy + (step ? 0 : 5), sx + 2, sy + 15, wing);
    canvas->fillTriangle(sx + 14, sy + 8, sx + 22, sy + (step ? 0 : 5), sx + 16, sy + 15, wing);
    canvas->fillCircle(sx + 9, sy + 9, 8, tft.color565(172, 65, 167));
    canvas->fillCircle(sx + 7, sy + 7, 2, TFT_WHITE);
    canvas->fillCircle(sx + 12, sy + 7, 2, TFT_WHITE);
    canvas->drawPixel(sx + 7, sy + 8, TFT_BLACK);
    canvas->drawPixel(sx + 12, sy + 8, TFT_BLACK);
    return;
  }
  const uint16_t cap = tft.color565(151, 76, 47);
  const uint16_t face = tft.color565(225, 174, 102);
  canvas->fillRect(sx + (step ? 2 : 1), sy + 12, 6, 4, tft.color565(74, 42, 32));
  canvas->fillRect(sx + (step ? 10 : 11), sy + 12, 6, 4, tft.color565(74, 42, 32));
  canvas->fillCircle(sx + 9, sy + 8, 9, cap);
  canvas->fillRoundRect(sx + 2, sy + 8, 15, 9, 4, face);
  canvas->fillRect(sx + 5, sy + 7, 3, 4, TFT_WHITE);
  canvas->fillRect(sx + 12, sy + 7, 3, 4, TFT_WHITE);
  canvas->drawPixel(sx + 7, sy + 9, TFT_BLACK);
  canvas->drawPixel(sx + 13, sy + 9, TFT_BLACK);
  canvas->drawFastHLine(sx + 6, sy + 14, 8, tft.color565(115, 65, 41));
}

void drawBoss(int sx, uint32_t now) {
  const int sy = (int)boss.y + canvasYOffset;
  const bool flash = (int32_t)(boss.invulnerableUntil - now) > 0 && ((now / 100) & 1);
  const uint16_t body = flash ? TFT_WHITE : tft.color565(122, 48, 126);
  const uint16_t dark = tft.color565(66, 28, 76);
  const uint16_t gold = tft.color565(255, 209, 79);
  canvas->fillTriangle(sx + 3, sy + 8, sx + 3, sy - 2, sx + 12, sy + 5, gold);
  canvas->fillTriangle(sx + 20, sy + 5, sx + 29, sy - 2, sx + 29, sy + 8, gold);
  canvas->fillRoundRect(sx, sy + 4, BOSS_W, 23, 8, body);
  canvas->fillRect(sx + 2, sy + 25, 10, 5, dark);
  canvas->fillRect(sx + 20, sy + 25, 10, 5, dark);
  canvas->fillCircle(sx + 10, sy + 12, 4, TFT_WHITE);
  canvas->fillCircle(sx + 22, sy + 12, 4, TFT_WHITE);
  canvas->fillCircle(sx + 10, sy + 13, 2, TFT_BLACK);
  canvas->fillCircle(sx + 22, sy + 13, 2, TFT_BLACK);
  canvas->fillRoundRect(sx + 8, sy + 20, 16, 4, 2, dark);
}

void drawTreasure(int sx, int y) {
  y += canvasYOffset;
  canvas->fillRoundRect(sx, y + 2, 18, 15, 3, tft.color565(150, 81, 37));
  canvas->drawRoundRect(sx, y + 2, 18, 15, 3, tft.color565(255, 217, 78));
  canvas->drawFastHLine(sx + 1, y + 8, 16, tft.color565(255, 217, 78));
  canvas->fillRect(sx + 7, y + 7, 4, 5, tft.color565(255, 236, 133));
}

void drawExitDoor(int sx) {
  const int y = GROUND_ROW * TILE - 42 + canvasYOffset;
  canvas->fillRect(sx, y, 28, 42, tft.color565(108, 71, 187));
  canvas->drawRect(sx, y, 28, 42, tft.color565(238, 225, 255));
  canvas->fillRoundRect(sx + 5, y + 7, 18, 35, 7, tft.color565(213, 183, 255));
  canvas->fillCircle(sx + 18, y + 25, 2, tft.color565(86, 53, 145));
}

void drawBackdrop(uint32_t now) {
  if (inBonusRoom) {
    const uint16_t bg = bonusRoom == 0 ? tft.color565(20, 38, 78) : bonusRoom == 1 ? tft.color565(59, 26, 75) : tft.color565(20, 65, 68);
    canvas->fillRect(canvasXOffset, canvasYOffset, VIEW_W, VIEW_H, bg);
    for (int x = 0; x < VIEW_W; x += 32) {
      for (int y = 0; y < VIEW_H; y += 32) {
        canvas->drawRect(x + canvasXOffset, y + canvasYOffset, 32, 32, tft.color565(59, 80, 103));
        canvas->drawPixel(x + 7 + canvasXOffset, y + 9 + canvasYOffset, tft.color565(160, 180, 185));
      }
    }
    return;
  }
  const int biome = (int)(hero.x / 850);
  const uint16_t sky = biome == 0 ? tft.color565(106, 197, 239) : biome == 1 ? tft.color565(241, 153, 114) : tft.color565(48, 69, 135);
  if (sceneReady) scene.fillSprite(sky);
  else canvas->fillRect(0, canvasYOffset, VIEW_W, VIEW_H, sky);
  static const uint16_t skyBands[5] = {
    0x6DBE, 0x6DBE, 0x75DE, 0x7DDE, 0x85DE
  };
  for (int band = 0; band < 5; ++band) {
    canvas->fillRect(canvasXOffset, canvasYOffset + band * 22, VIEW_W, 22, biome == 0 ? skyBands[band] : sky);
  }

  int sunX = 398 - (int)(cameraX * 0.08f) % 540;
  if (sunX < -28) sunX += 540;
  sunX += canvasXOffset;
  canvas->fillCircle(sunX, 39 + canvasYOffset, 25, tft.color565(255, 225, 123));
  canvas->fillCircle(sunX, 39 + canvasYOffset, 19, tft.color565(255, 239, 157));
  canvas->fillCircle(sunX - 6, 33 + canvasYOffset, 4, TFT_WHITE);

  const int cloudShift = (int)(cameraX * 0.22f);
  for (int i = 0; i < 6; ++i) {
    int x = (i * 137 + 34 - cloudShift) % 620;
    if (x < -50) x += 620;
    if (x < VIEW_W + 50) drawCloud(x, 24 + (i % 3) * 27);
  }
  const uint16_t hillA = tft.color565(95, 187, 128);
  const uint16_t hillB = tft.color565(63, 156, 112);
  const int baseY = 188 + canvasYOffset;
  const int hillShift = (int)(cameraX * 0.45f) % 240;
  for (int i = -1; i < 4; ++i) {
    const int x = i * 240 - hillShift + canvasXOffset;
    canvas->fillTriangle(x, baseY, x + 120, baseY - 82, x + 240, baseY, hillA);
    canvas->fillTriangle(x + 100, baseY, x + 188, baseY - 57, x + 276, baseY, hillB);
  }
  const int bushShift = (int)(cameraX * 0.76f) % 340;
  for (int i = -1; i < 3; ++i) {
    const int x = i * 340 + 75 - bushShift + canvasXOffset;
    const int y = GROUND_ROW * TILE - 2 + canvasYOffset;
    canvas->fillCircle(x + 10, y, 12, tft.color565(45, 147, 70));
    canvas->fillCircle(x + 24, y - 4, 17, tft.color565(53, 165, 78));
    canvas->fillCircle(x + 42, y, 13, tft.color565(42, 137, 65));
    canvas->fillRect(x + 10, y - 1, 32, 12, tft.color565(53, 165, 78));
    canvas->drawPixel(x + 20, y - 10, tft.color565(125, 211, 111));
  }
  (void)now;
}

void drawOverlay(const char *title, const char *hint) {
  const int y = 73 + canvasYOffset;
  const int x = 76 + canvasXOffset;
  const int centerX = 240 + canvasXOffset;
  canvas->fillRoundRect(x, y, 328, 78, 10, tft.color565(17, 36, 63));
  canvas->drawRoundRect(x, y, 328, 78, 10, tft.color565(238, 233, 192));
  canvas->setTextDatum(MC_DATUM);
  canvas->setTextColor(TFT_WHITE, tft.color565(17, 36, 63));
  canvas->drawString(title, centerX, y + 25, 4);
  canvas->setTextColor(TFT_YELLOW, tft.color565(17, 36, 63));
  canvas->drawString(hint, centerX, y + 56, 2);
  canvas->setTextDatum(TL_DATUM);
}

void renderScene(uint32_t now) {
  const int sliceWidth = sceneReady ? SCENE_BUFFER_W : VIEW_W;
  for (int sliceX = 0; sliceX < VIEW_W; sliceX += sliceWidth) {
    setCanvas();
    if (sceneReady) canvasXOffset = -sliceX;
    else canvas->fillRect(0, HUD_H, VIEW_W, VIEW_H, TFT_BLACK);

    drawBackdrop(now);
    const int firstTile = (int)(cameraX / TILE);
    const int subTile = (int)cameraX % TILE;
    for (int tx = firstTile; tx <= firstTile + VIEW_W / TILE; ++tx) {
      const int sx = (tx - firstTile) * TILE - subTile + canvasXOffset;
      for (int ty = 0; ty <= GROUND_ROW; ++ty) {
        if (solidTile(tx, ty)) drawTile(sx, ty, tx);
      }
    }

    if (inBonusRoom) {
      for (uint8_t i = 0; i < BONUS_COIN_COUNT; ++i)
        if (!bonusCoinTaken[bonusRoom][i]) drawCoin(BONUS_COIN_START[i], BONUS_COIN_START[i].x + canvasXOffset, now);
    } else for (uint8_t i = 0; i < COIN_COUNT; ++i) {
      if (coins[i].taken) continue;
      const int worldScreenX = coins[i].x - (int)cameraX;
      if (worldScreenX > -16 && worldScreenX < VIEW_W + 16)
        drawCoin(coins[i], worldScreenX + canvasXOffset, now);
    }
    for (uint8_t i = 0; !inBonusRoom && i < QUESTION_COUNT; ++i) {
      if (!powerUps[i].active) continue;
      const int worldScreenX = (int)powerUps[i].x - (int)cameraX;
      if (worldScreenX > -16 && worldScreenX < VIEW_W + 16)
        drawPowerUp(powerUps[i], worldScreenX + canvasXOffset);
    }
    for (uint8_t i = 0; i < (inBonusRoom ? 1 : TREASURE_COUNT); ++i) {
      const bool taken = inBonusRoom ? bonusChestTaken[bonusRoom] : treasures[i].taken;
      const int x = (inBonusRoom ? 368 : treasures[i].x) - (int)cameraX;
      if (!taken && x > -20 && x < VIEW_W + 20) drawTreasure(x + canvasXOffset, inBonusRoom ? 174 : treasures[i].y);
    }
    for (uint8_t i = 0; !inBonusRoom && i < ENEMY_COUNT; ++i) {
      if (!enemies[i].alive) continue;
      const int worldScreenX = (int)enemies[i].x - (int)cameraX;
      if (worldScreenX > -24 && worldScreenX < VIEW_W + 24)
        drawEnemy(enemies[i], worldScreenX + canvasXOffset, i >= FLYING_ENEMY_START);
    }

    if (!inBonusRoom) {
      const int doorX = WORLD_W - 54 - (int)cameraX + canvasXOffset;
      drawExitDoor(doorX);
      if (boss.alive) {
        canvas->drawFastHLine(doorX + 4, GROUND_ROW * TILE - 22 + canvasYOffset, 20, TFT_YELLOW);
        const int bossX = (int)boss.x - (int)cameraX;
        if (bossX > -BOSS_W && bossX < VIEW_W + BOSS_W) drawBoss(bossX + canvasXOffset, now);
        if (hero.x > 2300) {
          canvas->setTextColor(TFT_WHITE, tft.color565(17, 36, 63));
          canvas->drawString("BOSS - STOMP 3 TIMES", 140 + canvasXOffset, 5 + canvasYOffset, 2);
          for (uint8_t i = 0; i < BOSS_MAX_HEALTH; ++i)
            canvas->fillRect(315 + i * 13 + canvasXOffset, 8 + canvasYOffset, 10, 8,
                             i < boss.health ? TFT_YELLOW : tft.color565(70, 70, 70));
        }
      }
    }
    const int heroScreenX = (int)hero.x - (int)cameraX + canvasXOffset;
    drawHero(heroScreenX, (int)hero.y, now);
    if (rewardNoticeUntil && (int32_t)(rewardNoticeUntil - now) > 0) {
      canvas->setTextDatum(MC_DATUM);
      canvas->setTextColor(TFT_YELLOW, tft.color565(17, 36, 63));
      canvas->drawString(rewardIsTreasure ? (rewardWasExtraLife ? "+1 LIFE!" : "+500 & COINS!") : (rewardIsPropeller ? "PROPELLER!" : (rewardWasExtraLife ? "+1 LIFE!" : "SUPER!")), 240 + canvasXOffset, 18 + canvasYOffset, 4);
      canvas->setTextDatum(TL_DATUM);
    }
    if (warpNoticeUntil && (int32_t)(warpNoticeUntil - now) > 0) {
      canvas->setTextDatum(MC_DATUM);
      canvas->setTextColor(TFT_YELLOW, tft.color565(17, 36, 63));
      canvas->drawString(inBonusRoom ? "BONUS ROOM!" : "BACK TO WORLD!", 240 + canvasXOffset, 42 + canvasYOffset, 4);
      canvas->setTextDatum(TL_DATUM);
    }

    if (state == TITLE) drawOverlay("SUPER MARIO", "PRESS A TO START");
    else if (state == PAUSED) drawOverlay("PAUSED", "PRESS A TO RESUME");
    else if (state == GAME_OVER) drawOverlay("GAME OVER", "PRESS A TO RETRY");
    else if (state == LEVEL_CLEAR) drawOverlay("WORLD CLEAR!", "PRESS A TO PLAY AGAIN");

    if (sceneReady) scene.pushSprite(sliceX, HUD_H);
  }
  sceneDirty = false;
}

void drawHud(uint32_t now) {
  const uint16_t bg = tft.color565(17, 31, 51);
  const uint16_t footer = tft.color565(13, 23, 37);
  if (!hudInitialized) {
    tft.fillRect(0, 0, VIEW_W, HUD_H, bg);
    tft.drawFastHLine(0, HUD_H - 1, VIEW_W, tft.color565(55, 94, 126));
    tft.setTextColor(TFT_CYAN, bg);
    tft.drawString("SUPER MARIO", 8, 9, 2);
    tft.setTextColor(TFT_LIGHTGREY, bg);
    tft.drawString("SCORE", 160, 3, 1);
    tft.drawString("COINS", 265, 3, 1);
    tft.drawString("LIVES", 358, 3, 1);

    tft.fillRect(0, FOOTER_Y, VIEW_W, 320 - FOOTER_Y, footer);
    tft.drawFastHLine(0, FOOTER_Y, VIEW_W, tft.color565(55, 94, 126));
    tft.setTextColor(TFT_YELLOW, footer);
    tft.drawString(inBonusRoom ? "BONUS ROOM - EXIT RIGHT" : "WORLD 1-1", 10, FOOTER_Y + 8, 2);
    tft.setTextColor(tft.color565(203, 216, 229), footer);
    tft.drawString("JUMP/FLY C   PIPE SW   PAUSE A", 10, FOOTER_Y + 36, 2);
    hudInitialized = true;
    hudScore = UINT32_MAX;
    hudCoins = UINT8_MAX;
    hudLives = UINT8_MAX;
  }

  if (hudScore != score) {
    tft.fillRect(158, 16, 90, 19, bg);
    tft.setTextColor(TFT_WHITE, bg);
    tft.drawNumber(score, 160, 16, 2);
    hudScore = score;
  }
  if (hudCoins != coinCount) {
    tft.fillRect(263, 16, 66, 19, bg);
    tft.setTextColor(TFT_YELLOW, bg);
    tft.drawNumber(coinCount, 265, 16, 2);
    hudCoins = coinCount;
  }
  if (hudLives != lives) {
    tft.fillRect(356, 16, 50, 19, bg);
    tft.setTextColor(TFT_WHITE, bg);
    tft.drawNumber(lives, 358, 16, 2);
    hudLives = lives;
  }
  const bool running = buttonB.down();
  if (hudRunning != running || hudScore == UINT32_MAX) {
    tft.fillRoundRect(424, 7, 48, 24, 5, running ? tft.color565(106, 76, 20) : bg);
    if (running) {
      tft.setTextColor(TFT_YELLOW, tft.color565(106, 76, 20));
      tft.drawString("RUN", 430, 11, 2);
    }
    hudRunning = running;
  }
  (void)now;
}

void updateOled(uint32_t now) {
  if (!oledReady || now - lastOledAt < 250) return;
  lastOledAt = now;
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(1);
  oled.setCursor(0, 0);
  oled.println(F("SUPER MARIO"));
  oled.println(F("---------"));
  oled.print(F("Score ")); oled.println(score);
  oled.print(F("Coins ")); oled.println(coinCount);
  oled.print(F("Lives ")); oled.println(lives);
  switch (state) {
    case TITLE: oled.println(F("Press A to start")); break;
    case RUNNING: oled.println(F("Explore!")); break;
    case PAUSED: oled.println(F("Paused")); break;
    case GAME_OVER: oled.println(F("Game over")); break;
    case LEVEL_CLEAR: oled.println(F("Level clear!")); break;
  }
  oled.display();
}

void startPlatformer() {
  memcpy(coins, COIN_START, sizeof(COIN_START));
  memcpy(enemies, ENEMY_START, sizeof(ENEMY_START));
  boss = Boss{};
  memset(questionUsed, 0, sizeof(questionUsed));
  memset(powerUps, 0, sizeof(powerUps));
  memset(bonusCoinTaken, 0, sizeof(bonusCoinTaken));
  memset(bonusChestTaken, 0, sizeof(bonusChestTaken));
  memcpy(treasures, TREASURE_START, sizeof(TREASURE_START));
  inBonusRoom = false;
  rewardNoticeUntil = 0;
  warpNoticeUntil = 0;
  score = 0;
  lives = 3;
  coinCount = 0;
  checkpointX = 40;
  hero = Player{};
  hero.x = 40;
  hero.y = GROUND_ROW * TILE - PLAYER_H;
  hero.onGround = true;
  cameraX = 0;
  state = RUNNING;
  lastPhysicsAt = millis();
  sceneDirty = true;
  beep(880, 65);
}

void begin() {
  Serial.begin(115200);
  pinMode(PIN_BUZZER, OUTPUT);
  joySwitch.begin(PIN_JOY_SW);
  buttonA.begin(PIN_BUTTON_A);
  buttonB.begin(PIN_BUTTON_B);
  buttonC.begin(PIN_BUTTON_C);
  analogReadResolution(12);

  uint32_t sumX = 0, sumY = 0;
  for (uint8_t i = 0; i < 32; ++i) {
    sumX += analogRead(PIN_JOY_X);
    sumY += analogRead(PIN_JOY_Y);
    delay(3);
  }
  joyXCenter = sumX / 32;
  joyYCenter = sumY / 32;
  randomSeed((uint32_t)esp_random());

  tft.init();
  tft.setRotation(1);
  const uint16_t loadingBg = tft.color565(7, 17, 33);
  tft.fillScreen(loadingBg);
  tft.fillRoundRect(36, 94, 408, 112, 12, tft.color565(20, 43, 69));
  tft.drawRoundRect(36, 94, 408, 112, 12, TFT_CYAN);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_YELLOW, tft.color565(20, 43, 69));
  tft.drawString("SUPER MARIO", 240, 133, 4);
  tft.setTextColor(TFT_WHITE, tft.color565(20, 43, 69));
  tft.drawString("LOADING WORLD 1-1", 240, 174, 2);
  tft.setTextDatum(TL_DATUM);
  Serial.println(F("Loading screen displayed"));
  scene.setColorDepth(16);
  Serial.printf("Free heap before scene buffer: %u bytes\n", ESP.getFreeHeap());
  sceneReady = scene.createSprite(SCENE_BUFFER_W, VIEW_H);
  Serial.printf("Scene buffer allocation: %s (%dx%d), heap=%u bytes\n",
                sceneReady ? "ready" : "failed", SCENE_BUFFER_W, VIEW_H, ESP.getFreeHeap());
  if (!sceneReady) Serial.println(F("Scene buffer unavailable; using direct TFT rendering."));
  scene.setTextDatum(TL_DATUM);

  Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL);
  Wire.setClock(400000);
  oledReady = oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  Serial.printf("OLED initialization: %s\n", oledReady ? "ready" : "not found");
  if (oledReady) { oled.clearDisplay(); oled.display(); }

  hero.y = GROUND_ROW * TILE - PLAYER_H;
  hero.onGround = true;
  state = TITLE;
  drawHud(millis());
  Serial.println(F("HUD ready"));
  renderScene(millis());
  Serial.println(F("First scene ready"));
  updateOled(millis());
  Serial.printf("Joystick center X=%d Y=%d\n", joyXCenter, joyYCenter);
  Serial.printf("Platform scene buffer: %s, free heap after buffer: %u bytes\n",
                sceneReady ? "ready" : "fallback", ESP.getFreeHeap());
  Serial.println(F("SUPER MARIO engine ready."));
}

void tick() {
  const uint32_t now = millis();
  const bool cPressed = buttonC.pressed();
  const bool aPressed = buttonA.pressed();
  const bool runPressed = buttonB.pressed();
  const bool switchPressed = joySwitch.pressed();
  (void)runPressed;

  if (aPressed) {
    if (state == TITLE || state == GAME_OVER || state == LEVEL_CLEAR) startPlatformer();
    else if (state == RUNNING) state = PAUSED;
    else if (state == PAUSED) { state = RUNNING; lastPhysicsAt = now; }
    sceneDirty = true;
  }

  if (state == RUNNING) {
    bool usedPipe = false;
    const int nearbyPipe = pipeNearHero();
    if (switchPressed && nearbyPipe >= 0) {
      usedPipe = tryEnterPipe(nearbyPipe);
    }
    const bool jumpEvent = cPressed || (switchPressed && !usedPipe);
    if (!usedPipe && jumpEvent) jump();
    const int dx = (INVERT_JOY_X ? -1 : 1) * (analogRead(PIN_JOY_X) - joyXCenter);
    if (abs(dx) > JOY_DEADZONE) {
      const float maxSpeed = buttonB.down() ? 190.0f : 135.0f;
      hero.vx = dx < 0 ? -maxSpeed : maxSpeed;
    } else {
      hero.vx *= 0.70f;
      if (fabsf(hero.vx) < 8.0f) hero.vx = 0;
    }

    float dt = (now - lastPhysicsAt) / 1000.0f;
    if (dt > 0.05f) dt = 0.05f;
    if (dt < 0) dt = 0;
    lastPhysicsAt = now;
    updateGame(dt);
  }

  // Scene changes can happen every physics tick. Present at a fixed pace so
  // the TFT never gets a stream of uncontrolled full-screen redraws.
  if (now - lastFrameAt >= FRAME_INTERVAL_MS) {
    lastFrameAt = now;
    ++animationFrame;
    drawHud(now);
    renderScene(now);
  }
  updateOled(now);
  delay(1);
}

void setup() { begin(); }
void loop() { tick(); }


