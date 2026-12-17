<h1 align="center">Contactless Smart Room Lighting &amp; Counter</h1>

<p align="center">
  An Arduino-based room automation system. It detects the <b>direction</b> of people
  entering and leaving, keeps a live occupancy count, and switches the lights on only
  when the room is <b>occupied and dark</b>.
</p>

<p align="center">
  <img alt="Arduino Uno" src="https://img.shields.io/badge/Arduino-Uno%20R3-00878F?logo=arduino&logoColor=white">
  <img alt="C++" src="https://img.shields.io/badge/Firmware-Arduino%20C%2B%2B-00599C?logo=cplusplus&logoColor=white">
  <img alt="Architecture" src="https://img.shields.io/badge/Architecture-Finite%20State%20Machine-6f42c1">
  <img alt="Version" src="https://img.shields.io/badge/Firmware-v1.1.0-2ea44f">
  <img alt="License: MIT" src="https://img.shields.io/badge/License-MIT-yellow">
</p>

<p align="center">
  <img src="media/prototype-breadboard-overview.jpg" alt="Working prototype: Arduino Uno, 16x2 I2C LCD showing People:0 LED:OFF, relay module, push button, buzzer and IR sensor wiring on a breadboard" width="520">
  <br>
  <sub>The working prototype electronics running the presentation firmware. The LCD shows occupancy, light status, entry/exit totals and the LDR reading.</sub>
</p>

---

## Contents

