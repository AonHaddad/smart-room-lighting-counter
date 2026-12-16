/*
  Contactless Smart Room Lighting & Counter  (v1.1.0)
  Board: Arduino Uno R3 (ATmega328P)

  Two IR break-beam sensors at the doorway detect the direction of each
  passage, keep a live occupancy count, and switch the room light (an LED
  through an active-low relay) only when the room is occupied AND dark.

  Pin map (matches the physical prototype)
  ----------------------------------------
    IR receiver 1 (outer beam) .. D11   INPUT_PULLUP
    IR receiver 2 (inner beam) .. D13   INPUT_PULLUP  (see note below)
    Reset push button ........... D4    INPUT_PULLUP, pressed = LOW
    Relay module (active LOW) ... D8
    Buzzer ...................... D9
    LDR voltage divider ......... A0
    I2C LCD 16x2 ................ SDA A4, SCL A5

  Note on D13: the Uno's on-board "L" LED is also on D13. On the R3 it is
  buffered, so D13 works as an input, but nothing in this firmware may
  drive D13 as an output (see the LCD-failure handling in setup()).

  Serial commands (9600 baud):  c = recalibrate IR,  r = reset counters,
                                h = help

  Libraries: Wire (built in), hd44780 by Bill Perry (hd44780_I2Cexp class).

  The original presentation firmware is kept unchanged in
  firmware/original/presentation_code/. See CHANGELOG.md for differences.
*/

#include <Wire.h>
#include <hd44780.h>
#include <hd44780ioClass/hd44780_I2Cexp.h>

// ---------------------------------------------------------------------------
// Hardware configuration
// ---------------------------------------------------------------------------
const byte IR1_PIN = 11;
const byte IR2_PIN = 13;
const byte RESET_BUTTON_PIN = 4;
const byte RELAY_PIN = 8;
const byte BUZZER_PIN = 9;
const byte LDR_PIN = A0;

const byte RELAY_ON = LOW;    // relay module is active LOW
const byte RELAY_OFF = HIGH;

// ---------------------------------------------------------------------------
// Tuning
// ---------------------------------------------------------------------------
const int DARK_THRESHOLD = 500;      // ADC counts (0..1023)
const int LIGHT_HYSTERESIS = 30;     // dark below 470, bright above 530

const unsigned long IR_DEBOUNCE_MS = 20;
const unsigned long BUTTON_DEBOUNCE_MS = 40;
const unsigned long SECOND_BEAM_TIMEOUT_MS = 4000;
const unsigned long CROSSING_TIMEOUT_MS = 8000;
const unsigned long LCD_REFRESH_MS = 250;
const unsigned long LCD_PAGE_MS = 2000;    // row 2 alternates between pages
const unsigned long SERIAL_REPORT_MS = 500;
const unsigned long SERIAL_BAUD = 9600;

const byte CALIBRATION_SAMPLES = 40;
const byte CALIBRATION_SAMPLE_MS = 10;
// A calibration is "stable" when at least this many samples agree
const byte CALIBRATION_MIN_AGREE = 36;     // 90 % of 40

const byte BEAM_1 = 0x01;   // bit set in a mask when IR1 is broken
const byte BEAM_2 = 0x02;   // bit set in a mask when IR2 is broken

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------
hd44780_I2Cexp lcd;
bool lcdOk = false;

byte ir1ClearLevel = HIGH;   // logic level of each receiver when unblocked
byte ir2ClearLevel = HIGH;

byte candidateMask = 0;      // latest raw beam mask
byte stableMask = 0;         // debounced beam mask
unsigned long candidateSince = 0;

unsigned int people = 0;     // current occupancy (never below 0)
unsigned long totalIn = 0;   // completed entries since reset
unsigned long totalOut = 0;  // completed exits since reset

int lightValue = 0;
bool isDark = false;
bool lightOn = false;

enum PassageState {
  IDLE,
  ENTER_WAIT_SECOND,   // IR1 broke first, waiting for IR2
  ENTER_WAIT_CLEAR,    // both seen in entry order, waiting for both clear
  EXIT_WAIT_SECOND,    // IR2 broke first, waiting for IR1
  EXIT_WAIT_CLEAR,     // both seen in exit order, waiting for both clear
  WAIT_CLEAR           // invalid/aborted sequence, ignore until both clear
};
PassageState passageState = IDLE;
unsigned long passageStartedAt = 0;
byte lastBlockedMask = 0;    // last non-zero mask seen during a passage

bool buttonRaw = false;
bool buttonStable = false;
unsigned long buttonChangedAt = 0;

