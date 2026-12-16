# Components

The bill of materials for the physical prototype.

| Qty | Component | Role in the system | Notes |
|---|---|---|---|
| 1 | Arduino Uno R3 (ATmega328P) | Main controller | Powered and programmed over USB |
| 2 | IR break-beam pairs (transmitter + receiver) | Detect a person crossing the doorway, and their direction | IR1 = outer beam, IR2 = inner beam. Output polarity is detected automatically at start-up |
| 1 | Light-dependent resistor (LDR) | Ambient light sensing | Read on A0 |
| 1 | 10 kΩ resistor | LDR voltage divider | |
| 1 | 16×2 character LCD with I2C backpack | Local status display | Driven by the `hd44780` library (`hd44780_I2Cexp`), which auto-detects the I2C address |
| 1 | 5 V single-channel relay module | Switches the room light | **Active-low** input (LOW = relay energised) |
| 1 | Blue LED | Represents the room lighting | Low-voltage only |
| 1 | 330 Ω resistor | LED current limiting | |
| 1 | Buzzer | Audible feedback for entry, exit and reset | Driven with `tone()` |
| 1 | Push button | Resets all counters | Uses the internal pull-up; pressed = LOW |
| 1 | Breadboard | Prototyping | |
| — | Jumper wires | Interconnections | |
| 1 | USB cable | Power and Serial Monitor | |
| 1 | Cardboard / foam-board room model | Physical room and doorway prototype | Holds the beams across the doorway |

> **Safety:** the relay switches only the low-voltage LED circuit. The prototype does
> not control mains-voltage equipment. Switching mains loads needs a suitably rated
> relay, an enclosure, and proper isolation. That is outside the scope of this project.

## Software dependencies

| Library | Source | Used for |
|---|---|---|
| `Wire` | Built into the Arduino core | I2C bus |
| `hd44780` (by Bill Perry) | Arduino Library Manager | LCD driver. This project uses the `hd44780_I2Cexp` I/O class |

See [`wiring.md`](wiring.md) for the pin connections.
