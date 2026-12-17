# Firmware code review (v1.0.0 → v1.1.0)

This is a review of the presentation firmware
([`presentation_code.ino`](../firmware/original/presentation_code/presentation_code.ino))
after the course demo, carried out with AI assistance (Claude). Each question gives a verdict and says how it was checked:

- **Simulated:** reproduced by a scenario in the host test harness ([`test/`](../test)).
- **Reviewed:** established by reading the code or library source. No test.
- **Hardware:** can only be confirmed on the physical prototype.

## Summary

| # | Question | Verdict | Evidence |
|---|---|---|---|
| 1 | Can unmatched exits affect later lighting? | **Bug, fixed** | Simulated |
| 2 | Should lighting use the occupancy count? | **Yes, changed** | Simulated |
| 3 | False counts from incomplete or reversed passages | Incomplete: already safe. Reversed: **bug, fixed** | Simulated |
| 4 | Simultaneous sensor activation | Already safe (ignored), now logged | Simulated |
| 5 | Sensor noise and debounce | Already correct | Simulated |
| 6 | Counter consistency | By design, now documented and logged | Reviewed |
| 7 | Timeout handling | Already correct, including `millis()` rollover | Simulated |
| 8 | LCD text wider than 16 characters | **Bug, fixed** | Simulated |
| 9 | Pin assignment comments | **Wrong, fixed** | Reviewed |
| 10 | Safe relay initialisation | Already correct in software | Simulated + Hardware |
| 11 | LCD failure path (`fatalError`) | **Bug, fixed** | Simulated + library source |
| 12 | D13 as an input | Works on Uno R3, worth knowing | Reviewed / Hardware |

## Details

### 1–2. Lighting followed `totalIn > totalOut` instead of occupancy

```cpp
lightOn = (totalIn > totalOut && isDark);   // v1.0.0
```

`countExit()` clamps `people` at 0 but always increments `totalOut`. If an exit
happens while `people == 0`, the totals drift apart for good. For example, someone
is already inside at power-up and walks out. After that, `totalIn - totalOut` no
longer equals `people`:

| Event | people | totalIn | totalOut | Light (dark room), v1.0.0 |
|---|---|---|---|---|
| power-up | 0 | 0 | 0 | OFF |
| exit (unmatched) | 0 | 0 | 1 | OFF |
| entry | **1** | 1 | 1 | **OFF** ← occupied room left dark |

v1.1.0 uses `lightOn = (people > 0) && isDark;`. The `people` variable is the one
value that is clamped and reset consistently. Scenario:
`unmatched_exit_then_entry_lights_on`.

### 3. Incomplete and reversed passages

- **Incomplete** (one beam only, then nothing): v1.0.0 already handled this with the
  4 s second-beam timeout. Scenarios: `turn_back_before_second_beam`,
  `second_beam_timeout`.
- **Reversed after reaching both beams:** v1.0.0 counted `IR1 → both → IR1 → clear`
  as an entry, because it only checked that both beams were eventually clear.
  v1.1.0 records `lastBlockedMask`, the last non-zero beam pattern. An entry is
  counted only if IR2 was still blocked just before everything cleared, and an exit
  only if IR1 was. A person who steps in and backs out now produces
  `PASSAGE IGNORED: turned back before entering`. Scenarios:
  `turn_back_after_both_beams`, `exit_turn_back`.
- The gap case is preserved: an object narrower than the beam spacing produces
  `IR1 → clear → IR2 → clear`, and v1.1.0 still counts it, as v1.0.0 did.
  Scenario: `entry_small_object_gap`.

### 4. Simultaneous activation

When both beams become blocked within the same 20 ms debounce window, the direction
cannot be known. Both versions go to `WAIT_CLEAR` and count nothing. v1.1.0 also
logs it. Scenario: `simultaneous_beams`.

### 5. Noise and debounce

Both beams are combined into one 2-bit mask, and the mask must stay unchanged for
20 ms before it is accepted. Glitches shorter than that are rejected (scenario:
`noise_glitch_rejected`). A change on either beam restarts the 20 ms window for the
combined mask. That is acceptable at walking speed. The reset button uses its own
40 ms debounce and acts on the press, not the release (scenario:
`reset_button_debounced`).

