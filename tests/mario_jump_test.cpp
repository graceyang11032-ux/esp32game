#include <Arduino.h>
#include <Wire.h>
#include <TFT_eSPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "../GameConsole/MarioModule.h"
#include <cassert>
#include <cstdio>
using namespace MarioGame;
int main() {
  assert(PLAYER_W == 16 && PLAYER_H == 32);
  for (int block = 0; block < QUESTION_COUNT; ++block) {
    startPlatformer();
    for (int e = 0; e < ENEMY_COUNT; ++e) enemies[e].alive = false;
    for (int c = 0; c < COIN_COUNT; ++c) coins[c].taken = true;
    for (int t = 0; t < TREASURE_COUNT; ++t) treasures[t].taken = true;
    hero.x = QUESTION_BLOCKS[block].x * TILE;
    hero.y = GROUND_ROW * TILE - PLAYER_H;
    hero.onGround = true;
    assert(!overlapsSolid(hero.x, hero.y));
    const uint32_t before = score;
    jump();
    for (int frame = 0; frame < 100 && !questionUsed[block]; ++frame) updateGame(0.01f);
    assert(questionUsed[block]);
    assert(score == before + 100);
    assert(powerUps[block].active);
    if (block == 1) assert(powerUps[block].propeller);
    hero.y = GROUND_ROW * TILE - PLAYER_H;
    hero.vy = 0;
    hero.onGround = true;
    const uint32_t afterFirst = score;
    jump();
    for (int frame = 0; frame < 50; ++frame) updateGame(0.01f);
    assert(score == afterFirst);
  }
  startPlatformer();
  for (int e = 0; e < ENEMY_COUNT; ++e) enemies[e].alive = false;
  hero.x = 40; hero.y = GROUND_ROW * TILE - PLAYER_H;
  powerUps[0] = {hero.x, hero.y, 0, 0, true};
  updatePowerUps(0);
  assert(hero.big && playerWidth() == MARIO_BIG_W && playerHeight() == MARIO_BIG_H);
  assert(!powerUps[0].active);
  const int oldLives = lives;
  enemies[0] = {hero.x, hero.y, hero.x, hero.x, 0, 1, true};
  hero.vy = 0;
  hero.invulnerableUntil = 0;
  updateEnemies(0, hero.y + playerHeight());
  assert(!hero.big && lives == oldLives && playerHeight() == PLAYER_H);
  // Every pipe enters a distinct themed bonus room and returns to itself.
  for (int form = 0; form < 2; ++form) {
    for (int i = 0; i < 6; ++i) {
      startPlatformer();
      hero.big = form != 0;
      hero.x = PIPE_COLUMNS[i] * TILE + (2 * TILE - playerWidth()) / 2.0f;
      hero.y = (GROUND_ROW - 2) * TILE - playerHeight();
      hero.vy = 0;
      assert(tryEnterPipe());
      assert(inBonusRoom && bonusRoom == i / 2 && returnPipe == i);
      assert(hero.x == 24 && !overlapsSolid(hero.x, hero.y));
      // The exit can be used beside the pipe as well as from its top.
      hero.x = BONUS_EXIT_COL * TILE - playerWidth() - 1;
      hero.y = GROUND_ROW * TILE - playerHeight();
      assert(pipeNearHero() == 0 && tryEnterPipe(pipeNearHero()));
      assert(!inBonusRoom && hero.x >= PIPE_COLUMNS[i] * TILE);
      assert(hero.x + playerWidth() <= (PIPE_COLUMNS[i] + 2) * TILE);
      assert(!overlapsSolid(hero.x, hero.y));
    }
  }
  startPlatformer();
  hero.x = PIPE_COLUMNS[0] * TILE - playerWidth() - 1;
  hero.y = GROUND_ROW * TILE - playerHeight();
  assert(tryEnterPipe(pipeNearHero()) && inBonusRoom);
  hero.x = BONUS_COIN_START[0].x; hero.y = BONUS_COIN_START[0].y;
  updateCoins();
  assert(bonusCoinTaken[0][0]);
  assert(tryEnterPipe(0) && !inBonusRoom);
  assert(tryEnterPipe(0) && inBonusRoom && bonusCoinTaken[0][0]);
  // Test the real input loop while standing alongside the first pipe.
  startPlatformer();
  joySwitch.begin(25); buttonA.begin(26); buttonB.begin(27); buttonC.begin(33);
  joyXCenter = joyYCenter = 2048;
  for (int e = 0; e < ENEMY_COUNT; ++e) enemies[e].alive = false;
  hero.x = PIPE_COLUMNS[0] * TILE - playerWidth() - 5;
  hero.y = GROUND_ROW * TILE - playerHeight();
  hero.vy = 0; hero.onGround = true;
  mockPins.state[25] = LOW;
  for (int i = 0; i < 100 && !inBonusRoom; ++i) tick();
  assert(inBonusRoom && bonusRoom == 0);
  mockPins.state[25] = HIGH;
  for (int i = 0; i < 100; ++i) tick();
  hero.x = BONUS_EXIT_COL * TILE - playerWidth() - 1;
  hero.y = GROUND_ROW * TILE - playerHeight();
  hero.vy = 0; hero.onGround = true;
  mockPins.state[25] = LOW;
  for (int i = 0; i < 100 && inBonusRoom; ++i) tick();
  assert(!inBonusRoom && returnPipe == 0);
  mockPins.state[25] = HIGH;
  // Treasure rewards are collected once and treasure boxes reset for a new game.
  startPlatformer();
  hero.x = TREASURE_START[0].x; hero.y = TREASURE_START[0].y;
  const int beforeLife = lives;
  updateTreasures();
  assert(treasures[0].taken && lives == beforeLife + 1 && score == 500);
  updateTreasures();
  assert(lives == beforeLife + 1 && score == 500);
  hero.x = 40;
  enemies[FLYING_ENEMY_START].y = 90;
  updateEnemies(0, hero.y + playerHeight());
  assert(enemies[FLYING_ENEMY_START].y >= 113 && enemies[FLYING_ENEMY_START].y <= 137);
  // Physical down is below centre and never jumps in open ground.
  startPlatformer();
  joySwitch.begin(25); buttonA.begin(26); buttonC.begin(33);
  hero.x = 40; hero.y = GROUND_ROW * TILE - playerHeight(); hero.onGround = true;
  mockAnalog.state[35] = 400;
  for (int i = 0; i < 100; ++i) tick();
  assert(hero.y >= GROUND_ROW * TILE - playerHeight() && !inBonusRoom);
  // Down or waiting beside/on a pipe never enters without a fresh SW press.
  hero.x = PIPE_COLUMNS[0] * TILE - playerWidth() - 1;
  for (int i = 0; i < 1200; ++i) tick();
  assert(!inBonusRoom);
  hero.x = PIPE_COLUMNS[0] * TILE + 2;
  hero.y = (GROUND_ROW - 2) * TILE - playerHeight();
  hero.vy = 0; hero.onGround = true;
  for (int i = 0; i < 1200; ++i) tick();
  assert(!inBonusRoom);
  mockAnalog.state[35] = 2048;
  // A pauses, resumes, and C jumps when away from a pipe.
  startPlatformer();
  buttonA.begin(26); buttonC.begin(33);
  mockPins.state[26] = LOW;
  for (int i = 0; i < 100 && state != PAUSED; ++i) tick();
  assert(state == PAUSED);
  mockPins.state[26] = HIGH;
  for (int i = 0; i < 100; ++i) tick();
  mockPins.state[26] = LOW;
  for (int i = 0; i < 100 && state != RUNNING; ++i) tick();
  assert(state == RUNNING);
  mockPins.state[26] = HIGH;
  for (int i = 0; i < 100; ++i) tick();
  mockPins.state[33] = LOW;
  bool jumped = false;
  for (int i = 0; i < 100; ++i) { tick(); if (hero.vy < 0) { jumped = true; break; } }
  assert(jumped);
  mockPins.state[33] = HIGH;
  puts("PASS: controls, down-to-pipe, enemies, treasures, mushrooms and bonus rooms");
}
