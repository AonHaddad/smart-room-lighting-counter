// Minimal host-side mock of the Arduino core, used only by test/test_firmware.cpp.
// It simulates pins, time, the Serial port and tone() so the sketch logic can be
// exercised on a PC. It does NOT model electrical behaviour or real timing.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <deque>
#include <vector>

typedef uint8_t byte;
typedef bool boolean;

#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define A0 14
#define LED_BUILTIN 13

class __FlashStringHelper;
#define F(s) (reinterpret_cast<const __FlashStringHelper *>(s))

template <typename T> inline T max(T a, T b) { return a > b ? a : b; }
template <typename T> inline T min(T a, T b) { return a < b ? a : b; }

namespace sim {
extern unsigned long now;
extern int pinLevel[20];        // level the outside world drives / pin outputs
extern int pinModeOf[20];       // -1 = never configured
extern int analogValue[20];
extern bool everOutput[20];     // pin was ever configured as OUTPUT
extern int levelWhenFirstOutput[20];
extern unsigned int lastToneHz;
extern int toneCount;
extern std::string serialOut;
extern std::deque<char> serialIn;
}  // namespace sim

inline unsigned long millis() { return sim::now; }
inline void delay(unsigned long ms) { sim::now += ms; }

inline void pinMode(uint8_t pin, uint8_t mode) {
  if (mode == OUTPUT && !sim::everOutput[pin]) {
    sim::everOutput[pin] = true;
    sim::levelWhenFirstOutput[pin] = sim::pinLevel[pin];
  }
  sim::pinModeOf[pin] = mode;
}
inline void digitalWrite(uint8_t pin, uint8_t val) { sim::pinLevel[pin] = val ? HIGH : LOW; }
inline int digitalRead(uint8_t pin) { return sim::pinLevel[pin]; }
inline int analogRead(uint8_t pin) { return sim::analogValue[pin]; }
inline void tone(uint8_t, unsigned int hz, unsigned long = 0) {
  sim::lastToneHz = hz;
  sim::toneCount++;
}

class MockSerial {
 public:
  void begin(unsigned long) {}
  int available() { return (int)sim::serialIn.size(); }
  int read() {
    if (sim::serialIn.empty()) return -1;
    char c = sim::serialIn.front();
    sim::serialIn.pop_front();
    return c;
  }
  void print(const char *s) { sim::serialOut += s; }
  void print(const __FlashStringHelper *s) { sim::serialOut += reinterpret_cast<const char *>(s); }
  void print(char c) { sim::serialOut += c; }
  void print(unsigned char v) { sim::serialOut += std::to_string((unsigned)v); }
  void print(int v) { sim::serialOut += std::to_string(v); }
  void print(unsigned int v) { sim::serialOut += std::to_string(v); }
  void print(long v) { sim::serialOut += std::to_string(v); }
  void print(unsigned long v) { sim::serialOut += std::to_string(v); }
  template <typename T> void println(T v) { print(v); sim::serialOut += "\n"; }
  void println() { sim::serialOut += "\n"; }
};
extern MockSerial Serial;
