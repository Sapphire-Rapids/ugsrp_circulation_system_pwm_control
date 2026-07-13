# Contributing

Thank you for improving this project. Keep the firmware, GUI, and documentation behavior consistent whenever possible.

## Local Development

Requirements:

- Python 3.9 or newer
- Arduino CLI or Arduino IDE
- Arduino AVR Boards core

Install the Python dependency:

```powershell
python -m pip install -r requirements.txt
```

Run the baseline checks:

```powershell
python -m py_compile fan_control_gui.py
arduino-cli compile --fqbn arduino:avr:uno arduino_fan_pwm5
```

## Change Guidelines

- Update `docs/SERIAL_PROTOCOL.md` whenever the serial command or response format changes.
- Update `docs/HARDWARE.md` whenever pin assignments, timer usage, or feedback calculations change.
- Verify new GUI controls at the default Windows scaling level and at the minimum supported window size.
- Avoid `delay()`, `millis()`, and `micros()` in the Uno/Nano code path because Timer0 is used for 25 kHz PWM.
- Do not commit virtual environments, Arduino build output, serial logs, or user-specific IDE settings.

## Reporting Hardware Problems

Include the board model, load model, power-supply rating, wiring description, serial `STATUS` output, and reproducible steps. Do not publish device serial numbers, account credentials, or other sensitive information.
