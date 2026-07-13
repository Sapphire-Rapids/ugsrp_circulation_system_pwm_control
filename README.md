# UGSRP Circulation System PWM Control

[![Validate](https://github.com/Sapphire-Rapids/ugsrp_circulation_system_pwm_control/actions/workflows/validate.yml/badge.svg)](https://github.com/Sapphire-Rapids/ugsrp_circulation_system_pwm_control/actions/workflows/validate.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

An Arduino Uno/Nano controller for PWM pumps and 4-wire PWM fans. The firmware generates an approximately 25 kHz PWM signal on D5, while the Python/Tkinter GUI provides steady-speed control, three physiology-inspired pulse modes, adjustable PWM and frequency limits, and tachometer feedback from A0.

> [!WARNING]
> This project is intended for education, prototyping, and benchtop fluid-circulation experiments. It is not a medical device or a validated physiological simulator. Power the pump or fan from a correctly rated external supply, never from the Arduino 5 V pin.

## Features

- Manual `0-100%` PWM control.
- `Blood`, `Digestive`, and `Kidney` pulse profiles.
- Adjustable final PWM limit and `0.01-5.00 Hz` pulse frequency.
- A0 tachometer input, RPM calculation, and once-per-second status updates.
- Human-readable serial protocol at `115200` baud.
- Automatic `SET 0` command when the GUI closes.
- GitHub Actions checks for Python syntax and Arduino Uno firmware compilation.

## Hardware Compatibility

| Hardware | PWM output | Tach/RPM | Support level |
| --- | --- | --- | --- |
| Arduino Uno R3 / ATmega328P Nano | D5, approximately 25 kHz | A0, 2 pulses per revolution | Full support |
| Other Arduino boards | D5, board-default PWM | Currently reports 0 RPM | Timer and interrupt porting required |
| 4-wire PWM pump or fan | Control input connected to D5 | Feedback output connected to A0 | Open-drain interface recommended |

The firmware assumes two tach pulses per revolution, which is common for 4-wire PC fans. A pump may instead use a different pulse count, an analog feedback voltage, or another interface entirely. Check the device datasheet before making connections.

## Quick Start

### 1. Wire the Hardware

| Device signal | Arduino connection | Notes |
| --- | --- | --- |
| PWM control | D5 / PWM5 | Control signal only, not load power |
| Tach feedback | A0 | Used as a digital input with the internal pull-up enabled |
| Signal ground | GND | Arduino and external supply must share ground |
| Pump/fan power | External supply | Match the voltage and current rating on the device |

See [Hardware and Wiring](docs/HARDWARE.md) for electrical details, open-drain guidance, safety notes, and troubleshooting. Wire colors are not a reliable standard; verify every connection against the device pinout.

### 2. Flash the Firmware

Open the following sketch in Arduino IDE:

```text
arduino_fan_pwm5/arduino_fan_pwm5.ino
```

Select `Arduino Uno` and the correct serial port, then upload the sketch. Arduino CLI can also be used:

```powershell
arduino-cli core install arduino:avr
arduino-cli compile --fqbn arduino:avr:uno arduino_fan_pwm5
arduino-cli upload -p COM5 --fqbn arduino:avr:uno arduino_fan_pwm5
```

Replace `COM5` with the port assigned to your board.

### 3. Run the GUI

From Windows PowerShell:

```powershell
python -m pip install -r requirements.txt
python fan_control_gui.py
```

If your installation uses the Python Launcher:

```powershell
py -m pip install -r requirements.txt
py fan_control_gui.py
```

Select the Arduino serial port and click `Connect`. Use `Manual PWM` for steady output, `Pulse mode` to select a profile and adjust its limits, and `Tach feedback` to monitor RPM.

## Pulse Modes

These profiles are engineering approximations intended to make circulation experiments easy to tune. They do not reproduce real organ pressure, flow, compliance, or control mechanisms.

| Mode | Default frequency | Profile | Inspiration |
| --- | ---: | --- | --- |
| `Blood` | `1.20 Hz` / 72 cycles per minute | Fast rise, slower decay, small late rebound | Resting heart rate and systolic/diastolic rhythm |
| `Digestive` | `0.05 Hz` / 3 cycles per minute | Broad pulse, gradual transport, long low-flow interval | Gastric slow-wave and peristaltic rhythm |
| `Kidney` | `0.10 Hz` / 6 cycles per minute | Low baseline with intermittent smooth propulsion | Renal pelvis and ureteral transport |
| `Manual` | Not applicable | Constant PWM | Direct benchtop control |

`PWM limit` caps the final output in every mode, including manual mode. Some pumps cannot start at low duty cycles. If necessary, briefly raise PWM to start the pump, then reduce it while monitoring flow, noise, and temperature.

## Serial Protocol

The firmware accepts newline-terminated ASCII commands:

```text
SET 50
MODE BLOOD
LIMIT 80
FREQ 1.20
STATUS
PING
```

Example status response:

```text
STATUS speed=50% mode=BLOOD limit=80% freq_mHz=1200 rpm=1320 tach_pin=A0 tach_level=1 pulses=44 ppr=2
```

See the [Serial Protocol Reference](docs/SERIAL_PROTOCOL.md) for all commands, response fields, and error formats.

## Implementation Notes

On an Uno or classic Nano, the firmware configures Timer0 to generate 25 kHz PWM on D5 and uses Timer1 as an independent 1 ms timebase. The firmware therefore does not depend on `delay()`, `millis()`, or `micros()`. To use Arduino's default PWM frequency, set `USE_25KHZ_PWM_ON_PIN5` to `false` in the sketch and review the tachometer timing behavior for the target board.

Repository layout:

```text
.
|-- arduino_fan_pwm5/
|   `-- arduino_fan_pwm5.ino
|-- docs/
|   |-- HARDWARE.md
|   `-- SERIAL_PROTOCOL.md
|-- fan_control_gui.py
|-- requirements.txt
`-- README.md
```

## References

- [Arduino UNO R3 hardware documentation](https://docs.arduino.cc/hardware/uno-rev3)
- [American Heart Association: All About Heart Rate](https://www.heart.org/en/health-topics/high-blood-pressure/the-facts-about-high-blood-pressure/all-about-heart-rate-pulse)
- [NCBI Bookshelf: Physiology, Peristalsis](https://www.ncbi.nlm.nih.gov/books/NBK556137/)
- [PubMed: Human stomach mechanical activity at about three cycles per minute](https://pubmed.ncbi.nlm.nih.gov/11316403/)
- [PMC: Control of Urinary Drainage and Voiding](https://pmc.ncbi.nlm.nih.gov/articles/PMC4348679/)
- [4-Wire PWM Controlled Fans Specification, Revision 1.3](https://glkinst.com/cables/cable_pics/4_Wire_PWM_Spec.pdf)

## Contributing

Bug reports and improvements are welcome. Read [CONTRIBUTING.md](CONTRIBUTING.md) before submitting a change.

## License

This project is released under the [MIT License](LICENSE).
