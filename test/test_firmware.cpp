// Host-side logic tests for the smart-room firmware.
//
// The sketch is compiled for a PC against the mocks in test/mocks/, then fed
// scripted IR-beam, button, LDR and serial inputs in simulated time.
// This checks the firmware LOGIC only. It says nothing about real sensors,
// wiring, timing on the ATmega328P, or the physical prototype.
//
// Build: see test/README.md. Define TEST_ORIGINAL to test the presentation
// firmware instead of the improved one.

#include "Arduino.h"
#include "hd44780.h"

#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <iostream>

namespace sim {
unsigned long now = 0;
int pinLevel[20];
int pinModeOf[20];
int analogValue[20];
bool everOutput[20];
int levelWhenFirstOutput[20];
unsigned int lastToneHz = 0;
int toneCount = 0;
std::string serialOut;
std::deque<char> serialIn;
int lcdBeginStatus = 0;
char lcdText[2][17];
int lcdMaxColumnWritten = -1;
}  // namespace sim

MockSerial Serial;

#ifdef TEST_ORIGINAL
#include "../firmware/original/presentation_code/presentation_code.ino"
#else
#include "../firmware/smart_room/smart_room.ino"
#endif

// ---------------------------------------------------------------------------
// Simulation helpers
// ---------------------------------------------------------------------------
// The simulated IR modules have OPPOSITE polarities on purpose:
// IR1 reads LOW when its beam is clear, IR2 reads HIGH when its beam is clear.
// Every test therefore also exercises the automatic polarity calibration.
static void setBeams(int mask) {
  sim::pinLevel[IR1_PIN] = (mask & 1) ? HIGH : LOW;
  sim::pinLevel[IR2_PIN] = (mask & 2) ? LOW : HIGH;
}

static bool fatalErrorCalled = false;

static void runFor(unsigned long ms) {
  for (unsigned long i = 0; i < ms; i++) {
    loop();
    sim::now++;
  }
}

static void boot(int ldr = 900, unsigned long startTime = 0) {
  sim::now = startTime;
  for (int i = 0; i < 20; i++) {
    sim::pinLevel[i] = LOW;
    sim::pinModeOf[i] = -1;
    sim::analogValue[i] = 0;
    sim::everOutput[i] = false;
    sim::levelWhenFirstOutput[i] = -1;
  }
  sim::analogValue[LDR_PIN] = ldr;
  sim::pinLevel[RESET_BUTTON_PIN] = HIGH;  // not pressed
  setBeams(0);
  try {
    setup();
  } catch (const FatalErrorCalled &) {
    fatalErrorCalled = true;
    return;
  }
  runFor(100);
}

// Steps through a sequence of beam masks, holding each for stepMs.
static void walk(std::initializer_list<int> masks, unsigned long stepMs = 150) {
  for (int m : masks) {
    setBeams(m);
    runFor(stepMs);
  }
}

static void pressButton(unsigned long ms) {
  sim::pinLevel[RESET_BUTTON_PIN] = LOW;
  runFor(ms);
  sim::pinLevel[RESET_BUTTON_PIN] = HIGH;
  runFor(100);
}

static std::string counts() {
  return "people=" + std::to_string((long)people) + " in=" + std::to_string(totalIn) +
         " out=" + std::to_string(totalOut);
}

#define EXPECT(cond)                                                                \
  do {                                                                              \
    if (!(cond)) return std::string("expected ") + #cond + " | " + counts();        \
  } while (0)

// ---------------------------------------------------------------------------
// Scenarios
// ---------------------------------------------------------------------------
struct Scenario {
  const char *name;
  const char *what;
  bool knownOriginalIssue;  // expected to fail on the presentation firmware
  std::function<std::string()> run;
};

