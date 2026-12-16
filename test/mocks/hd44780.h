// Host-side mock of the hd44780 library: records what is written to the
// 16x2 display so tests can read the visible text back.
#pragma once
#include "Arduino.h"
#include <stdexcept>

namespace sim {
extern int lcdBeginStatus;   // value returned by lcd.begin()
extern char lcdText[2][17];  // visible characters (16 per row)
extern int lcdMaxColumnWritten;
}  // namespace sim

struct FatalErrorCalled : std::runtime_error {
  FatalErrorCalled() : std::runtime_error("hd44780::fatalError") {}
};

class hd44780 {
 public:
  int begin(uint8_t, uint8_t) { return sim::lcdBeginStatus; }
  void backlight() {}
  void setCursor(uint8_t col, uint8_t row) { col_ = col; row_ = row; }
  void print(char c) {
    if (row_ < 2 && col_ < 16) sim::lcdText[row_][col_] = c;
    if (col_ > sim::lcdMaxColumnWritten) sim::lcdMaxColumnWritten = col_;
    col_++;
  }
  // Mirrors the real library: blink LED_BUILTIN forever. The mock records the
  // pin-mode change and throws so the test can observe it.
  static void fatalError(int) {
    pinMode(LED_BUILTIN, OUTPUT);
    throw FatalErrorCalled();
  }

 private:
  uint8_t col_ = 0, row_ = 0;
};
