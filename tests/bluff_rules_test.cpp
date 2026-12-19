#include "../GameConsole/BluffModule.h"
#include <cassert>
#include <cstdio>
using namespace BluffGame;

void checkDeck() {
  int seen[DECK_SIZE] = {};
  int total = pileCount;
  assert(pileCount <= DECK_SIZE);
  for (int i = 0; i < pileCount; ++i) { assert(pileCards[i] < DECK_SIZE); ++seen[pileCards[i]]; }
  for (int p = 0; p < PLAYER_COUNT; ++p) {
    assert(handCount[p] <= DECK_SIZE);
    total += handCount[p];
    for (int i = 0; i < handCount[p]; ++i) { assert(hands[p][i] < DECK_SIZE); ++seen[hands[p][i]]; }
  }
  assert(total == DECK_SIZE);
  for (int i = 0; i < DECK_SIZE; ++i) assert(seen[i] == 1);
}

int main() {
  srand(4234);
  startGame();
  joyButton.begin(25); buttonA.begin(26); buttonB.begin(27); buttonC.begin(33);
  bLastEventAt = millis() - DEBOUNCE_MS;
  const uint8_t beforePress = handCount[0];
  mockPins.state[27] = 0;
  tick();
  assert(handCount[0] == beforePress - 1);
  assert(phase == RESPONSE_WINDOW);
  assert(lastClaimRank == cardRank(lastPlayedCards[0]));
  checkDeck();
  mockPins.state[27] = HIGH;
  startGame();
  buttonA.begin(26); buttonB.begin(27);
  const uint8_t beforeHeldA = handCount[0];
  mockPins.state[26] = LOW;
  for (int i = 0; i < 1000 && phase == PLAYER_TURN; ++i) tick();
  assert(phase == RESPONSE_WINDOW && handCount[0] == beforeHeldA - 1);
  mockPins.state[26] = HIGH;
  tick();
  startGame();
  const uint8_t beforeCapturedB = handCount[0];
  ++bPressEdges; // A short falling edge occurred between calls to tick().
  tick();
  assert(phase == RESPONSE_WINDOW && handCount[0] == beforeCapturedB - 1);
  for (int game = 0; game < 500; ++game) {
    startGame();
    checkDeck();
    for (int step = 0; step < 30000 && phase != GAME_OVER; ++step) {
      switch (phase) {
        case PLAYER_TURN: {
          assert(handCount[0] > 0);
          memset(marked, 0, sizeof(marked));
          const int number = 1 + rand() % (handCount[0] < 4 ? handCount[0] : 4);
          for (int k = 0; k < number; ++k) marked[k] = true;
          claimRank = cardRank(hands[0][0]);
          playHumanCards();
          assert(phase == RESPONSE_WINDOW);
          break;
        }
        case CPU_TURN_WAIT:
          assert(currentPlayer > 0 && currentPlayer < PLAYER_COUNT);
          playCpuTurn();
          break;
        case RESPONSE_WINDOW:
          if (rand() % 3 == 0) {
            const uint8_t caller = (lastActor + 1) % PLAYER_COUNT;
            const uint8_t actorBefore = handCount[lastActor];
            const uint8_t callerBefore = handCount[caller];
            const uint8_t pileBefore = pileCount;
            const bool lied = lastPlayWasBluff;
            challenge(caller);
            resolveChallenge();
            assert(pileCount == 0);
            if (lied) assert(handCount[lastActor] == actorBefore + pileBefore);
            else assert(handCount[caller] == callerBefore + pileBefore);
          } else acceptClaim();
          break;
        case CHALLENGE_REVEAL: resolveChallenge(); break;
        case CHALLENGE_RESULT: finishChallengeResult(); break;
        case GAME_OVER: break;
      }
      checkDeck();
      if (phase == GAME_OVER) { assert(winner >= 0 && winner < PLAYER_COUNT); assert(handCount[winner] == 0); }
    }
    assert(phase == GAME_OVER);
  }
  puts("PASS: 500 simulated games, 52 unique cards preserved and challenge outcomes verified");
}
