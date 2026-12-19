#include <Arduino.h>
#include "../GameConsole/BluffModule.h"

void setup() { BluffGame::begin(); }
void loop() { BluffGame::tick(); }
