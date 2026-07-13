# Hardware and Wiring

## Target Hardware

The complete firmware path targets an Arduino Uno R3 or a classic Nano based on the ATmega328P:

- D5 / OC0B: approximately 25 kHz PWM output
- A0 / PCINT8: digital tachometer pulse input
- USB serial: 115200 baud

Although A0 is labeled as an analog input, the ATmega328P can use it as a digital input. The firmware enables its internal pull-up and counts feedback pulses with a pin-change interrupt.

## Recommended Connections

| Signal | Connection | Requirement |
| --- | --- | --- |
| PWM control | Arduino D5 | Device control input, not device power input |
| Tach feedback | Arduino A0 | Feedback voltage must remain within the Arduino input range |
| Signal ground | Arduino GND and external supply GND | A common ground is required |
| Pump/fan positive | Correctly rated external supply positive | Do not connect to Arduino 5 V |
| Pump/fan ground | External supply negative | Connect to the common ground |

Wire colors are not standardized across all 4-wire devices. A PC fan commonly uses black for ground, yellow for power, green for tach, and blue for PWM, but pumps and vendor-specific assemblies may use a different order. Always follow the connector label or datasheet.

## PWM Electrical Interface

The classic 4-wire fan specification calls for an approximately 25 kHz open-drain or open-collector PWM driver. Driving the input directly with Arduino D5 works with some devices but is not equivalent to the standard interface. For long-term operation or multiple devices, use an NPN transistor or a small-signal MOSFET and adjust the firmware output polarity if the interface inverts the signal.

This project generates a control signal only. It does not carry load current. Pump startup current can be substantially higher than steady-state current, so the external supply should have adequate margin.

## Tachometer Feedback

The firmware defaults are:

- Two pulses per revolution
- A0 internal pull-up enabled
- One-second RPM calculation window
- Low pulses shorter than 80 us are rejected as noise
- Pulses less than 3000 us apart are rejected, filtering readings above approximately 10000 RPM

If the device does not produce two pulses per revolution, change:

```cpp
const byte TACH_PULSES_PER_REV = 2;
```

Do not reuse the current connection without modification if the feedback is an analog voltage, uses a different frequency range, is push-pull, or exceeds 5 V. Consult the device specification and add a divider, buffer, optocoupler, or level shifter as required.

## Power-On Checklist

1. With Arduino signals disconnected, verify the external supply voltage and polarity.
2. Turn power off before completing the common-ground, PWM, and tach connections.
3. Keep the tubing visible during first power-on and be ready to disconnect load power immediately.
4. Start at a low PWM value. If the pump cannot start, briefly raise PWM and then reduce it.
5. Test `0%`, `25%`, `50%`, `75%`, and the configured limit while recording flow, noise, temperature, and RPM.
6. If RPM does not generally follow output changes, verify that the PWM control wire is not connected to A0 and that the tach wire is not connected to D5.

## Fluid-System Safety

- Physically separate pumps and tubing joints from exposed electronics. Do not place the Arduino below a connection that can leak.
- Determine whether the pump permits dry running. Prime the pump and remove trapped air when dry running is prohibited.
- Use tubing and fittings rated for the maximum blocked-flow pressure. Add a relief path or bypass when necessary.
- Conductive, corrosive, hot, or biological fluids require additional containment, insulation, and cleaning procedures.
- This project does not provide an independent hardware emergency stop. The test rig should include a switch that directly disconnects pump power.

## Timer Usage

The Uno/Nano code path configures Timer0 for 25 kHz Fast PWM on D5, making the Arduino core implementations of `delay()`, `millis()`, and `micros()` unreliable. Timer1 supplies a separate 1 ms timebase, and an A0 pin-change interrupt counts tach pulses.

On other boards, the sketch falls back to `analogWrite()`, but no matching tach interrupt is currently implemented, so RPM remains 0. Porting requires selecting appropriate PWM and timebase timers plus a compatible feedback interrupt for the target MCU.
