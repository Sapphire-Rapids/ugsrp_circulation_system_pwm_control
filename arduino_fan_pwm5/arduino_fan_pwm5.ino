/*
  Arduino PWM5 pump controller

  Serial protocol:
    SET 0..100   -> manual steady PWM percent
    0..100       -> set speed percent
    MODE MANUAL|BLOOD|GI|KIDNEY
    LIMIT 0..100 -> set maximum PWM percent for pulse modes
    FREQ Hz      -> set pulse frequency, for example FREQ 1.20
    STATUS       -> print current speed and tach feedback
    PING         -> replies PONG

  Wiring notes:
    - Do not power a 12 V PC fan from the Arduino 5 V pin.
    - Fan power supply GND and Arduino GND must be connected together.
    - For a 4-wire PC fan, connect the PWM control wire to Arduino D5.
    - Connect the fan tach feedback wire to Arduino A0.
*/

#include <Arduino.h>

const byte FAN_PWM_PIN = 5;
const byte FAN_TACH_PIN = A0;
const char TACH_PIN_LABEL[] = "A0";
const long SERIAL_BAUD = 115200;
const byte LINE_BUFFER_SIZE = 32;
const byte TACH_PULSES_PER_REV = 2;
const unsigned int RPM_UPDATE_MS = 1000;
const unsigned int TACH_MIN_PULSE_US = 3000;  // Reject pulse rates above 10000 RPM.
const unsigned int TACH_MIN_LOW_US = 80;      // Reject narrow 25 kHz PWM coupling spikes.
const unsigned int MIN_FREQ_MILLIHZ = 10;     // 0.01 Hz
const unsigned int MAX_FREQ_MILLIHZ = 5000;   // 5.00 Hz

// Set to 0 if you prefer Arduino's default analogWrite frequency on D5.
// On Uno/Nano this changes Timer0, so millis(), micros(), and delay() are not reliable.
#if defined(__AVR_ATmega328P__) || defined(__AVR_ATmega168__)
const bool USE_25KHZ_PWM_ON_PIN5 = true;
const byte PWM_TOP = 79;  // 16 MHz / 8 / (79 + 1) = 25 kHz
const bool USE_A0_PIN_CHANGE_TACH = true;
#else
const bool USE_25KHZ_PWM_ON_PIN5 = false;
const bool USE_A0_PIN_CHANGE_TACH = false;
#endif

char lineBuffer[LINE_BUFFER_SIZE];
byte lineLength = 0;
byte currentSpeed = 0;
byte manualSpeed = 0;
byte pwmLimit = 80;
unsigned int currentRpm = 0;
unsigned int pulseFreqMilliHz = 1200;
unsigned long modeStartMs = 0;

enum PumpMode : byte {
  MODE_MANUAL,
  MODE_BLOOD,
  MODE_GI,
  MODE_KIDNEY
};

PumpMode currentMode = MODE_MANUAL;

#if defined(__AVR_ATmega328P__) || defined(__AVR_ATmega168__)
volatile bool tachLastHigh = true;
volatile unsigned long tachPulseTotal = 0;
volatile unsigned long tachLowStartUs = 0;
volatile unsigned long lastTachPulseUs = 0;
volatile unsigned long systemMs = 0;
#endif

unsigned long lastRpmUpdateMs = 0;
unsigned long lastRpmPulseTotal = 0;

unsigned long nowMillisSafe() {
#if defined(__AVR_ATmega328P__) || defined(__AVR_ATmega168__)
  unsigned long nowMs = 0;
  noInterrupts();
  nowMs = systemMs;
  interrupts();
  return nowMs;
#else
  return millis();
#endif
}

#if defined(__AVR_ATmega328P__) || defined(__AVR_ATmega168__)
unsigned long timer1MicrosApprox() {
  return (systemMs * 1000UL) + ((unsigned long)TCNT1 * 4UL);
}

ISR(PCINT1_vect) {
  bool tachHigh = (PINC & _BV(PC0)) != 0;
  unsigned long nowUs = timer1MicrosApprox();

  if (tachLastHigh && !tachHigh) {
    tachLowStartUs = nowUs;
  } else if (!tachLastHigh && tachHigh) {
    if ((nowUs - tachLowStartUs >= TACH_MIN_LOW_US) &&
        (nowUs - lastTachPulseUs >= TACH_MIN_PULSE_US)) {
      tachPulseTotal++;
      lastTachPulseUs = nowUs;
    }
  }
  tachLastHigh = tachHigh;
}

ISR(TIMER1_COMPA_vect) {
  systemMs++;
}
#endif

