/*
  Contactless Smart Room Lighting and Counter
  Arduino Uno

  IR1 receiver: D2       IR2 receiver: D3
  Reset button: D4       Relay: D8
  Buzzer: D9             LDR: A0
  I2C LCD: SDA A4, SCL A5
*/


// LCD communication libraries
#include <Wire.h>
#include <hd44780.h>
#include <hd44780ioClass/hd44780_I2Cexp.h>

// LCD object
hd44780_I2Cexp lcd;

// Pin assignments
const byte IR1_PIN = 11;
const byte IR2_PIN = 13;
const byte RESET_BUTTON_PIN = 4;
const byte RELAY_PIN = 8;
const byte BUZZER_PIN = 9;
const byte LDR_PIN = A0;
// LDR thresholds for light control
const int DARK_THRESHOLD = 500;
const int LIGHT_HYSTERESIS = 30;

// Timing values in milliseconds
const unsigned long IR_DEBOUNCE_MS = 20;
const unsigned long BUTTON_DEBOUNCE_MS = 40;
const unsigned long SECOND_BEAM_TIMEOUT_MS = 4000;
const unsigned long CROSSING_TIMEOUT_MS = 8000;
// IR signal levels measured during calibration
byte ir1ClearLevel = HIGH;
byte ir2ClearLevel = HIGH;

// Stores the latest and stable IR readings
byte candidateMask = 0;
byte stableMask = 0;
unsigned long candidateSince = 0;

// Current occupancy, total entries and exits
int people = 0;
unsigned long totalIn = 0;
unsigned long totalOut = 0;
int lightValue = 0;
bool isDark = false;
bool lightOn = false;

// States used to track the order of IR signals
enum PassageState {
  IDLE,
  ENTER_WAIT_SECOND,
  ENTER_WAIT_CLEAR,
  EXIT_WAIT_SECOND,
  EXIT_WAIT_CLEAR,
  WAIT_CLEAR
};
PassageState passageState = IDLE;
unsigned long passageStartedAt = 0;

// Button readings for debounce
bool buttonRaw = false;
bool buttonStable = false;
unsigned long buttonChangedAt = 0;

// LCD and Serial Monitor update timers
unsigned long lastLcdAt = 0;
unsigned long lastSerialAt = 0;