- [Overview](#overview)
- [Features](#features)
- [System architecture](#system-architecture)
- [Hardware](#hardware)
- [Wiring and pin configuration](#wiring-and-pin-configuration)
- [How entry and exit detection works](#how-entry-and-exit-detection-works)
- [Automatic lighting control](#automatic-lighting-control)
- [Getting started](#getting-started)
- [Calibration](#calibration)
- [Using the system](#using-the-system)
- [Testing and limitations](#testing-and-limitations)
- [Engineering concepts demonstrated](#engineering-concepts-demonstrated)
- [Future improvements](#future-improvements)
- [Repository structure](#repository-structure)
- [Author and academic context](#author-and-academic-context)

---

## Overview

**The problem.** Lights are often left on in empty rooms. Lights are also switched
on in rooms that already have enough daylight. A manual switch depends on people
remembering. A simple motion sensor cannot tell how many people are inside, and
turns off while someone is still sitting quietly.

**The approach.** This project counts people at the doorway instead. Two infrared
break-beam sensors sit one behind the other across the entrance. The order in which
they are interrupted tells the system whether someone walked **in** or **out**. The
system keeps a running occupancy count, measures ambient light with an LDR, and
drives the room light through a relay. The light is on **only** while at least one
person is inside **and** the room is dark.

The system was built and demonstrated as a working physical prototype, with a
cardboard/foam-board room model and a low-voltage LED standing in for the room
lighting.

## Features

- **Direction-aware, contactless counting:** IR1 → IR2 is an entry, IR2 → IR1 is
  an exit.
- **Live occupancy, plus cumulative entry and exit totals.** Occupancy never goes
  below zero.
- **Occupancy- and light-aware lighting:** the relay turns on only when
  `occupied AND dark`, with a hysteresis band so it doesn't chatter.
- **Robust passage detection** with a finite state machine:
  - a passage is counted only after both beams clear
  - timeouts for incomplete or stalled passages
  - simultaneous beam breaks are rejected
  - people who turn back are rejected (v1.1.0)
- **Signal conditioning:** 20 ms beam debounce and 40 ms button debounce, all
  non-blocking with `millis()`.
- **Automatic IR polarity calibration:** works whether a receiver outputs HIGH or
  LOW when the beam is received.
- **16×2 I2C LCD status display** and **distinct buzzer tones** for entry, exit
  and reset.
- **Reset button** and **Serial Monitor diagnostics**, with commands to
  recalibrate (`c`), reset (`r`) and show help (`h`).

## System architecture

```mermaid
flowchart LR
    subgraph Sensors
        IR["2× IR break-beam<br/>D11 · D13"]
        LDR["LDR divider<br/>A0"]
        BTN["Reset button<br/>D4"]
    end

    subgraph MCU["Arduino Uno R3 firmware"]
        DEB["Debounce<br/>20 ms"] --> FSM["Passage<br/>FSM"] --> CNT["Occupancy<br/>counters"]
        HYS["Light hysteresis<br/>470 / 530"]
        DEC{"occupied<br/>AND dark?"}
        CNT --> DEC
        HYS --> DEC
    end

    subgraph Outputs
        RELAY["Relay D8<br/>(active LOW)"] --> LED["Room LED"]
        LCD["16×2 I2C LCD"]
        BUZ["Buzzer D9"]
        SER["Serial Monitor"]
    end

    IR --> DEB
    LDR --> HYS
    BTN --> CNT
    DEC --> RELAY
    CNT --> LCD
    FSM --> BUZ
    CNT --> SER
```

The main loop is fully non-blocking. Each pass reads the beams, advances the state
machine, checks the reset button, updates the lighting decision, and refreshes the
LCD (every 250 ms) and the Serial report (every 500 ms). More detail is in
[`docs/system-architecture.md`](docs/system-architecture.md).

## Hardware

| Component | Qty | Purpose |
|---|---|---|
| Arduino Uno R3 | 1 | Main controller |
| IR break-beam transmitter/receiver pair | 2 | Doorway sensing and direction detection |
| Light-dependent resistor (LDR) + 10 kΩ resistor | 1 + 1 | Ambient light measurement (voltage divider) |
| 16×2 LCD with I2C backpack | 1 | Status display |
| 5 V single-channel relay module (active-low) | 1 | Switches the room light |
| Blue LED + 330 Ω resistor | 1 + 1 | Simulated room lighting |
| Buzzer | 1 | Audible feedback |
| Push button | 1 | Counter reset |
| Breadboard, jumper wires, USB cable | — | Prototyping and power |
| Cardboard / foam-board room model | 1 | Physical room and doorway |

> The relay switches only a low-voltage LED. The prototype does **not** control
> mains-voltage equipment.

Full bill of materials: [`hardware/components.md`](hardware/components.md).

## Wiring and pin configuration

| Component | Arduino pin | Notes |
|---|---|---|
| IR receiver 1 (outer beam) | **D11** | `INPUT_PULLUP`, polarity auto-calibrated |
| IR receiver 2 (inner beam) | **D13** | `INPUT_PULLUP`, polarity auto-calibrated |
| Reset button | **D4** | `INPUT_PULLUP`, pressed = LOW |
| Relay module IN | **D8** | **Active LOW**: HIGH = off (set before the pin becomes an output) |
| Buzzer | **D9** | `tone()` |
| LDR divider midpoint | **A0** | Lower reading = darker |
| LCD SDA / SCL | **A4 / A5** | I2C |

IR1 must be the **outside** beam and IR2 the **inside** beam. Wiring notes, a
connection diagram, and a note about using D13 as an input are in
[`hardware/wiring.md`](hardware/wiring.md).

## How entry and exit detection works

The two beam readings are debounced and packed into a 2-bit mask (`bit0 = IR1
broken`, `bit1 = IR2 broken`). A finite state machine tracks the order of the
changes:

```mermaid
stateDiagram-v2
    [*] --> IDLE
    IDLE --> ENTER_WAIT_SECOND: IR1 first
    IDLE --> EXIT_WAIT_SECOND: IR2 first
    IDLE --> WAIT_CLEAR: both at once
    ENTER_WAIT_SECOND --> ENTER_WAIT_CLEAR: IR2 broken
    ENTER_WAIT_SECOND --> WAIT_CLEAR: 4 s timeout
    EXIT_WAIT_SECOND --> EXIT_WAIT_CLEAR: IR1 broken
    EXIT_WAIT_SECOND --> WAIT_CLEAR: 4 s timeout
    ENTER_WAIT_CLEAR --> IDLE: both clear, count ENTRY
    ENTER_WAIT_CLEAR --> WAIT_CLEAR: 8 s timeout
    EXIT_WAIT_CLEAR --> IDLE: both clear, count EXIT
    EXIT_WAIT_CLEAR --> WAIT_CLEAR: 8 s timeout
    WAIT_CLEAR --> IDLE: both clear
```

- **Entry:** `IR1 → (both) → IR2 → clear`. **Exit:** `IR2 → (both) → IR1 → clear`.
- A passage is committed only when **both beams are clear again**. Someone standing
  in the doorway is not counted yet.
- **Ambiguous or incomplete** sequences go to `WAIT_CLEAR` and are discarded:
  both beams breaking together, the second beam not arriving within 4 s, or the
  crossing taking longer than 8 s.
- **Turn-backs (v1.1.0):** the firmware remembers which beam was released last.
  Someone who reaches IR2 and then backs out through IR1 is not counted.
- An exit when the count is already 0 is logged, but occupancy stays at 0.

State-by-state description and worked examples: [`docs/state-machine.md`](docs/state-machine.md).

## Automatic lighting control

```text
reading < 470          → isDark = true
reading > 530          → isDark = false
470 ≤ reading ≤ 530    → keep previous value   (hysteresis)

light ON  ⇔  people > 0  AND  isDark
```

The relay is active-low: D8 LOW energises it and turns the LED on. At power-up the
firmware writes D8 HIGH *before* making it an output, so the relay never clicks on
during start-up.

## Getting started

### 1. Install the tools

- [Arduino IDE](https://www.arduino.cc/en/software) 2.x (or `arduino-cli`)
- The **hd44780** library by Bill Perry: *Sketch → Include Library → Manage
  Libraries… → search "hd44780"*. `Wire` is built in.

### 2. Choose the firmware

| Folder | Version | Use it when |
|---|---|---|
| [`firmware/smart_room/`](firmware/smart_room/smart_room.ino) | **v1.1.0**, improved | Recommended. Includes the fixes listed in the [changelog](CHANGELOG.md) |
| [`firmware/original/presentation_code/`](firmware/original/presentation_code/presentation_code.ino) | v1.0.0 | The exact firmware shown at the course presentation, kept as a record |

### 3. Build and upload

1. Wire the circuit as in [Wiring and pin configuration](#wiring-and-pin-configuration).
2. Open `firmware/smart_room/smart_room.ino` in the Arduino IDE.
3. Select **Board: Arduino Uno** and the correct **Port**.
4. Make sure **both IR beams are aligned and unobstructed**, then click **Upload**.

Or with `arduino-cli`:

```bash
arduino-cli lib install hd44780
arduino-cli compile --fqbn arduino:avr:uno firmware/smart_room
arduino-cli upload  --fqbn arduino:avr:uno -p <PORT> firmware/smart_room
```

## Calibration

IR receiver modules differ: some output HIGH when they receive the beam, and others
output LOW. Instead of hard-coding this, the firmware **learns each receiver's "beam
clear" level** at start-up:

1. Keep the doorway clear while the LCD shows `Calibrating IR / Keep beams clear`
   (about 0.4 s).
2. Each receiver is sampled 40 times. The majority level becomes its "clear" level.
3. Open the Serial Monitor (**9600 baud**) and check the report, for example
   `IR1 clear level: HIGH (40/40 HIGH)`. v1.1.0 warns if fewer than 36 of the 40
   samples agree, which usually means a misaligned or flickering beam.
4. Block IR1 only, then IR2 only. Each should show `BLOCKED` on its own.

To recalibrate at any time, clear both beams and send **`c`** in the Serial Monitor.

**LDR threshold:** watch the `LDR=` value in the Serial report (or `LDR:` on the
LCD) in your "lit" and "dark" conditions. If they don't fall on either side of 470
and 530, adjust `DARK_THRESHOLD` / `LIGHT_HYSTERESIS` at the top of the sketch.

## Using the system

**LCD (v1.1.0)**

```text
┌────────────────┐        ┌────────────────┐
│Room:2   LED:ON │        │Room:2   LED:ON │
│In:5    Out:3   │  ⇄ 2 s │LDR:412  DARK   │
└────────────────┘        └────────────────┘
```

**Buzzer:** entry = high short beep (2200 Hz) · exit = lower short beep (1600 Hz) ·
reset = long high beep (2600 Hz).

**Serial Monitor (9600 baud)**

```text
IR1=clear IR2=clear State=IDLE People=2 In=5 Out=3 LDR=412 Dark=YES LED=ON
ENTRY +1, People=3
PASSAGE IGNORED: turned back before entering
```

| Command | Action |
|---|---|
| `c` | Recalibrate the IR receivers (keep both beams clear) |
| `r` | Reset all counters |
| `h` or `?` | Show help |

## Testing and limitations

| Level | v1.0.0 (presentation) | v1.1.0 (improved) |
|---|---|---|
| Physical prototype | ✅ Demonstrated working at the course presentation | ⏳ Not yet tested on hardware |
| AVR compile (`arduino:avr:uno`) | ✅ Compiled and uploaded for the presentation | ✅ Compiles with zero sketch warnings: 13,592 B flash (42 %), 667 B RAM (32 %) |
| Host logic simulation ([`test/`](test)) | 18/23 scenarios. The 5 failures are the issues fixed in v1.1.0 | ✅ 24/24 scenarios |

The **host simulation** compiles the sketch on a PC against mock Arduino and LCD
headers. It replays scripted beam patterns, button bounce, LDR levels and Serial
commands. This checks the firmware *logic*, not the electronics. A hardware test
checklist for v1.1.0 is in [`docs/testing.md`](docs/testing.md).

No accuracy, detection-rate or energy-saving figures have been measured, so none are
claimed.

**Known limitations**

- Two beams can track **one person at a time**. People walking close together, or
  crossing in opposite directions at once, cannot be separated.
- Occupancy is assumed to be **0 at power-up**.
- The LDR measures light at a single point. If it can see the room LED, the light
  can switch itself off.
- Built and demonstrated as a **scale prototype** with a low-voltage LED, not in a
  full-size room.

## Engineering concepts demonstrated

| Area | Where it appears |
|---|---|
| Finite state machine design | Six-state passage FSM with timeouts and a discard state |
| Directional sensing | Ordered interruption of two IR beams |
| Digital input conditioning | Internal pull-ups, mask-based debounce, edge-triggered button |
| Sensor calibration | Majority-vote polarity detection over 40 samples |
| Analog-to-digital conversion | 10-bit LDR reading on A0 |
| Hysteresis control | Separate on/off thresholds for darkness detection |
| Non-blocking real-time scheduling | `millis()` timers with rollover-safe arithmetic |
| Actuator interfacing | Active-low relay with glitch-free initialisation |
| Serial bus communication | I2C LCD via the `hd44780` library |
| Debugging and observability | Periodic Serial telemetry and interactive commands |
| Verification | Host-side test harness with mocked hardware ([`test/`](test)) |
| Code review and refactoring | Documented in [`docs/code-review.md`](docs/code-review.md) and [`CHANGELOG.md`](CHANGELOG.md) |

## Future improvements

> None of the items below are implemented. They are possible next steps.

- **Hardware validation of v1.1.0**, using the checklist in [`docs/testing.md`](docs/testing.md).
- **Move IR2 off D13** to a spare pin in the next wiring revision.
- **ESP32 port** with Wi-Fi, to publish occupancy and light state (e.g. over MQTT).
- **Remote monitoring dashboard** showing live occupancy, entries and exits per room.
- **Multi-room deployment**, with one node per doorway reporting to a central service.
- **Data logging** with timestamps (RTC or network time) to study occupancy patterns.
- **Occupancy prediction with machine learning:** learn daily patterns from the
  logged data to pre-light rooms or flag anomalies.
- **Energy optimisation:** measure actual lighting on-time against a baseline, to
  estimate savings with real data.
- **More robust sensing:** a third beam, or a time-of-flight / thermal sensor, to
  handle groups and simultaneous crossings.
- **Persistent counters** in EEPROM, so a reboot does not reset occupancy.

## Repository structure

```text
smart-room-lighting-counter/
├── README.md
├── CHANGELOG.md
├── LICENSE                                             # MIT
├── firmware/
│   ├── smart_room/smart_room.ino                       # v1.1.0, improved (recommended)
│   └── original/presentation_code/presentation_code.ino # v1.0.0, as presented
├── hardware/
│   ├── components.md                                   # bill of materials
│   └── wiring.md                                       # pin map and connection diagram
├── docs/
│   ├── system-architecture.md
│   ├── state-machine.md
│   ├── code-review.md                                  # review findings, v1.0.0 → v1.1.0
│   └── testing.md                                      # test levels and hardware checklist
├── media/                                              # photographs of the real prototype
└── test/                                               # host-side logic tests with mocks
```

## Author and academic context

**Aon Haddad**, Computer Engineering, University of Sharjah ·
[GitHub](https://github.com/AonHaddad) ·
[LinkedIn](https://www.linkedin.com/in/aonhaddad/)

The project was originally developed for the **Embedded Systems Design** course at
the **University of Sharjah** and completed in **November 2026**. I implemented the
system myself: firmware, hardware integration, circuit assembly, troubleshooting and
testing of the physical prototype. That original code is kept unchanged in
[`firmware/original/`](firmware/original/presentation_code/presentation_code.ino).

The v1.1.0 firmware, the host-side tests and the documentation in this repository
were produced after the course with AI assistance (Claude), as a review and
refinement of my original work. I directed the review and checked the results.
v1.1.0 compiles for the Arduino Uno and passes the host-side tests, but it has
not yet been tested on the physical prototype.

## License

Released under the [MIT License](LICENSE).