void configurePwm() {
  pinMode(FAN_PWM_PIN, OUTPUT);

#if defined(__AVR_ATmega328P__) || defined(__AVR_ATmega168__)
  if (USE_25KHZ_PWM_ON_PIN5) {
    // Fast PWM, TOP = OCR0A, non-inverting output on OC0B / Arduino D5.
    TCCR0A = _BV(COM0B1) | _BV(WGM01) | _BV(WGM00);
    TCCR0B = _BV(WGM02) | _BV(CS01);  // prescaler = 8
    OCR0A = PWM_TOP;
    OCR0B = 0;
    return;
  }
#endif

  analogWrite(FAN_PWM_PIN, 0);
}

const __FlashStringHelper *modeName(PumpMode mode) {
  switch (mode) {
    case MODE_BLOOD:
      return F("BLOOD");
    case MODE_GI:
      return F("GI");
    case MODE_KIDNEY:
      return F("KIDNEY");
    case MODE_MANUAL:
    default:
      return F("MANUAL");
  }
}

void configureTachFeedback() {
  pinMode(FAN_TACH_PIN, INPUT_PULLUP);

#if defined(__AVR_ATmega328P__) || defined(__AVR_ATmega168__)
  if (USE_A0_PIN_CHANGE_TACH) {
    noInterrupts();
    tachLastHigh = (PINC & _BV(PC0)) != 0;
    PCIFR |= _BV(PCIF1);
    PCMSK1 |= _BV(PCINT8);
    PCICR |= _BV(PCIE1);
    interrupts();
  }
#endif
}

void configureRpmTimebase() {
#if defined(__AVR_ATmega328P__) || defined(__AVR_ATmega168__)
  // Timer1 CTC: 16 MHz / 64 / (249 + 1) = 1 kHz.
  noInterrupts();
  TCCR1A = 0;
  TCCR1B = 0;
  TCNT1 = 0;
  OCR1A = 249;
  TCCR1B = _BV(WGM12) | _BV(CS11) | _BV(CS10);
  TIMSK1 |= _BV(OCIE1A);
  interrupts();
#endif
}

void updateRpm() {
#if defined(__AVR_ATmega328P__) || defined(__AVR_ATmega168__)
  unsigned long nowMs = 0;
  unsigned long pulseTotal = 0;

  noInterrupts();
  nowMs = systemMs;
  pulseTotal = tachPulseTotal;
  interrupts();

  unsigned long intervalMs = nowMs - lastRpmUpdateMs;
  if (intervalMs < RPM_UPDATE_MS) {
    return;
  }

  unsigned long pulseDelta = pulseTotal - lastRpmPulseTotal;
  currentRpm = (unsigned int)((pulseDelta * 60000UL) / (TACH_PULSES_PER_REV * intervalMs));
  lastRpmUpdateMs = nowMs;
  lastRpmPulseTotal = pulseTotal;
#else
  currentRpm = 0;
#endif
}

void writeFanPwm(byte percent) {
  if (percent > pwmLimit) {
    percent = pwmLimit;
  }
  if (percent > 100) {
    percent = 100;
  }

  currentSpeed = percent;

#if defined(__AVR_ATmega328P__) || defined(__AVR_ATmega168__)
  if (USE_25KHZ_PWM_ON_PIN5) {
    if (percent == 0) {
      TCCR0A &= ~_BV(COM0B1);
      digitalWrite(FAN_PWM_PIN, LOW);
    } else if (percent >= 100) {
      TCCR0A &= ~_BV(COM0B1);
      digitalWrite(FAN_PWM_PIN, HIGH);
    } else {
      TCCR0A |= _BV(COM0B1);
      OCR0B = (byte)((PWM_TOP * (unsigned int)percent) / 100);
    }
  } else
#endif
  {
    analogWrite(FAN_PWM_PIN, map(percent, 0, 100, 0, 255));
  }
}

byte scaleToLimit(byte permilleOfLimit) {
  return (byte)((pwmLimit * (unsigned int)permilleOfLimit) / 1000);
}

byte lerpByte(byte fromValue, byte toValue, unsigned int amount, unsigned int amountMax) {
  long delta = (long)toValue - (long)fromValue;
  return (byte)(fromValue + ((delta * (long)amount) / (long)amountMax));
}

