#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <cstdarg>
#include <cmath>
using std::uint8_t; using std::uint16_t; using std::uint32_t; using std::int8_t;
#define F(x) x
#define HIGH 1
#define LOW 0
#define INPUT_PULLUP 2
#define OUTPUT 1
#define SSD1306_WHITE 1
#define SSD1306_SWITCHCAPVCC 2
#define TFT_WHITE 0xFFFF
#define TFT_BLACK 0
#define TFT_YELLOW 0xFFE0
#define TFT_CYAN 0x07FF
#define TFT_LIGHTGREY 0xC618
#define MC_DATUM 0
#define TL_DATUM 0
#define PROGMEM
inline uint32_t millis() { static uint32_t t = 1; return ++t; }
inline void delay(int) {}
inline void pinMode(int,int) {}
struct MockPinState { int state[40]; MockPinState() { for (int &v : state) v = HIGH; } };
inline MockPinState mockPins;
inline int digitalRead(int pin) { return mockPins.state[pin]; }
struct MockAnalogState { int state[40]; MockAnalogState() { for (int &v : state) v = 2048; } };
inline MockAnalogState mockAnalog;
inline int analogRead(int pin) { return mockAnalog.state[pin]; }
inline void analogReadResolution(int) {}
inline void tone(int,int,int) {}
template<class T> T constrain(T value, T lo, T hi) { return value < lo ? lo : value > hi ? hi : value; }
struct EspMock { uint32_t getFreeHeap() { return 300000; } };
inline EspMock ESP;
inline void randomSeed(uint32_t s) { srand(s); }
inline long random(long n) { return n ? rand() % n : 0; }
inline long random(long a,long b) { return a + random(b-a); }
inline uint32_t esp_random() { return 1234; }
struct SerialMock { void begin(int) {} template<class... A> void println(A...) {} template<class... A> void printf(A...) {} };
inline SerialMock Serial;
