# Changelog

All notable changes to the firmware are documented here. The project uses
[semantic versioning](https://semver.org/).

## [1.1.0] - 2026-12-16 — Improved firmware (`firmware/smart_room/`)

An AI-assisted (Claude) post-presentation review of the v1.0.0 firmware, which I wrote for the course. The pin map, sensor
arrangement, timing constants and overall behaviour are **unchanged**. The full
reasoning for each change is in [`docs/code-review.md`](docs/code-review.md).

> **Verification status:** v1.1.0 compiles for the Arduino Uno with zero sketch
> warnings (`arduino-cli`, AVR core 1.8.8, `--warnings all`: 13,592 B flash, 667 B RAM).
> It passes 24/24 logic scenarios in the host simulation harness ([`test/`](test)).
> It has **not yet been tested on the physical prototype.** See
> [`docs/testing.md`](docs/testing.md).

### Fixed

- **Light could stay OFF in an occupied room.** v1.0.0 turned the light on when
  `totalIn > totalOut`, not when occupancy was above zero. After any exit that
  happened while the count was 0 (for example, someone who was already inside at
  power-up walks out), the next entry left the room occupied with the light off.
  The light now depends on the occupancy count: `people > 0 && isDark`.
- **People who turned back were counted.** A person who broke IR1, reached IR2,
  then stepped back out the way they came was counted as an entry (and the
  mirror case as an exit). The firmware now remembers which beam was released
  last. A passage only counts when the far-side beam is the last one cleared.
- **LCD failure drove the IR2 input pin.** On an LCD error, v1.0.0 called
  `hd44780::fatalError()`. That function sets `LED_BUILTIN` (D13) as an output and
  blinks it forever, but D13 is wired to the IR2 receiver output. The firmware now
  logs a warning and keeps running without the display. Counting, lighting and
  Serial diagnostics still work.
- **LCD text was cut off.** Rows longer than 16 characters were truncated. For
  example, with 10 or more people the first row became `People:10 LED:OF`, and the
  LDR value disappeared from the second row once the counters grew. All fields
  now have fixed widths: `Room:3   LED:OFF` on the first row, and the second row
  alternates every 2 s between `In:12   Out:11` and `LDR:721  BRIGHT`.
- **Pin comments were wrong.** The header said IR1 = D2 and IR2 = D3. It now
  matches the actual wiring: IR1 = D11, IR2 = D13.

### Added

- Serial commands `r` (reset counters) and `h`/`?` (help), next to the existing `c`
  (recalibrate).
- The calibration report shows how many of the 40 samples read HIGH, and warns
  when fewer than 90 % agree (a sign of a misaligned or flickering beam).
- Serial log lines for ignored passages (both beams at once, timeouts, turn-backs)
  and for exits recorded while occupancy is already 0.
- The current FSM state appears in the periodic Serial report.
- Host-side test harness with mock Arduino headers and 24 scenarios
  ([`test/`](test)).

### Changed

- `people` is now `unsigned int`. The zero clamp is kept, so it still never goes
  negative.
- Magic numbers (LCD/Serial intervals, baud rate, calibration sample count, beam
  bit masks, relay polarity) are now named constants.
- Display and Serial reporting are split into `updateDisplay()` and
  `printSerialReport()`.

### Unchanged on purpose

- All pins, the 20 ms / 40 ms debounce times, the 4 s / 8 s timeouts, the LDR
  threshold (500 ± 30), the 9600 baud rate and the 40-sample calibration.
- The relay start-up order: write HIGH first, then set the pin as an output.
  v1.0.0 already did this correctly.
- Simultaneous breaking of both beams is still ignored, because the direction is
  unknown.
- `millis()` timing, which handles rollover correctly through unsigned
  subtraction.

## [1.0.0] - 2026-11 — Presentation firmware (`firmware/original/`)

The firmware demonstrated on the physical prototype for the Embedded Systems
Design course at the University of Sharjah. It is kept unchanged, exactly as presented.
Its header comment lists outdated pins (D2/D3). The pins actually used are the
ones defined in the code (D11/D13).
