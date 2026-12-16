# System architecture

## Block diagram

```mermaid
flowchart TB
    subgraph Sensing
        IR["2 × IR break-beam<br/>receivers (D11, D13)"]
        LDR["LDR divider (A0)"]
        BTN["Reset button (D4)"]
        SER_IN["Serial commands<br/>c / r / h"]
    end

    subgraph Firmware["Firmware — Arduino Uno (loop runs continuously, non-blocking)"]
        DEB["IR debounce<br/>20 ms stable mask"]
        FSM["Passage FSM<br/>direction detection"]
        CNT["Counters<br/>people · totalIn · totalOut"]
        HYS["Ambient light<br/>hysteresis 470 / 530"]
        DEC{"people > 0<br/>AND dark?"}
        BDEB["Button debounce<br/>40 ms"]
        UI["Display & diagnostics<br/>LCD 250 ms · Serial 500 ms"]
    end

    subgraph Actuation["Outputs"]
        RELAY["Relay (D8, active LOW)<br/>→ room LED"]
        BUZ["Buzzer (D9)"]
        LCD["16×2 I2C LCD"]
        SER_OUT["Serial Monitor"]
    end

    IR --> DEB --> FSM --> CNT
    BTN --> BDEB --> CNT
    SER_IN --> CNT
    LDR --> HYS --> DEC
    CNT --> DEC --> RELAY
    FSM -- "entry / exit tones" --> BUZ
    BDEB -- "reset tone" --> BUZ
    CNT --> UI
    HYS --> UI
    UI --> LCD
    UI --> SER_OUT
```

## Main loop

Every task runs once per pass of `loop()`, and none of them blocks. All timing uses
`millis()` and unsigned subtraction:

```text
loop():
    handleSerialCommands()      // 'c' recalibrate, 'r' reset, 'h' help
    now = millis()
    updateCounter(now)          // debounce beams → advance FSM → count entry/exit
    updateResetButton(now)      // debounce button → reset counters on press
    updateLighting()            // read LDR → hysteresis → relay
    updateDisplay(now)          // LCD every 250 ms
    printSerialReport(now)      // Serial every 500 ms
```

The only blocking code is IR calibration: 40 samples × 10 ms ≈ 0.4 s. It runs at
start-up, and when the user sends `c`.

## Lighting decision

```mermaid
flowchart LR
    A["analogRead(A0)"] --> B{"reading < 470?"}
    B -- yes --> D["isDark = true"]
    B -- no --> C{"reading > 530?"}
    C -- yes --> E["isDark = false"]
    C -- no --> F["keep previous isDark<br/>(hysteresis band)"]
    D --> G{"people > 0<br/>AND isDark"}
    E --> G
    F --> G
    G -- yes --> H["D8 LOW → relay ON → LED ON"]
    G -- no --> I["D8 HIGH → relay OFF → LED OFF"]
```

The 60-count band around the 500 threshold stops the relay from chattering when
the ambient light sits close to the threshold.

## Data kept by the firmware

| Variable | Meaning |
|---|---|
| `people` | Current occupancy. Never below 0 |
| `totalIn`, `totalOut` | Completed entries / exits since the last reset |
| `stableMask` | Debounced beam state: bit 0 = IR1 broken, bit 1 = IR2 broken |
| `passageState` | Current FSM state (see [`state-machine.md`](state-machine.md)) |
| `lastBlockedMask` | Last non-zero beam pattern in the current passage. Used to reject turn-backs |
| `ir1ClearLevel`, `ir2ClearLevel` | Calibrated "beam clear" logic level of each receiver |
| `isDark`, `lightOn` | Lighting state after hysteresis, and the relay command |

## Feedback to the user

| Event | Buzzer | Serial |
|---|---|---|
| Entry counted | 2200 Hz, 130 ms | `ENTRY +1, People=n` |
| Exit counted | 1600 Hz, 130 ms | `EXIT -1, People=n` |
| Counters reset | 2600 Hz, 250 ms | `RESET: all counters = 0` |
| Passage ignored | — | `PASSAGE IGNORED: <reason>` (v1.1.0) |
