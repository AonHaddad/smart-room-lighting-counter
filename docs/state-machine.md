# Passage state machine

Two IR beams sit one behind the other across the doorway: **IR1 outside**, **IR2
inside**. The order in which they break gives the direction:

- **Entry:** IR1 breaks first, then IR2.
- **Exit:** IR2 breaks first, then IR1.

A passage is **counted only after both beams are clear again**. Until then, a
person standing in the doorway is not counted.

## Beam mask

The two debounced beam readings are packed into a 2-bit `stableMask`:

| `stableMask` | IR1 | IR2 | Meaning |
|---|---|---|---|
| 0 | clear | clear | Doorway empty |
| 1 | **broken** | clear | Someone at the outer beam |
| 2 | clear | **broken** | Someone at the inner beam |
| 3 | **broken** | **broken** | Someone between / across both beams |

A new mask is accepted only after it stays unchanged for **20 ms** (debounce).

## Diagram

```mermaid
stateDiagram-v2
    [*] --> IDLE

    IDLE --> ENTER_WAIT_SECOND: mask = 1 (IR1 first)
    IDLE --> EXIT_WAIT_SECOND: mask = 2 (IR2 first)
    IDLE --> WAIT_CLEAR: mask = 3 (both at once, direction unknown)

    ENTER_WAIT_SECOND --> ENTER_WAIT_CLEAR: IR2 broken
    ENTER_WAIT_SECOND --> WAIT_CLEAR: 4 s timeout

    EXIT_WAIT_SECOND --> EXIT_WAIT_CLEAR: IR1 broken
    EXIT_WAIT_SECOND --> WAIT_CLEAR: 4 s timeout

    ENTER_WAIT_CLEAR --> IDLE: mask = 0 → count ENTRY*
    ENTER_WAIT_CLEAR --> WAIT_CLEAR: 8 s timeout

    EXIT_WAIT_CLEAR --> IDLE: mask = 0 → count EXIT*
    EXIT_WAIT_CLEAR --> WAIT_CLEAR: 8 s timeout

    WAIT_CLEAR --> IDLE: mask = 0
```

\* **v1.1.0 only:** the entry is counted only if IR2 was the last beam released
(the last non-zero mask included IR2). An exit is counted only if IR1 was. If the
person turned back, the FSM returns to `IDLE` without counting. v1.0.0 counted
these cases.

## States

| State | Waiting for | Leaves when |
|---|---|---|
| `IDLE` | Any beam to break | Mask 1 → entry path. Mask 2 → exit path. Mask 3 → `WAIT_CLEAR` |
| `ENTER_WAIT_SECOND` | IR2 after IR1 | IR2 broken → `ENTER_WAIT_CLEAR`. 4 s with no IR2 → `WAIT_CLEAR` |
| `ENTER_WAIT_CLEAR` | Both beams clear | Clear → count entry → `IDLE`. 8 s since the first beam → `WAIT_CLEAR` |
| `EXIT_WAIT_SECOND` | IR1 after IR2 | IR1 broken → `EXIT_WAIT_CLEAR`. 4 s with no IR1 → `WAIT_CLEAR` |
| `EXIT_WAIT_CLEAR` | Both beams clear | Clear → count exit → `IDLE`. 8 s since the first beam → `WAIT_CLEAR` |
| `WAIT_CLEAR` | Both beams clear | Clear → `IDLE`. Nothing is counted |

`WAIT_CLEAR` is the "discard" state. Any sequence that is ambiguous, too slow, or
interrupted ends there. Counting only resumes once the doorway is fully clear,
so a broken sequence can never spill over into the next passage.

## Worked examples

| Beam sequence (masks) | Interpretation | Result |
|---|---|---|
| `0 → 1 → 3 → 2 → 0` | Normal entry | Entry +1 |
| `0 → 2 → 3 → 1 → 0` | Normal exit | Exit +1 (occupancy −1, never below 0) |
| `0 → 1 → 0 → 2 → 0` | Small object, gap between beams | Entry +1 |
| `0 → 1 → 0` (then nothing) | Approached, turned away before IR2 | Nothing (4 s timeout) |
| `0 → 1 → 3 → 1 → 0` | Reached both beams, then backed out | v1.1.0: nothing · v1.0.0: entry +1 |
| `0 → 3 → 0` | Both beams broken at once | Nothing (direction unknown) |
| `0 → 1 → 3` held > 8 s `→ 2 → 0` | Stood in the doorway | Nothing (crossing timeout) |

Every row is covered by a scenario in [`test/test_firmware.cpp`](../test/test_firmware.cpp).

## Timing constants

| Constant | Value | Purpose |
|---|---|---|
| `IR_DEBOUNCE_MS` | 20 ms | Ignore beam glitches shorter than this |
| `SECOND_BEAM_TIMEOUT_MS` | 4 s | Maximum time from the first beam to the second |
| `CROSSING_TIMEOUT_MS` | 8 s | Maximum time from the first beam to both clear |
| `BUTTON_DEBOUNCE_MS` | 40 ms | Reset button debounce |