unsigned long lastLcdAt = 0;
unsigned long lastSerialAt = 0;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
const __FlashStringHelper *stateName(PassageState s) {
  switch (s) {
    case IDLE:              return F("IDLE");
    case ENTER_WAIT_SECOND: return F("ENTER_WAIT_SECOND");
    case ENTER_WAIT_CLEAR:  return F("ENTER_WAIT_CLEAR");
    case EXIT_WAIT_SECOND:  return F("EXIT_WAIT_SECOND");
    case EXIT_WAIT_CLEAR:   return F("EXIT_WAIT_CLEAR");
    case WAIT_CLEAR:        return F("WAIT_CLEAR");
  }
  return F("?");
}

// Writes exactly 16 characters to one LCD row (pads or truncates).
void displayRow(byte row, const char *s) {
  if (!lcdOk) return;
  lcd.setCursor(0, row);
  byte i = 0;
  while (i < 16 && s[i] != '\0') {
    lcd.print(s[i]);
    i++;
  }
  while (i < 16) {
    lcd.print(' ');
    i++;
  }
}

// Caps a counter for display so that LCD fields keep a fixed width.
unsigned long capForDisplay(unsigned long value, unsigned long maxValue) {
  return value > maxValue ? maxValue : value;
}

void setRelay(bool on) {
  digitalWrite(RELAY_PIN, on ? RELAY_ON : RELAY_OFF);
}

// ---------------------------------------------------------------------------
// IR calibration and sensing
// ---------------------------------------------------------------------------
// Learns each receiver's "beam clear" logic level, so modules that output
// either HIGH or LOW when the beam is received both work.
void calibrateClearBeams() {
  displayRow(0, "Calibrating IR");
  displayRow(1, "Keep beams clear");
  Serial.println(F("CALIBRATION: keep both beams clear and aligned"));

  byte high1 = 0;
  byte high2 = 0;
  for (byte i = 0; i < CALIBRATION_SAMPLES; i++) {
    if (digitalRead(IR1_PIN) == HIGH) high1++;
    if (digitalRead(IR2_PIN) == HIGH) high2++;
    delay(CALIBRATION_SAMPLE_MS);
  }
  // Majority vote decides the clear level
  ir1ClearLevel = (high1 >= CALIBRATION_SAMPLES / 2) ? HIGH : LOW;
  ir2ClearLevel = (high2 >= CALIBRATION_SAMPLES / 2) ? HIGH : LOW;

  candidateMask = 0;
  stableMask = 0;
  candidateSince = millis();
  passageState = IDLE;
  passageStartedAt = millis();
  lastBlockedMask = 0;

  Serial.print(F("IR1 clear level: "));
  Serial.print(ir1ClearLevel == HIGH ? F("HIGH") : F("LOW"));
  Serial.print(F(" (")); Serial.print(high1);
  Serial.print(F("/")); Serial.print(CALIBRATION_SAMPLES);
  Serial.println(F(" HIGH)"));
  Serial.print(F("IR2 clear level: "));
  Serial.print(ir2ClearLevel == HIGH ? F("HIGH") : F("LOW"));
  Serial.print(F(" (")); Serial.print(high2);
  Serial.print(F("/")); Serial.print(CALIBRATION_SAMPLES);
  Serial.println(F(" HIGH)"));

  // Warn when the samples disagree: usually a misaligned or flickering beam
  byte agree1 = max(high1, (byte)(CALIBRATION_SAMPLES - high1));
  byte agree2 = max(high2, (byte)(CALIBRATION_SAMPLES - high2));
  if (agree1 < CALIBRATION_MIN_AGREE || agree2 < CALIBRATION_MIN_AGREE) {
    Serial.println(F("WARNING: unstable IR signal during calibration."));
    Serial.println(F("Check beam alignment, then type c to recalibrate."));
  }
  Serial.println(F("Ready. Block IR1 only, then IR2 only, to check."));
}

// Returns a 2-bit mask: bit 0 = IR1 broken, bit 1 = IR2 broken.
byte readBrokenMask() {
  byte mask = 0;
  if (digitalRead(IR1_PIN) != ir1ClearLevel) mask |= BEAM_1;
  if (digitalRead(IR2_PIN) != ir2ClearLevel) mask |= BEAM_2;
  return mask;
}

// ---------------------------------------------------------------------------
// Counting
// ---------------------------------------------------------------------------
void countEntry() {
  people++;
  totalIn++;
  Serial.print(F("ENTRY +1, People="));
  Serial.println(people);
  tone(BUZZER_PIN, 2200, 130);
}

