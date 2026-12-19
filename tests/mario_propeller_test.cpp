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
  startPlatformer();
  for (int i = 0; i < ENEMY_COUNT; ++i) enemies[i].alive = false;
  hero.x = 16; hero.y = GROUND_ROW * TILE - PLAYER_H;
  powerUps[0] = {hero.x, hero.y, 0, 0, true, true};
  updatePowerUps(0);
  assert(hero.propeller && hero.big && !powerUps[0].active);
  jump();
  assert(hero.vy == -390 && !hero.flightUsed);
  hero.onGround = false;
  hero.y -= 30;
  hero.vy = 10;
  jump();
  assert(hero.vy == -350 && hero.flightUsed);
  hero.vy = 50;
  jump();
  assert(hero.vy == 50); // Cannot fly a second time before landing.
  buttonC.stableHigh = false;
  hero.vy = 300;
  updateGame(0.01f);
  assert(hero.vy <= 100);
  buttonC.stableHigh = true;
  hero.y = GROUND_ROW * TILE - playerHeight();
  hero.vy = 20; hero.onGround = false;
  for (int i = 0; i < 20 && !hero.onGround; ++i) updateGame(0.01f);
  assert(hero.onGround && !hero.flightUsed);
  const int oldLives = lives;
  enemies[0] = {hero.x, hero.y, hero.x, hero.x, 0, 1, true};
  hero.vy = 0; hero.invulnerableUntil = 0;
  updateEnemies(0, hero.y + playerHeight());
  assert(!hero.propeller && !hero.big && lives == oldLives);
  startPlatformer();
  assert(!hero.propeller && !hero.flightUsed);
  puts("PASS: propeller pickup, flight, glide, landing and damage");
}
