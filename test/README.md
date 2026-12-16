# Host-side logic tests

These tests compile the Arduino sketch **on a PC**, against small mock versions of the
Arduino core, `Wire` and `hd44780` headers in [`mocks/`](mocks). They then feed the
firmware scripted inputs in simulated time: IR beam patterns, button presses with
bounce, LDR readings and Serial commands. After each scenario they check the
counters, the FSM state, the relay pin and the LCD text.

The same scenarios run against both firmware versions:

| Build | Firmware |
|---|---|
| `test_improved` | [`firmware/smart_room/smart_room.ino`](../firmware/smart_room/smart_room.ino) (v1.1.0) |
| `test_original` | [`firmware/original/presentation_code/presentation_code.ino`](../firmware/original/presentation_code/presentation_code.ino) (v1.0.0), built with `-DTEST_ORIGINAL` |

## What these tests do and do not show

- ✅ They exercise the **logic**: state-machine transitions, debounce filtering,
  timeouts, counter rules, the lighting decision, relay start-up level and LCD text width.
- ❌ They do **not** model electrical behaviour, real sensor noise, the ATmega328P's
  timing, I2C, or the physical prototype. Passing here is not a hardware test.
  See [`docs/testing.md`](../docs/testing.md) for the hardware test checklist.
- ❌ They do not compile for the AVR target. Use the Arduino IDE or `arduino-cli` for that
  (both firmware versions compile for `arduino:avr:uno`; see [`docs/testing.md`](../docs/testing.md)).

## Running

Linux, macOS or WSL (g++ or clang++):

```bash
./test/run_tests.sh
```

Windows (Visual Studio developer prompt):

```bat
cd test
cl /std:c++17 /EHsc /W4 /I mocks /Fe:test_improved.exe test_firmware.cpp
cl /std:c++17 /EHsc /W4 /I mocks /DTEST_ORIGINAL /Fe:test_original.exe test_firmware.cpp
test_improved.exe list
test_improved.exe entry_basic
```

Each executable prints its scenario names with `list`, and runs one scenario when
given its name.

The simulated IR receivers use **opposite polarities** on purpose: IR1 reads LOW when
its beam is clear and IR2 reads HIGH. Every scenario therefore also exercises the
automatic polarity calibration.

## Latest result

Run on 2026-12-16 with MSVC 19.29 (Visual Studio 2019), `/W4`:

- **Improved firmware (v1.1.0):** 24 / 24 scenarios pass.
- **Original firmware (v1.0.0):** 18 / 23 pass. The 5 failures are the known issues
  fixed in v1.1.0 (see [`CHANGELOG.md`](../CHANGELOG.md)):
  - `turn_back_after_both_beams`
  - `exit_turn_back`
  - `unmatched_exit_then_entry_lights_on`
  - `lcd_fits_16_columns`
  - `lcd_failure_keeps_running`