void countExit() {
  totalOut++;
  if (people > 0) {
    people--;
    Serial.print(F("EXIT -1, People="));
    Serial.println(people);
  } else {
    // An exit with nobody counted inside (e.g. someone was already in the
    // room at power-up). Occupancy stays at 0 instead of going negative.
    Serial.println(F("EXIT recorded, but occupancy was already 0"));
  }
  tone(BUZZER_PIN, 1600, 130);
}

void abortPassage(const __FlashStringHelper *reason) {
  Serial.print(F("PASSAGE IGNORED: "));
  Serial.println(reason);
  passageState = WAIT_CLEAR;
}

// Finite state machine: IR1 then IR2 = entry, IR2 then IR1 = exit.
// A passage is only counted after both beams are clear again, and only if
// the last beam to be released is the far-side beam (so a person who
// steps in and then turns back is not counted).
void updateCounter(unsigned long now) {
  // Debounce: a new mask must persist for IR_DEBOUNCE_MS to be accepted
  byte rawMask = readBrokenMask();
  if (rawMask != candidateMask) {
    candidateMask = rawMask;
    candidateSince = now;
  }
  if (candidateMask != stableMask &&
      now - candidateSince >= IR_DEBOUNCE_MS) {
    stableMask = candidateMask;
  }

  if (stableMask != 0) lastBlockedMask = stableMask;

  switch (passageState) {
    case IDLE:
      if (stableMask == BEAM_1) {
        passageState = ENTER_WAIT_SECOND;
        passageStartedAt = now;
      } else if (stableMask == BEAM_2) {
        passageState = EXIT_WAIT_SECOND;
        passageStartedAt = now;
      } else if (stableMask == (BEAM_1 | BEAM_2)) {
        // Both beams broke together: direction is unknown
        abortPassage(F("both beams broken at once"));
      }
      break;

    case ENTER_WAIT_SECOND:
      if (stableMask & BEAM_2) {
        passageState = ENTER_WAIT_CLEAR;
      } else if (now - passageStartedAt > SECOND_BEAM_TIMEOUT_MS) {
        abortPassage(F("entry timeout waiting for IR2"));
      }
      break;

    case EXIT_WAIT_SECOND:
      if (stableMask & BEAM_1) {
        passageState = EXIT_WAIT_CLEAR;
      } else if (now - passageStartedAt > SECOND_BEAM_TIMEOUT_MS) {
        abortPassage(F("exit timeout waiting for IR1"));
      }
      break;

    case ENTER_WAIT_CLEAR:
      if (stableMask == 0) {
        if (lastBlockedMask & BEAM_2) {
          countEntry();
        } else {
          Serial.println(F("PASSAGE IGNORED: turned back before entering"));
        }
        passageState = IDLE;
      } else if (now - passageStartedAt > CROSSING_TIMEOUT_MS) {
        abortPassage(F("entry crossing timeout"));
      }
      break;

    case EXIT_WAIT_CLEAR:
      if (stableMask == 0) {
        if (lastBlockedMask & BEAM_1) {
          countExit();
        } else {
          Serial.println(F("PASSAGE IGNORED: turned back before exiting"));
        }
        passageState = IDLE;
      } else if (now - passageStartedAt > CROSSING_TIMEOUT_MS) {
        abortPassage(F("exit crossing timeout"));
      }
      break;

    case WAIT_CLEAR:
      if (stableMask == 0) passageState = IDLE;
      break;
  }
}

void resetCounter() {
  people = 0;
  totalIn = 0;
  totalOut = 0;
  // Never resume a half-finished passage after a reset
  passageState = (stableMask == 0) ? IDLE : WAIT_CLEAR;
  Serial.println(F("RESET: all counters = 0"));
  tone(BUZZER_PIN, 2600, 250);
}

void updateResetButton(unsigned long now) {
  bool pressed = (digitalRead(RESET_BUTTON_PIN) == LOW);
  if (pressed != buttonRaw) {
    buttonRaw = pressed;
    buttonChangedAt = now;
  }
  if (now - buttonChangedAt >= BUTTON_DEBOUNCE_MS &&
      buttonRaw != buttonStable) {
    buttonStable = buttonRaw;
    if (buttonStable) resetCounter();   // act on the press, not the release
  }
}

// ---------------------------------------------------------------------------
// Lighting
// ---------------------------------------------------------------------------
// Light is ON only while the room is occupied AND dark. Hysteresis around
// DARK_THRESHOLD stops the relay from chattering near the threshold.
void updateLighting() {
  lightValue = analogRead(LDR_PIN);
  if (lightValue < DARK_THRESHOLD - LIGHT_HYSTERESIS) isDark = true;
  if (lightValue > DARK_THRESHOLD + LIGHT_HYSTERESIS) isDark = false;

  lightOn = (people > 0) && isDark;
  setRelay(lightOn);
}