### 6. Counter consistency

`people` is **current occupancy**, which never goes below 0. `totalIn` and
`totalOut` are **event counters** of completed passages. After an unmatched exit,
`people ≠ totalIn − totalOut`. That is intended and is now documented. v1.1.0 logs
`EXIT recorded, but occupancy was already 0` when it happens.

### 7. Timeouts

Both timeouts are measured from the first beam break (`passageStartedAt`), using
unsigned subtraction (`now - start > timeout`). That stays correct when `millis()`
rolls over after about 49.7 days (scenario: `millis_rollover`). `WAIT_CLEAR` has no
timeout on purpose: if a beam stays blocked (for example after misalignment),
counting pauses until it clears. v1.1.0 shows the FSM state in the Serial report so
this is easy to diagnose.

### 8. LCD width

`displayRow()` was already memory-safe: it truncates at 16 characters. But
information was lost:

| Situation | v1.0.0 row text (16 chars) | Lost |
|---|---|---|
| 10+ people, light off | `People:10 LED:OF` | last letter of OFF |
| larger counters | `In:12 Out:11 L:1` | most of the LDR value |

v1.1.0 uses fixed-width fields: `Room:%-3lu LED:%s` (counts capped at 999 for
display) on the first row. The second row alternates every 2 s between
`In:%-4lu Out:%-4lu` (capped at 9999) and `LDR:%-4d DARK/BRIGHT`. Every
combination fits in 16 columns. Scenario: `lcd_fits_16_columns`.

### 9. Pin comments

The file header listed IR1 = D2 and IR2 = D3. The constants, and the wiring, use
D11 and D13. Fixed in v1.1.0. The original file is left unchanged as a record.

### 10. Relay initialisation

```cpp
digitalWrite(RELAY_PIN, HIGH);   // while still an input: sets the output latch HIGH
pinMode(RELAY_PIN, OUTPUT);      // becomes an output already HIGH (relay off)
```

This order is correct for an active-low relay, and v1.0.0 already did it. The pin is
never driven LOW during start-up (scenario: `relay_safe_init`). **Hardware note:**
from reset until `setup()` runs, including the bootloader, D8 is a floating input.
Most optocoupler relay modules stay off when the IN pin floats, but this depends on
the module. Check it on the real module.

### 11. LCD failure path drove D13

The hd44780 library's `fatalError()` calls `pinMode(LED_BUILTIN, OUTPUT)` and blinks
that pin forever. On the Uno, `LED_BUILTIN` is **D13**, where the IR2 receiver output
is connected. So an LCD fault (loose I2C wire, wrong address) would make the Arduino
and the receiver both drive the same line. v1.1.0 never calls `fatalError()`. It
logs a warning and keeps running without the display. Scenario:
`lcd_failure_keeps_running`.

### 12. Using D13 as an input (hardware note, no code change)

The pin map was kept because it matches the built prototype. Keep in mind for a
future board revision:

- D13 also carries the on-board "L" LED. On the Uno R3 it is buffered by an op-amp,
  which is why `INPUT_PULLUP` works there. On some other boards, a pull-up on D13 is
  unreliable.
- The Uno bootloader typically flashes the D13 LED at reset, briefly driving the pin.
- A spare pin such as D2 or D3 would avoid both points in a future revision.

## Other observations (not changed)

- **Optical feedback:** if the room LED shines on the LDR, the light can turn
  itself off ("too bright"), then on again. The ±30 hysteresis helps, but placing
  the LDR where it cannot see the LED matters more. Check this on hardware.
- **One person at a time:** two people crossing in opposite directions at the same
  moment, or walking very close together, cannot be told apart by two beams.
- **Calibration with a blocked beam:** calibrating while a beam is blocked learns
  the wrong level. The beam then reads `BLOCKED` while clear, and the FSM waits in
  `WAIT_CLEAR`. Clear the doorway and send `c` again.