byte pulseProfileSpeed() {
  if (currentMode == MODE_MANUAL) {
    return manualSpeed;
  }

  unsigned long periodMs = 1000000UL / pulseFreqMilliHz;
  if (periodMs < 120) {
    periodMs = 120;
  }

  unsigned int phase = (unsigned int)(((nowMillisSafe() - modeStartMs) % periodMs) * 1000UL / periodMs);

  if (currentMode == MODE_BLOOD) {
    byte base = scaleToLimit(320);
    byte mid = scaleToLimit(580);
    byte late = scaleToLimit(420);
    if (phase < 160) {
      return lerpByte(base, pwmLimit, phase, 160);
    }
    if (phase < 340) {
      return lerpByte(pwmLimit, mid, phase - 160, 180);
    }
    if (phase < 760) {
      return lerpByte(mid, base, phase - 340, 420);
    }
    if (phase < 850) {
      return lerpByte(base, late, phase - 760, 90);
    }
    return lerpByte(late, base, phase - 850, 150);
  }

  if (currentMode == MODE_GI) {
    byte base = scaleToLimit(180);
    byte shoulder = scaleToLimit(760);
    if (phase < 260) {
      return lerpByte(base, pwmLimit, phase, 260);
    }
    if (phase < 520) {
      return lerpByte(pwmLimit, shoulder, phase - 260, 260);
    }
    if (phase < 760) {
      return lerpByte(shoulder, base, phase - 520, 240);
    }
    return base;
  }

  if (currentMode == MODE_KIDNEY) {
    byte base = scaleToLimit(220);
    byte mid = scaleToLimit(520);
    if (phase < 120) {
      return lerpByte(base, mid, phase, 120);
    }
    if (phase < 240) {
      return lerpByte(mid, pwmLimit, phase - 120, 120);
    }
    if (phase < 380) {
      return lerpByte(pwmLimit, base, phase - 240, 140);
    }
    return base;
  }

  return manualSpeed;
}

void updatePumpOutput() {
  writeFanPwm(pulseProfileSpeed());
}

void printStatus(const __FlashStringHelper *prefix) {
  unsigned long pulseTotal = 0;

#if defined(__AVR_ATmega328P__) || defined(__AVR_ATmega168__)
  noInterrupts();
  pulseTotal = tachPulseTotal;
  interrupts();
#endif

  Serial.print(prefix);
  Serial.print(F(" speed="));
  Serial.print(currentSpeed);
  Serial.print(F("% mode="));
  Serial.print(modeName(currentMode));
  Serial.print(F(" limit="));
  Serial.print(pwmLimit);
  Serial.print(F("% freq_mHz="));
  Serial.print(pulseFreqMilliHz);
  Serial.print(F(" rpm="));
  Serial.print(currentRpm);
  Serial.print(F(" tach_pin="));
  Serial.print(TACH_PIN_LABEL);
  Serial.print(F(" tach_level="));
  Serial.print(digitalRead(FAN_TACH_PIN));
  Serial.print(F(" pulses="));
  Serial.print(pulseTotal);
  Serial.print(F(" ppr="));
  Serial.println(TACH_PULSES_PER_REV);
}

void setFanSpeed(byte percent) {
  if (percent > 100) {
    percent = 100;
  }

  currentMode = MODE_MANUAL;
  manualSpeed = percent;
  writeFanPwm(percent);
  printStatus(F("OK"));
}

bool parsePercent(const char *text, byte *value) {
  while (*text == ' ' || *text == '\t') {
    text++;
  }

  if (*text < '0' || *text > '9') {
    return false;
  }

  int parsed = 0;
  while (*text >= '0' && *text <= '9') {
    parsed = (parsed * 10) + (*text - '0');
    text++;
  }

  while (*text == ' ' || *text == '\t') {
    text++;
  }
  if (*text == '%') {
    text++;
  }
  while (*text == ' ' || *text == '\t') {
    text++;
  }

  if (*text != '\0') {
    return false;
  }

  if (parsed < 0 || parsed > 100) {
    return false;
  }

  *value = (byte)parsed;
  return true;
}

bool parseFrequencyMilliHz(const char *text, unsigned int *value) {
  while (*text == ' ' || *text == '\t') {
    text++;
  }

  if (*text < '0' || *text > '9') {
    return false;
  }

  unsigned long whole = 0;
  while (*text >= '0' && *text <= '9') {
    whole = (whole * 10UL) + (*text - '0');
    text++;
  }

  unsigned int fractional = 0;
  unsigned int divisor = 1;
  if (*text == '.') {
    text++;
    while (*text >= '0' && *text <= '9' && divisor < 1000) {
      fractional = (fractional * 10) + (*text - '0');
      divisor *= 10;
      text++;
    }
    while (*text >= '0' && *text <= '9') {
      text++;
    }
  }

  while (*text == ' ' || *text == '\t') {
    text++;
  }
  if ((*text == 'H' || *text == 'h') && (*(text + 1) == 'Z' || *(text + 1) == 'z')) {
    text += 2;
  }
  while (*text == ' ' || *text == '\t') {
    text++;
  }
  if (*text != '\0') {
    return false;
  }

  unsigned long milliHz = (whole * 1000UL) + ((unsigned long)fractional * 1000UL / divisor);
  if (milliHz < MIN_FREQ_MILLIHZ || milliHz > MAX_FREQ_MILLIHZ) {
    return false;
  }

  *value = (unsigned int)milliHz;
  return true;
}

