#include <Arduino.h>
#include <Wire.h>
#include <TFT_eSPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "../GameConsole/MarioModule.h"
#include <cassert>
#include <cstdio>
using namespace MarioGame;

static void positionForStomp() {
  hero.x = boss.x + 5;
  hero.y = boss.y - playerHeight() + 2;
  hero.vy = 100;
  hero.invulnerableUntil = 0;
}

int main() {
  startPlatformer();
  for (int i = 0; i < ENEMY_COUNT; ++i) enemies[i].alive = false;
  hero.x = WORLD_W - 30;
  hero.y = GROUND_ROW * TILE - playerHeight();
  hero.vx = hero.vy = 0;
  updateGame(0);
  assert(state == RUNNING && boss.alive && checkpointX == 2288);

  positionForStomp();
  updateBoss(0, boss.y - 1);
  assert(boss.health == 2 && boss.alive && hero.vy < 0);
  positionForStomp();
  updateBoss(0, boss.y - 1);
  assert(boss.health == 2); // One contact cannot count twice.
  for (int health = 1; health >= 0; --health) {
    boss.invulnerableUntil = 0;
    positionForStomp();
    updateBoss(0, boss.y - 1);
    assert(boss.health == health);
  }
  assert(!boss.alive && score >= 1900);
  hero.x = WORLD_W - 30;
  hero.y = GROUND_ROW * TILE - playerHeight();
  hero.vx = hero.vy = 0;
  updateGame(0);
  assert(state == LEVEL_CLEAR);

  startPlatformer();
  assert(boss.alive && boss.health == BOSS_MAX_HEALTH);
  hero.big = true;
  hero.x = boss.x; hero.y = boss.y; hero.vy = 0;
  const int initialLives = lives;
  updateBoss(0, boss.y + 8);
  assert(!hero.big && lives == initialLives);
  hero.invulnerableUntil = 0;
  hero.x = boss.x; hero.y = boss.y; hero.vy = 0;
  updateBoss(0, boss.y + 8);
  assert(lives == initialLives - 1 && hero.x == checkpointX);

  startPlatformer();
  inBonusRoom = true;
  positionForStomp();
  updateBoss(0, boss.y - 1);
  assert(boss.health == BOSS_MAX_HEALTH);
  inBonusRoom = false;
  hero.x = 40;
  boss.x = BOSS_MIN_X;
  boss.direction = -1;
  updateBoss(1, 0);
  assert(boss.x == BOSS_MIN_X && boss.direction == 1);
  boss.x = BOSS_MAX_X;
  updateBoss(1, 0);
  assert(boss.x == BOSS_MAX_X && boss.direction == -1);
  puts("PASS: boss gate, three stomps, damage, reset and bonus room isolation");
}
