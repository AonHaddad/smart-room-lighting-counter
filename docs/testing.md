# Testing

Testing in this project happens at three levels, and each one shows something
different. They are kept separate on purpose. A simulation pass is not evidence
that the hardware works.

| Level | v1.0.0 presentation firmware | v1.1.0 improved firmware |
|---|---|---|
| **Physical prototype** | Demonstrated working at the course presentation (Nov 2026) | ⏳ **Not yet tested on hardware** |
| **AVR compile** (`arduino-cli` 1.6.0, AVR core 1.8.8, hd44780 1.3.2, `--warnings all`, 2026-12-16) | ✅ Compiles, 0 sketch warnings: 12,452 B flash (38 %), 629 B RAM (30 %) | ✅ Compiles, 0 sketch warnings: 13,592 B flash (42 %), 667 B RAM (32 %) |
| **Host logic simulation** ([`test/`](../test)) | 18 / 23 scenarios pass. The 5 failures are the known issues fixed in v1.1.0 | ✅ 24 / 24 scenarios pass (MSVC 19.29, `/W4`, 2026-12-16) |

No accuracy figures, detection rates or energy-saving numbers have been measured.
None are claimed.

## 1. Host logic simulation

See [`test/README.md`](../test/README.md). The scenarios cover:

- normal entry, normal exit, consecutive entries
- objects narrower than the beam spacing
- automatic calibration of receivers with opposite output polarity
- people who turn back, before or after reaching the second beam
- both beams breaking at once
- beam glitches shorter than the debounce time
- second-beam and crossing timeouts
- `millis()` rollover during a passage
- occupancy never going negative
- the light after an unmatched exit, the hysteresis band, the light staying off in an empty room
- relay level at start-up
- reset button bounce, and a reset in the middle of a passage
- Serial commands
- LCD rows staying within 16 columns
- LCD initialisation failure

## 2. Hardware test checklist

Use this checklist to validate v1.1.0 on the prototype. Open the Serial Monitor at
**9600 baud** and record each result. Do not mark a row as passed until it has been
tried on the real hardware.

| # | Test | Steps | Expected result | Result |
|---|---|---|---|---|
| H1 | Boot | Power up with both beams clear | Relay stays off (no click). The LCD shows `Calibrating IR`, then `Room:0   LED:OFF`. Calibration report shows ≥ 36/40 agreement for both beams | ☐ |
| H2 | Beam check | Block IR1 only, then IR2 only | Serial shows `IR1=BLOCKED`, then `IR2=BLOCKED`, one at a time | ☐ |
| H3 | Entry | Walk a hand or figure through IR1 → IR2 | Entry tone (higher pitch). `Room:1`, `In:1` | ☐ |
| H4 | Exit | Go back through IR2 → IR1 | Exit tone (lower pitch). `Room:0`, `Out:1` | ☐ |
| H5 | Turn-back | Break IR1, reach IR2, then withdraw back through IR1 | No tone. Serial shows `PASSAGE IGNORED: turned back before entering` | ☐ |
| H6 | Simultaneous | Block both beams at once (e.g. a flat card) | No count. `PASSAGE IGNORED: both beams broken at once` | ☐ |
| H7 | Dark + occupied | Room count ≥ 1, cover the LDR | LDR reading falls below 470. Relay clicks on, LED on | ☐ |
| H8 | Bright + occupied | Uncover the LDR / add light | Reading above 530. LED off | ☐ |
| H9 | Dark + empty | Exit everyone, keep the LDR covered | LED off | ☐ |
| H10 | Unmatched exit | Reset, then do an exit, then an entry, in the dark | `EXIT recorded, but occupancy was already 0`, then the LED turns **on** after the entry | ☐ |
| H11 | Reset button | Press the button | Reset tone. All counters 0 | ☐ |
| H12 | Serial commands | Send `r`, then `c`, then `h` | Reset. Recalibration report. Help text | ☐ |
| H13 | Optical feedback | LED on in a dark room | The LED does not make the LDR read "bright" and switch itself off. If it does, move or shield the LDR | ☐ |
| H14 | LCD missing | Disconnect the LCD's SDA wire, reset the board | Serial warns `LCD init failed`. Counting and the relay still work | ☐ |
| H15 | Large counts | Count past 10 people | LCD shows `Room:10  LED:...` in full | ☐ |

## 3. Known limitations

- **One person at a time.** Two beams cannot separate two people walking close
  together, or crossing in opposite directions at the same moment.
- **Occupancy at power-up is assumed to be 0.** People already inside are not
  counted until they leave (their exit is logged but cannot go below 0).
- **Standing in the doorway for more than 8 s** discards the passage.
- **The LDR measures light at one spot.** Its placement (and whether it can see the
  room LED) affects the lighting behaviour.
- **Prototype scale.** The system was demonstrated on a cardboard/foam-board room
  model with a low-voltage LED. It has not been evaluated in a full-size room.