void setPumpMode(PumpMode mode) {
  currentMode = mode;
  modeStartMs = nowMillisSafe();
  updatePumpOutput();
  printStatus(F("OK"));
}

void handleLine(char *line) {
  char *command = line;
  while (*command == ' ' || *command == '\t') {
    command++;
  }

  for (char *p = command; *p; p++) {
    if (*p >= 'a' && *p <= 'z') {
      *p = *p - 'a' + 'A';
    }
  }

  if (strcmp(command, "PING") == 0) {
    Serial.println(F("PONG"));
    return;
  }

  if (strcmp(command, "STATUS") == 0) {
    updateRpm();
    printStatus(F("STATUS"));
    return;
  }

  if (strncmp(command, "MODE", 4) == 0) {
    char *modeText = command + 4;
    while (*modeText == ' ' || *modeText == '\t') {
      modeText++;
    }
    if (strcmp(modeText, "MANUAL") == 0) {
      setPumpMode(MODE_MANUAL);
    } else if (strcmp(modeText, "BLOOD") == 0) {
      pulseFreqMilliHz = 1200;
      setPumpMode(MODE_BLOOD);
    } else if (strcmp(modeText, "GI") == 0 || strcmp(modeText, "DIGESTIVE") == 0) {
      pulseFreqMilliHz = 50;
      setPumpMode(MODE_GI);
    } else if (strcmp(modeText, "KIDNEY") == 0 || strcmp(modeText, "RENAL") == 0) {
      pulseFreqMilliHz = 100;
      setPumpMode(MODE_KIDNEY);
    } else {
      Serial.println(F("ERR expected: MODE MANUAL|BLOOD|GI|KIDNEY"));
    }
    return;
  }

  byte percent = 0;
  if (strncmp(command, "LIMIT", 5) == 0) {
    if (parsePercent(command + 5, &percent)) {
      pwmLimit = percent;
      if (manualSpeed > pwmLimit) {
        manualSpeed = pwmLimit;
      }
      updatePumpOutput();
      printStatus(F("OK"));
    } else {
      Serial.println(F("ERR expected: LIMIT 0..100"));
    }
    return;
  }

  unsigned int milliHz = 0;
  if (strncmp(command, "FREQ", 4) == 0) {
    if (parseFrequencyMilliHz(command + 4, &milliHz)) {
      pulseFreqMilliHz = milliHz;
      modeStartMs = nowMillisSafe();
      updatePumpOutput();
      printStatus(F("OK"));
    } else {
      Serial.println(F("ERR expected: FREQ 0.01..5.00"));
    }
    return;
  }

  if (strncmp(command, "SET", 3) == 0) {
    if (parsePercent(command + 3, &percent)) {
      setFanSpeed(percent);
    } else {
      Serial.println(F("ERR expected: SET 0..100"));
    }
    return;
  }

  if (parsePercent(command, &percent)) {
    setFanSpeed(percent);
  } else {
    Serial.println(F("ERR unknown command"));
  }
}

void readSerialLines() {
  while (Serial.available() > 0) {
    char c = (char)Serial.read();

    if (c == '\r') {
      continue;
    }

    if (c == '\n') {
      lineBuffer[lineLength] = '\0';
      if (lineLength > 0) {
        handleLine(lineBuffer);
      }
      lineLength = 0;
      continue;
    }

    if (lineLength < LINE_BUFFER_SIZE - 1) {
      lineBuffer[lineLength++] = c;
    } else {
      lineLength = 0;
      Serial.println(F("ERR command too long"));
    }
  }
}

void setup() {
  Serial.begin(SERIAL_BAUD);
  configurePwm();
  configureTachFeedback();
  configureRpmTimebase();
  modeStartMs = nowMillisSafe();
  setFanSpeed(0);
  Serial.println(F("READY fan_pwm_pin=5 tach_pin=A0 baud=115200"));
}

void loop() {
  updatePumpOutput();
  updateRpm();
  readSerialLines();
}