// ---------------------------------------------------------------------------
// LCD and Serial Monitor
// ---------------------------------------------------------------------------
// Every field has a fixed width, so no row exceeds 16 characters:
//   row 1: "Room:3   LED:OFF"   (occupancy, capped at 999 for display)
//   row 2: alternates "In:12   Out:11  " / "LDR:721  BRIGHT "
void updateDisplay(unsigned long now) {
  if (now - lastLcdAt < LCD_REFRESH_MS) return;
  lastLcdAt = now;

  char line[24];
  snprintf(line, sizeof(line), "Room:%-3lu LED:%s",
           capForDisplay(people, 999), lightOn ? "ON" : "OFF");
  displayRow(0, line);

  if ((now / LCD_PAGE_MS) % 2 == 0) {
    snprintf(line, sizeof(line), "In:%-4lu Out:%-4lu",
             capForDisplay(totalIn, 9999), capForDisplay(totalOut, 9999));
  } else {
    snprintf(line, sizeof(line), "LDR:%-4d %s", lightValue,
             isDark ? "DARK" : "BRIGHT");
  }
  displayRow(1, line);
}

void printSerialReport(unsigned long now) {
  if (now - lastSerialAt < SERIAL_REPORT_MS) return;
  lastSerialAt = now;

  Serial.print(F("IR1="));
  Serial.print((stableMask & BEAM_1) ? F("BLOCKED") : F("clear"));
  Serial.print(F(" IR2="));
  Serial.print((stableMask & BEAM_2) ? F("BLOCKED") : F("clear"));
  Serial.print(F(" State=")); Serial.print(stateName(passageState));
  Serial.print(F(" People=")); Serial.print(people);
  Serial.print(F(" In=")); Serial.print(totalIn);
  Serial.print(F(" Out=")); Serial.print(totalOut);
  Serial.print(F(" LDR=")); Serial.print(lightValue);
  Serial.print(F(" Dark=")); Serial.print(isDark ? F("YES") : F("NO"));
  Serial.print(F(" LED=")); Serial.println(lightOn ? F("ON") : F("OFF"));
}

void printHelp() {
  Serial.println(F("Commands: c = recalibrate IR (keep both beams clear),"));
  Serial.println(F("          r = reset counters, h = this help"));
}

void handleSerialCommands() {
  while (Serial.available() > 0) {
    char ch = (char)Serial.read();
    switch (ch) {
      case 'c': case 'C': calibrateClearBeams(); break;
      case 'r': case 'R': resetCounter(); break;
      case 'h': case 'H': case '?': printHelp(); break;
      default: break;   // ignore newline characters and anything else
    }
  }
}

// ---------------------------------------------------------------------------
// Arduino entry points
// ---------------------------------------------------------------------------
void setup() {
  // Relay OFF before the pin becomes an output, so it never clicks on at
  // power-up (writing HIGH first latches the output level).
  digitalWrite(RELAY_PIN, RELAY_OFF);
  pinMode(RELAY_PIN, OUTPUT);

  pinMode(IR1_PIN, INPUT_PULLUP);
  pinMode(IR2_PIN, INPUT_PULLUP);
  pinMode(RESET_BUTTON_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);

  Serial.begin(SERIAL_BAUD);
  Serial.println(F("Contactless Smart Room Lighting & Counter v1.1.0"));

  int lcdStatus = lcd.begin(16, 2);
  if (lcdStatus == 0) {
    lcdOk = true;
    lcd.backlight();
  } else {
    // Do NOT call hd44780::fatalError(): it drives LED_BUILTIN (D13) as an
    // output, which would fight the IR2 receiver output wired to D13.
    // Keep counting and lighting; the Serial Monitor still shows status.
    lcdOk = false;
    Serial.print(F("WARNING: LCD init failed (status "));
    Serial.print(lcdStatus);
    Serial.println(F("). Running without display."));
  }

  calibrateClearBeams();

  buttonRaw = digitalRead(RESET_BUTTON_PIN) == LOW;
  buttonStable = buttonRaw;   // a button held at boot does not reset
  buttonChangedAt = millis();
  printHelp();
}

void loop() {
  handleSerialCommands();

  unsigned long now = millis();
  updateCounter(now);
  updateResetButton(now);
  updateLighting();
  updateDisplay(now);
  printSerialReport(now);
}
