# Serial Protocol Reference

## Transport

- Baud rate: `115200`
- Data format: Arduino default `8-N-1`
- Encoding: ASCII
- Command terminator: LF (`\n`); CR (`\r`) is ignored
- Commands are case-insensitive
- Maximum valid line length: 31 characters

Every command should be followed by a device response. The GUI also sends a quiet `STATUS` request once per second.

## Commands

| Command | Argument | Effect |
| --- | --- | --- |
| `SET n` | `0..100` | Switch to manual mode and set steady PWM |
| `n` | `0..100` | Short form of `SET n` |
| `MODE MANUAL` | None | Switch to manual mode |
| `MODE BLOOD` | None | Select the blood-inspired profile and reset frequency to 1.20 Hz |
| `MODE GI` | None | Select the digestive profile and reset frequency to 0.05 Hz |
| `MODE KIDNEY` | None | Select the kidney/ureter profile and reset frequency to 0.10 Hz |
| `LIMIT n` | `0..100` | Set the final PWM output limit |
| `FREQ hz` | `0.01..5.00` | Set the current pulse frequency |
| `STATUS` | None | Return output, mode, frequency, and tach state |
| `PING` | None | Return `PONG` |

Aliases: `MODE DIGESTIVE` is equivalent to `MODE GI`, and `MODE RENAL` is equivalent to `MODE KIDNEY`. Percentage arguments may include a trailing `%`, such as `SET 50%`.

A `MODE` command loads that profile's default frequency. Send custom profile settings in this order:

```text
MODE BLOOD
LIMIT 80
FREQ 1.35
```

## Responses

After a successful state change, the device returns a complete status line beginning with `OK`. An explicit query begins with `STATUS`:

```text
OK speed=50% mode=MANUAL limit=80% freq_mHz=1200 rpm=1320 tach_pin=A0 tach_level=1 pulses=44 ppr=2
STATUS speed=50% mode=MANUAL limit=80% freq_mHz=1200 rpm=1320 tach_pin=A0 tach_level=1 pulses=44 ppr=2
```

| Field | Meaning |
| --- | --- |
| `speed` | PWM percentage currently written after applying the output limit |
| `mode` | `MANUAL`, `BLOOD`, `GI`, or `KIDNEY` |
| `limit` | Final PWM output limit |
| `freq_mHz` | Pulse frequency in millihertz; 1200 means 1.20 Hz |
| `rpm` | Speed calculated over the most recent update window |
| `tach_pin` | Feedback input label |
| `tach_level` | Feedback pin logic level at query time |
| `pulses` | Total filtered feedback pulses since startup |
| `ppr` | Pulses per revolution |

The device prints the following lines during startup:

```text
OK speed=0% mode=MANUAL limit=80% freq_mHz=1200 rpm=0 tach_pin=A0 tach_level=1 pulses=0 ppr=2
READY fan_pwm_pin=5 tach_pin=A0 baud=115200
```

## Errors

Invalid input returns a human-readable line beginning with `ERR`, for example:

```text
ERR expected: SET 0..100
ERR expected: FREQ 0.01..5.00
ERR unknown command
ERR command too long
```

An invalid command does not change the current settings.