// Writes one line to the 16x2 LCD
void displayRow(byte row, const char *s) {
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

// Reads the normal IR signal while both beams are clear
void calibrateClearBeams() {
  displayRow(0, "Calibrating IR");
  displayRow(1, "Keep beams clear");
  Serial.println(F("CALIBRATION: keep both beams clear and aligned"));

  // Take 40 readings from each IR receiver
  byte high1 = 0;
  byte high2 = 0;
  for (byte i = 0; i < 40; i++) {
    if (digitalRead(IR1_PIN) == HIGH) high1++;
    if (digitalRead(IR2_PIN) == HIGH) high2++;
    delay(10);
  }
  // Use the most common reading as the clear level
  ir1ClearLevel = (high1 >= 20) ? HIGH : LOW;
  ir2ClearLevel = (high2 >= 20) ? HIGH : LOW;

  candidateMask = 0;
  stableMask = 0;
  candidateSince = millis();
  passageState = IDLE;
  passageStartedAt = millis();

  Serial.print(F("IR1 clear level: "));
  Serial.println(ir1ClearLevel == HIGH ? F("HIGH") : F("LOW"));
  Serial.print(F("IR2 clear level: "));
  Serial.println(ir2ClearLevel == HIGH ? F("HIGH") : F("LOW"));
  Serial.println(F("Ready. Block IR1 only, then IR2 only, to check."));
}

// Convert the two IR signals into a value from 0 to 3
byte readBrokenMask() {
  byte mask = 0;
  if (digitalRead(IR1_PIN) != ir1ClearLevel) mask |= 1;
  if (digitalRead(IR2_PIN) != ir2ClearLevel) mask |= 2;
  return mask;
}

// Increase the inside count and entry total, then beep
void countEntry() {
  people++;
  totalIn++;
  Serial.print(F("ENTRY +1, People="));
  Serial.println(people);
  tone(BUZZER_PIN, 2200, 130);
}

// Decrease the inside count, increase exits, then beep
void countExit() {
  if (people > 0) people--;
  totalOut++;
  Serial.print(F("EXIT -1, People="));
  Serial.println(people);
  tone(BUZZER_PIN, 1600, 130);
}

// Track IR1 followed by IR2 for entry, and IR2 followed by IR1 for exit
void updateCounter(unsigned long now) {
  byte rawMask = readBrokenMask();
  // Filter short changes in the IR signals
  if (rawMask != candidateMask) {
    candidateMask = rawMask;
    candidateSince = now;
  }
  if (candidateMask != stableMask &&
      now - candidateSince >= IR_DEBOUNCE_MS) {
    stableMask = candidateMask;
  }

  // Check the order of the blocked beams
  switch (passageState) {
    // Wait for the first blocked beam
    case IDLE:
      if (stableMask == 1) {
        passageState = ENTER_WAIT_SECOND;
        passageStartedAt = now;
      } else if (stableMask == 2) {
        passageState = EXIT_WAIT_SECOND;
        passageStartedAt = now;
      } else if (stableMask == 3) {
        passageState = WAIT_CLEAR;
      }
      break;

    // IR1 detected first; wait for IR2
    case ENTER_WAIT_SECOND:
      if (stableMask & 2) {
        passageState = ENTER_WAIT_CLEAR;
      } else if (now - passageStartedAt > SECOND_BEAM_TIMEOUT_MS) {
        passageState = WAIT_CLEAR;
      }
      break;

    // IR2 detected first; wait for IR1
    case EXIT_WAIT_SECOND:
      if (stableMask & 1) {
        passageState = EXIT_WAIT_CLEAR;
      } else if (now - passageStartedAt > SECOND_BEAM_TIMEOUT_MS) {
        passageState = WAIT_CLEAR;
      }
      break;

    // Count entry once both beams are clear
    case ENTER_WAIT_CLEAR:
      if (stableMask == 0) {
        countEntry();
        passageState = IDLE;
      } else if (now - passageStartedAt > CROSSING_TIMEOUT_MS) {
        passageState = WAIT_CLEAR;
      }
      break;

    // Count exit once both beams are clear
    case EXIT_WAIT_CLEAR:
      if (stableMask == 0) {
        countExit();
        passageState = IDLE;
      } else if (now - passageStartedAt > CROSSING_TIMEOUT_MS) {
        passageState = WAIT_CLEAR;
      }
      break;

    // Reset the sequence when both beams are clear
    case WAIT_CLEAR:
      if (stableMask == 0) passageState = IDLE;
      break;
  }
}

// Reset the people, entry and exit counters
void resetCounter() {
  people = 0;
  totalIn = 0;
  totalOut = 0;
  passageState = (stableMask == 0) ? IDLE : WAIT_CLEAR;
  Serial.println(F("RESET: all counters = 0"));
  tone(BUZZER_PIN, 2600, 250);
}

// Read the reset button on D4 and ignore button bounce
void updateResetButton(unsigned long now) {
  bool pressed = (digitalRead(RESET_BUTTON_PIN) == LOW);
  if (pressed != buttonRaw) {
    buttonRaw = pressed;
    buttonChangedAt = now;
  }
  if (now - buttonChangedAt >= BUTTON_DEBOUNCE_MS &&
      buttonRaw != buttonStable) {
    buttonStable = buttonRaw;
    if (buttonStable) resetCounter();
  }
}

// Turn on the relay only if it is dark and entries exceed exits
void updateLighting() {
  // Read the LDR connected to A0
  lightValue = analogRead(LDR_PIN);
  if (lightValue < DARK_THRESHOLD - LIGHT_HYSTERESIS) isDark = true;
  if (lightValue > DARK_THRESHOLD + LIGHT_HYSTERESIS) isDark = false;

  // Light ON when at least one entry is not matched by an exit
  lightOn = (totalIn > totalOut && isDark);
  // Relay is active LOW; its contacts control the LED
  digitalWrite(RELAY_PIN, lightOn ? LOW : HIGH);
}

// Show the counters and lighting status on LCD and Serial Monitor
void updateDisplayAndDebug(unsigned long now) {
  // Refresh the LCD every 250 ms
  if (now - lastLcdAt >= 250) {
    lastLcdAt = now;
    char line[32];
    snprintf(line, sizeof(line), "People:%d LED:%s", people,
             lightOn ? "ON" : "OFF");
    displayRow(0, line);
    snprintf(line, sizeof(line), "In:%lu Out:%lu L:%d",
             totalIn, totalOut, lightValue);
    displayRow(1, line);
  }

  // Print sensor readings every 500 ms
  if (now - lastSerialAt >= 500) {
    lastSerialAt = now;
    Serial.print(F("IR1="));
    Serial.print((stableMask & 1) ? F("BLOCKED") : F("clear"));
    Serial.print(F(" IR2="));
    Serial.print((stableMask & 2) ? F("BLOCKED") : F("clear"));
    Serial.print(F(" People=")); Serial.print(people);
    Serial.print(F(" In=")); Serial.print(totalIn);
    Serial.print(F(" Out=")); Serial.print(totalOut);
    Serial.print(F(" LDR=")); Serial.print(lightValue);
    Serial.print(F(" Dark=")); Serial.print(isDark ? F("YES") : F("NO"));
    Serial.print(F(" LED=")); Serial.println(lightOn ? F("ON") : F("OFF"));
  }
}

// Runs once at startup: initialize the pins, LCD and IR calibration
void setup() {
  // Keep the relay off during startup
  digitalWrite(RELAY_PIN, HIGH);
  pinMode(RELAY_PIN, OUTPUT);

  // Read the IR receivers using internal pull-up resistors
  pinMode(IR1_PIN, INPUT_PULLUP);
  pinMode(IR2_PIN, INPUT_PULLUP);
  pinMode(RESET_BUTTON_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);

  Serial.begin(9600);
  int lcdStatus = lcd.begin(16, 2);
  if (lcdStatus != 0) {
    Serial.println(F("LCD initialization failed"));
    hd44780::fatalError(lcdStatus);
  }
  lcd.backlight();
  // Calibrate with both beams unblocked
  calibrateClearBeams();

  buttonRaw = digitalRead(RESET_BUTTON_PIN) == LOW;
  buttonStable = buttonRaw;
  buttonChangedAt = millis();
  Serial.println(F("Type c + Enter to recalibrate with BOTH beams clear."));
}

// Repeatedly read sensors, update counters and control the light
void loop() {
  // Sending c from Serial Monitor recalibrates the IR sensors
  while (Serial.available() > 0) {
    char ch = Serial.read();
    if (ch == 'c' || ch == 'C') calibrateClearBeams();
  }

  // Used for sensor and button timing
  unsigned long now = millis();
  updateCounter(now);
  updateResetButton(now);
  updateLighting();
  updateDisplayAndDebug(now);
}
