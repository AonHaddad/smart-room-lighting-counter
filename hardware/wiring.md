# Wiring and pin configuration

These are the pins used by the final firmware. They match the physical prototype.

| Component | Signal | Arduino pin | Pin mode / level |
|---|---|---|---|
| IR receiver 1 (outer beam) | Output | **D11** | `INPUT_PULLUP`, polarity auto-calibrated |
| IR receiver 2 (inner beam) | Output | **D13** | `INPUT_PULLUP`, polarity auto-calibrated |
| Reset button | One leg (other leg to GND) | **D4** | `INPUT_PULLUP`, pressed = LOW |
| Relay module | IN | **D8** | Output, **active LOW** (HIGH = off) |
| Buzzer | + | **D9** | Output, `tone()` |
| LDR divider | Midpoint | **A0** | Analog input, 0–1023 |
| LCD I2C backpack | SDA | **A4** | I2C data |
| LCD I2C backpack | SCL | **A5** | I2C clock |
| All modules | VCC / GND | 5V / GND | Common ground |

"IR1 then IR2" is an **entry**, so IR1 must be the beam on the outside of the
doorway and IR2 the beam on the inside.

## Connection overview

```mermaid
flowchart LR
    subgraph Inputs
        IR1["IR receiver 1<br/>(outer beam)"]
        IR2["IR receiver 2<br/>(inner beam)"]
        BTN["Reset button"]
        LDR["LDR + 10 kΩ<br/>divider"]
    end

    UNO(("Arduino<br/>Uno R3"))

    subgraph Outputs
        RELAY["Relay module<br/>(active LOW)"]
        LED["Blue LED + 330 Ω<br/>(room light)"]
        BUZ["Buzzer"]
        LCD["16×2 LCD<br/>I2C backpack"]
    end

    IR1 -- D11 --> UNO
    IR2 -- D13 --> UNO
    BTN -- D4 --> UNO
    LDR -- A0 --> UNO
    UNO -- D8 --> RELAY
    RELAY -- "switched contact" --> LED
    UNO -- D9 --> BUZ
    UNO -- "SDA A4 / SCL A5" --> LCD
```

## Circuit notes

- **LDR divider:** the firmware treats a *lower* reading as *darker* (dark below 470,
  bright above 530). So the LDR sits between 5 V and A0, and the 10 kΩ resistor
  between A0 and GND. If you swap them, the reading is inverted and the light
  logic runs backwards.
- **Relay and LED:** the LED and its 330 Ω resistor are switched through the relay
  contact. The light is off when the relay is de-energised (D8 HIGH), which is the
  state at power-up.
- **IR receivers:** both inputs use the internal pull-ups. At start-up the firmware
  samples each receiver 40 times with the beam clear and learns its "clear"
  level. So modules that output either HIGH or LOW when the beam is received both
  work without code changes.
- **D13:** D13 also drives the Uno's on-board "L" LED. It works as an input on the
  Uno R3, but a spare pin (e.g. D2/D3) is a better choice in a future revision.
  See [`docs/code-review.md`](../docs/code-review.md#12-using-d13-as-an-input-hardware-note-no-code-change).
- **Common ground:** every module (relay, IR pairs, LCD backpack) must share GND
  with the Arduino.

> A drawn schematic (Fritzing or KiCad) of the exact breadboard layout is a planned
> addition. Until then, this table and the photographs in [`media/`](../media) are the
> reference.