static std::vector<Scenario> scenarios = {
  {"entry_basic", "IR1 -> both -> IR2 -> clear counts one entry", false, [] {
     boot(); walk({1, 3, 2, 0});
     EXPECT(people == 1 && totalIn == 1 && totalOut == 0);
     return std::string();
   }},
  {"entry_then_exit", "entry followed by exit returns occupancy to 0", false, [] {
     boot(); walk({1, 3, 2, 0}); walk({2, 3, 1, 0});
     EXPECT(people == 0 && totalIn == 1 && totalOut == 1);
     return std::string();
   }},
  {"consecutive_entries", "three entries in a row are each counted", false, [] {
     boot();
     for (int i = 0; i < 3; i++) walk({1, 3, 2, 0});
     EXPECT(people == 3 && totalIn == 3);
     return std::string();
   }},
  {"entry_small_object_gap", "object narrower than beam gap (IR1, clear, IR2, clear) counts", false, [] {
     boot(); walk({1, 0, 2, 0});
     EXPECT(people == 1 && totalIn == 1);
     return std::string();
   }},
  {"polarity_calibration", "receivers with opposite polarity are calibrated", false, [] {
     boot();
     EXPECT(ir1ClearLevel == LOW && ir2ClearLevel == HIGH);
     return std::string();
   }},
  {"turn_back_after_both_beams", "IR1 -> both -> IR1 -> clear (person turns back) is not an entry", true, [] {
     boot(); walk({1, 3, 1, 0});
     EXPECT(people == 0 && totalIn == 0);
     return std::string();
   }},
  {"exit_turn_back", "IR2 -> both -> IR2 -> clear (person turns back) is not an exit", true, [] {
     boot(); walk({1, 3, 2, 0}); walk({2, 3, 2, 0});
     EXPECT(people == 1 && totalOut == 0);
     return std::string();
   }},
  {"turn_back_before_second_beam", "IR1 only, then nothing: timeout, no count, next entry still works", false, [] {
     boot(); walk({1, 0}); runFor(5000);
     EXPECT(people == 0 && totalIn == 0 && passageState == IDLE);
     walk({1, 3, 2, 0});
     EXPECT(people == 1);
     return std::string();
   }},
  {"simultaneous_beams", "both beams broken at once is ignored (direction unknown)", false, [] {
     boot(); walk({3, 0});
     EXPECT(people == 0 && totalIn == 0 && totalOut == 0 && passageState == IDLE);
     return std::string();
   }},
  {"noise_glitch_rejected", "a 10 ms beam glitch is filtered by the 20 ms debounce", false, [] {
     boot();
     setBeams(1); runFor(10); setBeams(0); runFor(500);
     EXPECT(passageState == IDLE && stableMask == 0);
     setBeams(2); runFor(10); setBeams(0); runFor(500);
     EXPECT(passageState == IDLE && totalIn == 0 && totalOut == 0);
     return std::string();
   }},
  {"second_beam_timeout", "IR2 arriving after the 4 s timeout does not count", false, [] {
     boot(); setBeams(1); runFor(4500); walk({3, 2, 0});
     EXPECT(people == 0 && totalIn == 0 && passageState == IDLE);
     return std::string();
   }},
  {"crossing_timeout", "standing in the doorway longer than 8 s is not counted", false, [] {
     boot(); setBeams(1); runFor(200); setBeams(3); runFor(9000); walk({2, 0});
     EXPECT(people == 0 && totalIn == 0 && passageState == IDLE);
     return std::string();
   }},
  {"never_negative", "an exit from an empty room keeps occupancy at 0", false, [] {
     boot(); walk({2, 3, 1, 0});
     EXPECT(people == 0 && totalOut == 1);
     return std::string();
   }},
  {"unmatched_exit_then_entry_lights_on", "after an unmatched exit, the next entry in the dark turns the light ON", true, [] {
     boot(300); walk({2, 3, 1, 0}); walk({1, 3, 2, 0});
     EXPECT(people == 1);
     EXPECT(lightOn && sim::pinLevel[RELAY_PIN] == LOW);
     return std::string();
   }},
  {"light_occupied_dark_with_hysteresis", "light follows occupancy and darkness with 470/530 hysteresis", false, [] {
     boot(300); walk({1, 3, 2, 0});
     EXPECT(lightOn && sim::pinLevel[RELAY_PIN] == LOW);
     sim::analogValue[LDR_PIN] = 520; runFor(50);
     EXPECT(lightOn);                    // inside the band: no change
     sim::analogValue[LDR_PIN] = 540; runFor(50);
     EXPECT(!lightOn && sim::pinLevel[RELAY_PIN] == HIGH);
     sim::analogValue[LDR_PIN] = 480; runFor(50);
     EXPECT(!lightOn);                   // inside the band: no change
     sim::analogValue[LDR_PIN] = 460; runFor(50);
     EXPECT(lightOn);
     walk({2, 3, 1, 0});
     EXPECT(!lightOn && sim::pinLevel[RELAY_PIN] == HIGH);
     return std::string();
   }},
  {"light_off_when_empty", "dark but empty room keeps the light OFF", false, [] {
     boot(300); runFor(500);
     EXPECT(!lightOn && sim::pinLevel[RELAY_PIN] == HIGH);
     return std::string();
   }},
  {"relay_safe_init", "relay pin is HIGH (OFF) the moment it becomes an output", false, [] {
     boot(300);
     EXPECT(sim::levelWhenFirstOutput[RELAY_PIN] == HIGH);
     EXPECT(sim::pinLevel[RELAY_PIN] == HIGH);
     return std::string();
   }},
  {"reset_button_debounced", "button bounce is ignored; a real press clears counters", false, [] {
     boot(); walk({1, 3, 2, 0}); walk({1, 3, 2, 0});
     pressButton(10);                    // shorter than 40 ms debounce
     EXPECT(people == 2);
     pressButton(100);
     EXPECT(people == 0 && totalIn == 0 && totalOut == 0 && sim::lastToneHz == 2600);
     return std::string();
   }},
  {"reset_during_passage", "a reset in the middle of a passage does not count it afterwards", false, [] {
     boot(); walk({1, 3}); pressButton(100); walk({2, 0});
     EXPECT(people == 0 && totalIn == 0);
     return std::string();
   }},
  {"serial_recalibrate", "'c' over Serial runs calibration again", false, [] {
     boot(); sim::serialOut.clear(); sim::serialIn.push_back('c'); runFor(10);
     EXPECT(sim::serialOut.find("CALIBRATION") != std::string::npos);
     return std::string();
   }},
  {"millis_rollover", "a passage spanning the 49.7-day millis() rollover still counts", false, [] {
     boot(900, 0xFFFFFFFFUL - 1000);
     walk({1, 3, 2, 0}, 200);
     EXPECT(people == 1);
     return std::string();
   }},
  {"lcd_fits_16_columns", "with large counts, LED state and full LDR value remain visible", true, [] {
     boot(1023);
     people = 150; totalIn = 12345; totalOut = 12195;
     bool ledVisible = false, ldrVisible = false;
     for (int i = 0; i < 20; i++) {
       runFor(250);
       std::string r0(sim::lcdText[0], 16), r1(sim::lcdText[1], 16);
       if (r0.find("LED:OFF") != std::string::npos || r1.find("LED:OFF") != std::string::npos) ledVisible = true;
       if (r0.find("1023") != std::string::npos || r1.find("1023") != std::string::npos) ldrVisible = true;
     }
     EXPECT(sim::lcdMaxColumnWritten <= 15);
     EXPECT(ledVisible);
     EXPECT(ldrVisible);
     return std::string();
   }},
  {"lcd_failure_keeps_running", "if the LCD is missing, D13 is never driven and counting continues", true, [] {
     sim::lcdBeginStatus = -1;
     boot();
     EXPECT(!fatalErrorCalled);
     EXPECT(!sim::everOutput[13]);
     walk({1, 3, 2, 0});
     EXPECT(people == 1);
     return std::string();
   }},
#ifndef TEST_ORIGINAL
  {"serial_reset_command", "'r' over Serial resets the counters (v1.1 only)", false, [] {
     boot(); walk({1, 3, 2, 0}); sim::serialIn.push_back('r'); runFor(10);
     EXPECT(people == 0 && totalIn == 0);
     return std::string();
   }},
#endif
};

int main(int argc, char **argv) {
  if (argc < 2 || std::string(argv[1]) == "list") {
    for (auto &s : scenarios) std::cout << s.name << "\n";
    return 0;
  }
  for (auto &s : scenarios) {
    if (s.name != std::string(argv[1])) continue;
    std::string err = s.run();
#ifdef TEST_ORIGINAL
    const char *tag = err.empty() ? "PASS" : (s.knownOriginalIssue ? "FAIL (known issue)" : "FAIL (unexpected)");
#else
    const char *tag = err.empty() ? "PASS" : "FAIL";
#endif
    std::cout << tag << "  " << s.name << " - " << s.what;
    if (!err.empty()) std::cout << "\n      " << err;
    std::cout << "\n";
#ifdef TEST_ORIGINAL
    return (err.empty() || s.knownOriginalIssue) ? 0 : 1;
#else
    return err.empty() ? 0 : 1;
#endif
  }
  std::cerr << "unknown scenario " << argv[1] << "\n";
  return 2;
}
