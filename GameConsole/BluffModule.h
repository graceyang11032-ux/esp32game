#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <TFT_eSPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "ChineseText.h"

namespace BluffGame {

static constexpr uint8_t PLAYER_COUNT = 4;
static constexpr uint8_t DECK_SIZE = 52;
static constexpr int JOY_DEADZONE = 850;
static constexpr uint16_t DEBOUNCE_MS = 28;
static constexpr uint16_t JOY_REPEAT_MS = 165;
static constexpr uint16_t CPU_THINK_MS = 620;
static constexpr uint16_t CHALLENGE_WINDOW_MS = 6000;
static constexpr uint16_t REVEAL_MS = 2200;

TFT_eSPI tft;
Adafruit_SSD1306 oled(128, 64, &Wire, -1);
bool oledReady = false;

struct Button {
  uint8_t pin = 0;
  bool rawHigh = true;
  uint32_t lastPressAt = 0;
  void begin(uint8_t gpio) {
    pin = gpio;
    pinMode(pin, INPUT_PULLUP);
    rawHigh = digitalRead(pin) == HIGH;
    lastPressAt = millis() - DEBOUNCE_MS;
  }
  bool pressed() {
    const bool raw = digitalRead(pin) == HIGH;
    const uint32_t now = millis();
    if (raw != rawHigh) {
      rawHigh = raw;
      if (!raw && now - lastPressAt >= DEBOUNCE_MS) {
        lastPressAt = now;
        return true;
      }
    }
    return false;
  }
};

Button joyButton, buttonA, buttonB, buttonC;
// Remember short B presses that occur while the display is being redrawn.
volatile uint32_t bPressEdges = 0;
uint32_t bEdgesSeen = 0;
uint32_t bLastEventAt = 0;
uint32_t aHeldSince = 0;
bool aHoldActive = false;
bool aHoldHandled = false;
#if defined(ARDUINO_ARCH_ESP32)
void IRAM_ATTR onBPressed() { ++bPressEdges; }
#endif
enum Phase : uint8_t { PLAYER_TURN, CPU_TURN_WAIT, RESPONSE_WINDOW, CHALLENGE_REVEAL, CHALLENGE_RESULT, GAME_OVER };
Phase phase = PLAYER_TURN;
const char *RANKS[13] = {"A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K"};
const char *SUITS[4] = {"C", "D", "H", "S"};
const char *PLAYER_NAMES[4] = {"YOU", "CPU 1", "CPU 2", "CPU 3"};

uint8_t hands[PLAYER_COUNT][DECK_SIZE];
uint8_t handCount[PLAYER_COUNT] = {};
uint8_t pileCards[DECK_SIZE] = {};
uint8_t pileCount = 0;
uint8_t lastPlayedCards[4] = {};
uint8_t lastPlayedCount = 0;
bool marked[DECK_SIZE] = {};
uint8_t cursor = 0;
uint8_t handWindow = 0;
uint8_t currentPlayer = 0;
uint8_t claimRank = 0;
uint8_t lastClaimRank = 0;
uint8_t lastClaimCount = 0;
uint8_t lastActor = 0;
uint8_t challengeCaller = 0;
int8_t winner = -1;
bool lastPlayWasBluff = false;
bool resultWasBluff = false;
bool aiWillChallenge = false;
uint8_t aiChallenger = 1;
uint32_t aiChallengeAt = 0;
uint32_t responseEndsAt = 0;
uint32_t phaseAt = 0;
uint32_t nextCpuAt = 0;
uint32_t nextJoyAt = 0;
uint32_t lastOledAt = 0;
int joyXCenter = 2048;
int joyYCenter = 2048;
bool dirty = true;

uint8_t cardRank(uint8_t id) { return id % 13; }
uint8_t cardSuit(uint8_t id) { return id / 13; }

bool isRedSuit(uint8_t suit) { return suit == 1 || suit == 2; }

void drawBack(int x, int y, int w = 22, int h = 31) {
  const uint16_t red = tft.color565(177, 42, 55);
  tft.fillRoundRect(x, y, w, h, 3, red);
  tft.drawRoundRect(x, y, w, h, 3, TFT_WHITE);
  tft.drawRect(x + 4, y + 4, w - 8, h - 8, tft.color565(246, 201, 112));
  tft.drawFastHLine(x + 6, y + h / 2, w - 12, tft.color565(246, 201, 112));
  tft.drawFastVLine(x + w / 2, y + 6, h - 12, tft.color565(246, 201, 112));
}

void drawFaceCard(int x, int y, uint8_t id, bool selected, bool focused) {
  const int w = 31;
  const int h = 66;
  const uint16_t edge = focused ? TFT_YELLOW : tft.color565(230, 232, 224);
  tft.fillRoundRect(x, y, w, h, 4, TFT_WHITE);
  tft.drawRoundRect(x, y, w, h, 4, edge);
  if (focused) tft.drawRoundRect(x + 2, y + 2, w - 4, h - 4, 3, TFT_YELLOW);

  const uint8_t rank = cardRank(id);
  const uint8_t suit = cardSuit(id);
  const uint16_t ink = isRedSuit(suit) ? tft.color565(200, 42, 53) : tft.color565(24, 34, 42);
  tft.setTextColor(ink, TFT_WHITE);
  tft.drawString(RANKS[rank], x + 3, y + 4, 2);
  tft.setTextDatum(MC_DATUM);
  tft.drawString(SUITS[suit], x + w / 2, y + 41, 4);
  tft.setTextDatum(TL_DATUM);
  if (selected) {
    tft.fillRoundRect(x + 8, y + 54, 15, 8, 3, tft.color565(218, 164, 33));
    tft.setTextColor(TFT_BLACK, tft.color565(218, 164, 33));
    tft.drawString("*", x + 12, y + 53, 1);
  }
}

uint8_t bestRankInHand(uint8_t player) {
  uint8_t counts[13] = {};
  for (uint8_t i = 0; i < handCount[player]; ++i) ++counts[cardRank(hands[player][i])];
  uint8_t best = 0;
  for (uint8_t r = 1; r < 13; ++r) if (counts[r] > counts[best]) best = r;
  return best;
}

void sortHumanHand() {
  for (uint8_t i = 1; i < handCount[0]; ++i) {
    const uint8_t value = hands[0][i];
    uint8_t j = i;
    while (j > 0) {
      const uint8_t prev = hands[0][j - 1];
      if (cardRank(prev) < cardRank(value) ||
          (cardRank(prev) == cardRank(value) && cardSuit(prev) <= cardSuit(value))) break;
      hands[0][j] = prev;
      --j;
    }
    hands[0][j] = value;
  }
}

void drawStaticTable() {
  const uint16_t felt = tft.color565(16, 91, 65);
  const uint16_t feltDark = tft.color565(10, 61, 48);
  tft.fillScreen(felt);
  for (int x = 0; x < 480; x += 24) tft.drawFastVLine(x, 38, 251, feltDark);
  tft.fillRect(0, 0, 480, 38, tft.color565(18, 30, 45));
  ChineseText::draw(tft, 12, 11, "撲克牌吹牛", TFT_YELLOW);

  for (uint8_t p = 1; p < PLAYER_COUNT; ++p) {
    const int x = 10 + (p - 1) * 157;
    tft.fillRoundRect(x, 46, 148, 57, 7, tft.color565(18, 75, 57));
    tft.drawRoundRect(x, 46, 148, 57, 7, tft.color565(91, 166, 127));
  }
  tft.drawRoundRect(12, 111, 456, 86, 10, tft.color565(133, 195, 153));
  tft.fillRect(0, 207, 480, 80, tft.color565(10, 61, 48));
  tft.fillRect(0, 290, 480, 30, tft.color565(18, 30, 45));
  tft.drawFastHLine(0, 289, 480, tft.color565(112, 181, 142));
  ChineseText::draw(tft, 7, 290, "搖桿左右選牌 上下選點數", TFT_WHITE);
  ChineseText::draw(tft, 7, 304, "A多選 B出牌 C抓吹牛", TFT_WHITE);
}

void drawOpponent(uint8_t player) {
  const int x = 10 + (player - 1) * 157;
  const uint16_t panel = tft.color565(18, 75, 57);
  const uint16_t edge = player == currentPlayer ? TFT_YELLOW : tft.color565(91, 166, 127);
  tft.fillRoundRect(x + 1, 47, 146, 55, 6, panel);
  tft.drawRoundRect(x, 46, 148, 57, 7, edge);
  char name[20];
  snprintf(name, sizeof(name), "電腦 %u", player);
  ChineseText::draw(tft, x + 8, 49, name, TFT_WHITE);
  for (uint8_t k = 0; k < 4; ++k) drawBack(x + 8 + k * 17, 72, 15, 22);
  tft.setTextColor(TFT_YELLOW, panel);
  tft.drawNumber(handCount[player], x + 90, 76, 4);
  ChineseText::draw(tft, x + 122, 78, "張", TFT_WHITE);
}

void drawPile() {
  const uint16_t felt = tft.color565(16, 91, 65);
  tft.fillRect(190, 149, 100, 45, felt);
  if (pileCount > 0) {
    drawBack(220, 151, 27, 36);
    drawBack(224, 148, 27, 36);
  } else {
    tft.drawRoundRect(220, 151, 31, 39, 4, tft.color565(166, 204, 173));
  }
  tft.setTextColor(TFT_WHITE, felt);
  tft.drawNumber(pileCount, 258, 162, 2);
}

void drawHumanHand() {
  const uint16_t handBg = tft.color565(10, 61, 48);
  tft.fillRect(0, 207, 480, 80, handBg);
  if (handCount[0] == 0) {
    ChineseText::centered(tft, 240, 240, "手中沒有牌", TFT_WHITE);
    return;
  }
  const uint8_t visible = handCount[0] > 13 ? 13 : handCount[0];
  if (cursor < handWindow) handWindow = cursor;
  if (cursor >= handWindow + visible) handWindow = cursor - visible + 1;
  const int spacing = visible >= 12 ? 35 : 35;
  const int startX = (480 - ((int)visible - 1) * spacing - 31) / 2;
  for (uint8_t slot = 0; slot < visible; ++slot) {
    const uint8_t index = handWindow + slot;
    const int x = startX + slot * spacing;
    const int y = marked[index] ? 203 : 211;
    drawFaceCard(x, y, hands[0][index], marked[index], index == cursor);
  }
  tft.setTextColor(TFT_WHITE, handBg);
  tft.drawNumber(handCount[0], 452, 210, 1);
}

void drawCenter() {
  const uint16_t box = tft.color565(15, 70, 52);
  tft.fillRoundRect(17, 116, 446, 76, 8, box);
  tft.drawRoundRect(17, 116, 446, 76, 8, tft.color565(91, 166, 127));
  char line[80];
  if (phase == GAME_OVER && winner >= 0) {
    if (winner == 0) snprintf(line, sizeof(line), "恭喜你贏了！");
    else snprintf(line, sizeof(line), "電腦 %d 獲勝", winner);
    ChineseText::centered(tft, 240, 125, line, TFT_YELLOW);
    ChineseText::centered(tft, 240, 159, "按 C 重新發牌", TFT_WHITE);
  } else if (phase == CHALLENGE_RESULT && resultWasBluff) {
    ChineseText::centered(tft, 240, 125, "抓到吹牛！", TFT_YELLOW);
    ChineseText::centered(tft, 240, 159, "出牌者拿走桌牌", TFT_WHITE);
  } else if (phase == CHALLENGE_RESULT) {
    ChineseText::centered(tft, 240, 125, "宣稱屬實", TFT_YELLOW);
    ChineseText::centered(tft, 240, 159, "質疑者拿走桌牌", TFT_WHITE);
  } else if (phase == PLAYER_TURN) {
    uint8_t selected = 0;
    for (uint8_t i = 0; i < handCount[0]; ++i) if (marked[i]) ++selected;
    ChineseText::centered(tft, 240, 117, "輪到你出牌", TFT_YELLOW);
    snprintf(line, sizeof(line), "宣稱 %s   已選 %u 張", RANKS[claimRank], selected);
    ChineseText::centered(tft, 240, 141, line, TFT_WHITE);
    ChineseText::centered(tft, 240, 168, "選好牌按 B 出牌", TFT_WHITE);
  } else if (phase == CPU_TURN_WAIT) {
    snprintf(line, sizeof(line), "電腦 %u 思考中", currentPlayer);
    ChineseText::centered(tft, 240, 125, line, TFT_YELLOW);
    ChineseText::centered(tft, 240, 159, "正在選牌", TFT_WHITE);
  } else if (phase == RESPONSE_WINDOW) {
    if (lastActor == 0)
      snprintf(line, sizeof(line), "你宣稱 %u 張 %s", lastClaimCount, RANKS[lastClaimRank]);
    else
      snprintf(line, sizeof(line), "電腦 %u 宣稱 %u 張 %s", lastActor, lastClaimCount, RANKS[lastClaimRank]);
    ChineseText::centered(tft, 240, 125, line, TFT_YELLOW);
    ChineseText::centered(tft, 240, 159,
      lastActor == 0 ? "等待電腦判斷" : "按 C 抓吹牛   按 B 相信", TFT_WHITE);
  } else {
    ChineseText::centered(tft, 240, 122, challengeCaller == 0 ? "你喊吹牛！" : "有人質疑！", TFT_YELLOW);
  }
}

void drawRevealCards() {
  if (phase != CHALLENGE_REVEAL) return;
  const uint16_t bg = tft.color565(15, 70, 52);
  const int n = lastPlayedCount > 4 ? 4 : lastPlayedCount;
  const int spacing = 36;
  const int startX = 240 - (n * spacing) / 2;
  for (int i = 0; i < n; ++i) {
    const int x = startX + i * spacing;
    const uint8_t id = lastPlayedCards[i];
    const uint16_t ink = isRedSuit(cardSuit(id)) ? tft.color565(255, 115, 110) : TFT_WHITE;
    tft.fillRoundRect(x, 150, 31, 42, 4, bg);
    tft.drawRoundRect(x, 150, 31, 42, 4, ink);
    tft.setTextColor(ink, bg);
    tft.drawString(RANKS[cardRank(id)], x + 4, 154, 2);
    tft.drawString(SUITS[cardSuit(id)], x + 17, 174, 1);
  }
}

void drawAllDynamic() {
  for (uint8_t p = 1; p < PLAYER_COUNT; ++p) drawOpponent(p);
  tft.fillRect(364, 6, 104, 26, tft.color565(18, 30, 45));
  char pot[24];
  snprintf(pot, sizeof(pot), "桌牌 %u", pileCount);
  ChineseText::draw(tft, 370, 11, pot, TFT_WHITE);
  drawPile();
  drawCenter();
  drawRevealCards();
  drawHumanHand();
  dirty = false;
}

void updateOled(uint32_t now) {
  if (!oledReady || now - lastOledAt < 280) return;
  lastOledAt = now;
  oled.clearDisplay();
  char line[32];
  ChineseText::draw(oled, 0, 0, "撲克牌吹牛", SSD1306_WHITE);
  snprintf(line, sizeof(line), "手牌 %u", handCount[0]);
  ChineseText::draw(oled, 0, 16, line, SSD1306_WHITE);
  snprintf(line, sizeof(line), "桌牌 %u", pileCount);
  ChineseText::draw(oled, 0, 32, line, SSD1306_WHITE);
  snprintf(line, sizeof(line), "宣稱 %s", RANKS[phase == PLAYER_TURN ? claimRank : lastClaimRank]);
  ChineseText::draw(oled, 0, 48, line, SSD1306_WHITE);
  oled.display();
}

void markDirty() { dirty = true; }

void beginResponseWindow() {
  const uint32_t now = millis();
  phase = RESPONSE_WINDOW;
  aiWillChallenge = false;
  if (lastActor == 0) {
    aiChallenger = (uint8_t)(1 + random(0, 3));
  } else {
    aiChallenger = (uint8_t)(1 + random(0, 3));
    if (aiChallenger == lastActor) aiChallenger = (uint8_t)(1 + (aiChallenger % 3));
  }
  // Base the CPU decision on its own hand and the public claim only.
  uint8_t ownMatching = 0;
  for (uint8_t i = 0; i < handCount[aiChallenger]; ++i)
    if (cardRank(hands[aiChallenger][i]) == lastClaimRank) ++ownMatching;
  int odds = 10 + lastClaimCount * 9;
  if (lastClaimCount + ownMatching > 4) odds = 100;
  else if (handCount[lastActor] == 0) odds += 20;
  aiWillChallenge = random(0, 100) < odds;
  aiChallengeAt = now + (lastActor == 0 ? 1200 : 4300);
  responseEndsAt = now + CHALLENGE_WINDOW_MS;
  markDirty();
}

void startGame() {
  uint8_t deck[DECK_SIZE];
  for (uint8_t i = 0; i < DECK_SIZE; ++i) deck[i] = i;
  for (int i = DECK_SIZE - 1; i > 0; --i) {
    const int j = random(0, i + 1);
    const uint8_t temp = deck[i]; deck[i] = deck[j]; deck[j] = temp;
  }
  memset(hands, 0, sizeof(hands));
  memset(handCount, 0, sizeof(handCount));
  memset(marked, 0, sizeof(marked));
  memset(pileCards, 0, sizeof(pileCards));
  pileCount = 0;
  lastPlayedCount = 0;
  cursor = handWindow = 0;
  for (uint8_t i = 0; i < DECK_SIZE; ++i) {
    const uint8_t p = i % PLAYER_COUNT;
    hands[p][handCount[p]++] = deck[i];
  }
  sortHumanHand();
  currentPlayer = 0;
  claimRank = bestRankInHand(0);
  lastClaimRank = claimRank;
  lastClaimCount = 0;
  winner = -1;
  lastActor = 0;
  lastPlayWasBluff = false;
  phase = PLAYER_TURN;
  phaseAt = 0;
  nextCpuAt = millis();
  tft.fillScreen(tft.color565(16, 91, 65));
  drawStaticTable();
  markDirty();
  drawAllDynamic();
  Serial.println(F("Bluff game started. Select cards with joystick, A marks, B plays, C challenges."));
}

void pushToPile(uint8_t id) {
  if (pileCount < DECK_SIZE) pileCards[pileCount++] = id;
}

void removeHumanMarked(uint8_t &playedCount) {
  playedCount = 0;
  for (uint8_t i = 0; i < handCount[0];) {
    if (marked[i]) {
      if (playedCount < 4) lastPlayedCards[playedCount++] = hands[0][i];
      for (uint8_t j = i; j + 1 < handCount[0]; ++j) {
        hands[0][j] = hands[0][j + 1];
        marked[j] = marked[j + 1];
      }
      --handCount[0];
    } else ++i;
  }
  memset(marked, 0, sizeof(marked));
  if (handCount[0] == 0) cursor = handWindow = 0;
  else if (cursor >= handCount[0]) cursor = handCount[0] - 1;
  sortHumanHand();
}

void playHumanCards() {
  uint8_t selectedCount = 0;
  for (uint8_t i = 0; i < handCount[0]; ++i) if (marked[i]) ++selectedCount;
  if (selectedCount == 0) {
    if (handCount[0] == 0) return;
    marked[cursor] = true;
    claimRank = cardRank(hands[0][cursor]);
    selectedCount = 1;
  }
  if (selectedCount > 4) {
    tft.fillRect(12, 186, 260, 18, tft.color565(16, 91, 65));
    ChineseText::draw(tft, 18, 188, "最多選擇四張牌", TFT_YELLOW);
    return;
  }
  lastActor = 0;
  lastClaimRank = claimRank;
  removeHumanMarked(lastPlayedCount);
  lastClaimCount = lastPlayedCount;
  lastPlayWasBluff = false;
  for (uint8_t i = 0; i < lastPlayedCount; ++i) {
    if (cardRank(lastPlayedCards[i]) != lastClaimRank) lastPlayWasBluff = true;
    pushToPile(lastPlayedCards[i]);
  }
  beginResponseWindow();
}

void removeCpuCard(uint8_t player, uint8_t index) {
  for (uint8_t j = index; j + 1 < handCount[player]; ++j) hands[player][j] = hands[player][j + 1];
  --handCount[player];
}

void playCpuTurn() {
  const uint8_t player = currentPlayer;
  if (handCount[player] == 0) {
    winner = (int8_t)player;
    phase = GAME_OVER;
    markDirty();
    return;
  }
  uint8_t counts[13] = {};
  for (uint8_t i = 0; i < handCount[player]; ++i) ++counts[cardRank(hands[player][i])];
  uint8_t best = 0;
  for (uint8_t r = 1; r < 13; ++r) if (counts[r] > counts[best]) best = r;
  const bool chooseTruth = counts[best] > 0 && random(0, 100) < 78;
  lastClaimRank = chooseTruth ? best : (uint8_t)random(0, 13);
  uint8_t count = (uint8_t)(1 + random(0, 3));
  if (count > handCount[player]) count = handCount[player];
  if (chooseTruth && count > counts[lastClaimRank]) count = counts[lastClaimRank];
  if (count == 0) count = 1;

  lastActor = player;
  lastPlayedCount = 0;
  lastClaimCount = count;
  lastPlayWasBluff = false;
  for (uint8_t n = 0; n < count; ++n) {
    uint8_t index = 0;
    if (chooseTruth) {
      for (uint8_t i = 0; i < handCount[player]; ++i) {
        if (cardRank(hands[player][i]) == lastClaimRank) { index = i; break; }
      }
    } else {
      index = (uint8_t)random(0, handCount[player]);
    }
    const uint8_t id = hands[player][index];
    lastPlayedCards[lastPlayedCount++] = id;
    if (cardRank(id) != lastClaimRank) lastPlayWasBluff = true;
    pushToPile(id);
    removeCpuCard(player, index);
  }
  beginResponseWindow();
  Serial.printf("CPU %u claimed %u x %s (%s)\n", player, count, RANKS[lastClaimRank], lastPlayWasBluff ? "bluff" : "truth");
}

void advanceTurn() {
  if (handCount[lastActor] == 0) {
    winner = (int8_t)lastActor;
    phase = GAME_OVER;
    markDirty();
    return;
  }
  currentPlayer = (uint8_t)((lastActor + 1) % PLAYER_COUNT);
  if (currentPlayer == 0) {
    phase = PLAYER_TURN;
    claimRank = bestRankInHand(0);
    markDirty();
  } else {
    phase = CPU_TURN_WAIT;
    nextCpuAt = millis() + CPU_THINK_MS;
    markDirty();
  }
}

void acceptClaim() {
  advanceTurn();
}

void challenge(uint8_t caller) {
  challengeCaller = caller;
  phase = CHALLENGE_REVEAL;
  phaseAt = millis();
  markDirty();
}

void resolveChallenge() {
  const uint8_t collector = lastPlayWasBluff ? lastActor : challengeCaller;
  for (uint8_t i = 0; i < pileCount && handCount[collector] < DECK_SIZE; ++i)
    hands[collector][handCount[collector]++] = pileCards[i];
  pileCount = 0;
  if (collector == 0) sortHumanHand();

  resultWasBluff = lastPlayWasBluff;
  phase = CHALLENGE_RESULT;
  winner = (!lastPlayWasBluff && handCount[lastActor] == 0) ? (int8_t)lastActor : -1;
  phaseAt = millis();
  markDirty();
}

void finishChallengeResult() {
  if (winner >= 0) {
    phase = GAME_OVER;
    markDirty();
    return;
  }
  currentPlayer = (uint8_t)((lastActor + 1) % PLAYER_COUNT);
  if (currentPlayer == 0) {
    phase = PLAYER_TURN;
    claimRank = bestRankInHand(0);
  } else {
    phase = CPU_TURN_WAIT;
    nextCpuAt = millis() + CPU_THINK_MS;
  }
  markDirty();
}

void markCurrentCard() {
  if (handCount[0] == 0) return;
  uint8_t count = 0;
  for (uint8_t i = 0; i < handCount[0]; ++i) if (marked[i]) ++count;
  if (!marked[cursor] && count >= 4) return;
  marked[cursor] = !marked[cursor];
  markDirty();
}

void handleJoystick(uint32_t now) {
  if (now < nextJoyAt) return;
  const int rawX = analogRead(34) - joyXCenter;
  const int dx = -rawX;
  const int dy = analogRead(35) - joyYCenter;
  bool changed = false;
  if (dx < -JOY_DEADZONE && handCount[0] > 0) {
    if (cursor > 0) --cursor;
    else if (cursor == 0) cursor = handCount[0] - 1;
    changed = true;
  } else if (dx > JOY_DEADZONE && handCount[0] > 0) {
    cursor = (uint8_t)((cursor + 1) % handCount[0]);
    changed = true;
  }
  if (dy < -JOY_DEADZONE) {
    claimRank = (uint8_t)((claimRank + 12) % 13);
    changed = true;
  } else if (dy > JOY_DEADZONE) {
    claimRank = (uint8_t)((claimRank + 1) % 13);
    changed = true;
  }
  if (changed) { nextJoyAt = now + JOY_REPEAT_MS; markDirty(); }
}

void begin() {
  Serial.begin(115200);
  pinMode(13, OUTPUT);
  joyButton.begin(25);
  buttonA.begin(26);
  buttonB.begin(27);
  buttonC.begin(33);
  bEdgesSeen = bPressEdges;
  bLastEventAt = millis() - DEBOUNCE_MS;
#if defined(ARDUINO_ARCH_ESP32)
  attachInterrupt(digitalPinToInterrupt(27), onBPressed, FALLING);
#endif
  analogReadResolution(12);
  uint32_t sx = 0, sy = 0;
  for (uint8_t i = 0; i < 24; ++i) {
    sx += analogRead(34);
    sy += analogRead(35);
    delay(3);
  }
  joyXCenter = sx / 24;
  joyYCenter = sy / 24;
  randomSeed((uint32_t)esp_random());

  tft.init();
  tft.setRotation(1);
  tft.fillScreen(tft.color565(16, 91, 65));
  Wire.begin(32, 17);
  Wire.setClock(400000);
  oledReady = oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  if (oledReady) { oled.clearDisplay(); oled.display(); }
  startGame();
  Serial.println(F("BLUFF card game ready."));
}

void tick() {
  const uint32_t now = millis();
  const bool aPressed = buttonA.pressed();
  const bool bPolled = buttonB.pressed();
  const uint32_t bEdges = bPressEdges;
  const bool bEdgePending = bEdges != bEdgesSeen;
  bEdgesSeen = bEdges;
  const bool bPressed = (bPolled || bEdgePending) && now - bLastEventAt >= DEBOUNCE_MS;
  if (bPressed) bLastEventAt = now;
  const bool cPressed = buttonC.pressed();
  const bool swPressed = joyButton.pressed();

  // A short press selects a card. Holding A is an alternative to B for playing.
  bool aLongPressed = false;
  if (digitalRead(26) == LOW) {
    if (!aHoldActive) { aHoldActive = true; aHoldHandled = false; aHeldSince = now; }
    if (!aHoldHandled && now - aHeldSince >= 900) {
      aHoldHandled = true;
      aLongPressed = true;
    }
  } else { aHoldActive = false; aHoldHandled = false; }

  if (winner >= 0 && phase == GAME_OVER && cPressed) {
    startGame();
  } else if (phase == PLAYER_TURN) {
    handleJoystick(now);
    if (aPressed || swPressed) { markCurrentCard(); Serial.printf("Bluff: marked card %u\n", cursor); }
    if (bPressed || aLongPressed) { Serial.println(F("Bluff: play pressed, playing cards")); playHumanCards(); }
  } else if (phase == CPU_TURN_WAIT && now >= nextCpuAt) {
    playCpuTurn();
  } else if (phase == RESPONSE_WINDOW) {
    if (lastActor != 0 && cPressed) challenge(0);
    else if (bPressed) acceptClaim();
    else if (aiWillChallenge && now >= aiChallengeAt) challenge(aiChallenger);
    else if (now >= responseEndsAt) acceptClaim();
  } else if (phase == CHALLENGE_REVEAL && now - phaseAt >= REVEAL_MS) {
    resolveChallenge();
  } else if (phase == CHALLENGE_RESULT && now - phaseAt >= REVEAL_MS) {
    finishChallengeResult();
  }

  if (dirty) drawAllDynamic();
  updateOled(now);
  delay(2);
}

} // namespace BluffGame
