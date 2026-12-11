// Холодний калібрувальний пролив для основної Nano (ATmega328P, 16 МГц).
// Панель 011: кнопка «2 еспресо» запускає пролив, повторне натискання зупиняє.
// Як і для 013, увімкніть NEOSWSERIAL_EXTERNAL_PCINT у NeoSWSerial.h.
// Для калібрування зберіть повну порцію й виміряйте її об'єм.
// Новий поріг = поточний поріг × 1000 / виміряний об'єм у мл.

#include <Arduino.h>
#include <NeoSWSerial.h>
#include <util/atomic.h>

#ifndef NEOSWSERIAL_EXTERNAL_PCINT
#error "Enable NEOSWSERIAL_EXTERNAL_PCINT in NeoSWSerial.h for panel and flowmeter interrupts"
#endif

const uint16_t PULSES_PER_LITRE = 2855;  // Номінал ODE AB32-S21PO12C-11R за паспортом - 1925
const uint16_t PUMP_ON_MS = 500;
const uint16_t PUMP_PAUSE_MS = 1000;
const uint16_t NO_FLOW_MS = 10000;  // Від старту або останнього імпульсу
const uint8_t DIMMER_LEVEL_90_PERCENT = 191;  // Крива помпи зі скетчу 013
const uint16_t FIRE_DELAY_TICKS = 19850 - 77 * DIMMER_LEVEL_90_PERCENT;
const uint8_t GATE_PULSE_TICKS = 60;  // Timer1 / 8, один такт = 0,5 мкс

const uint8_t ZERO_CROSS_PIN = 2;
const uint8_t GATE_PIN = 3;
const uint8_t HEATER_PIN = 4;
const uint8_t FLOW_PIN = 5;
NeoSWSerial panel(9, 8);  // RX, TX

volatile bool runActive = false;
volatile bool pumpOn = false;
volatile uint16_t pulses = 0;
uint32_t phaseStartedMs;
uint32_t lastFlowMs;
uint16_t lastSeenPulses;

// Викликається з переривання або атомарного блока. Скасовує також відкладений імпульс.
void stopPump() {
  pumpOn = false;
  TIMSK1 = 0;
  digitalWrite(GATE_PIN, LOW);
}

void onZeroCross() {
  digitalWrite(GATE_PIN, LOW);
  TIMSK1 = 0;
  if (pumpOn) {
    TCNT1 = 0;
    OCR1A = FIRE_DELAY_TICKS;
    TIFR1 = _BV(OCF1A);
    TIMSK1 = _BV(OCIE1A);
  }
}

ISR(TIMER1_COMPA_vect) {
  digitalWrite(GATE_PIN, HIGH);
  OCR1B = TCNT1 + GATE_PULSE_TICKS;
  TIFR1 = _BV(OCF1B);
  TIMSK1 = _BV(OCIE1B);
}

ISR(TIMER1_COMPB_vect) {
  digitalWrite(GATE_PIN, LOW);
  TIMSK1 = 0;
}

ISR(PCINT0_vect) {
  NeoSWSerial::rxISR(PINB);
}

ISR(PCINT2_vect) {
  // У групі PCINT2 увімкнено лише D5. Рахуємо зростаючі фронти в обох фазах.
  if (runActive && (PIND & _BV(PD5)) && pulses < PULSES_PER_LITRE) {
    if (++pulses == PULSES_PER_LITRE) {
      stopPump();
    }
  }
}

void startRun() {
  phaseStartedMs = lastFlowMs = millis();
  lastSeenPulses = 0;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    pulses = 0;
    runActive = true;
    pumpOn = true;
  }
  panel.print(F("P21\n"));
  Serial.print(F("START target_pulses="));
  Serial.println(PULSES_PER_LITRE);
}

void finishRun(const __FlashStringHelper *reason) {
  uint16_t total;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    stopPump();
    runActive = false;
    total = pulses;
  }
  panel.print(F("P20\n"));
  Serial.print(total == PULSES_PER_LITRE ? F("DONE") : reason);
  Serial.print(F(" pulses="));
  Serial.println(total);
}

void updateRun() {
  const uint32_t now = millis();
  uint16_t count;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    count = pulses;
  }
  if (count == PULSES_PER_LITRE) {
    finishRun(F("DONE"));
    return;
  }
  if (count != lastSeenPulses) {
    lastFlowMs = now;
    lastSeenPulses = count;
  }
  if (now - lastFlowMs >= NO_FLOW_MS) {
    finishRun(F("NO_FLOW"));
    return;
  }

  if (now - phaseStartedMs >= (pumpOn ? PUMP_ON_MS : PUMP_PAUSE_MS)) {
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
      if (pumpOn) {
        stopPump();
      } else if (pulses < PULSES_PER_LITRE) {
        pumpOn = true;
      }
    }
    phaseStartedMs = now;
  }
}

void readPanelByte(char c) {
  static char frame[2];
  static uint8_t length = 0;
  if (c == '\r') return;
  if (c == '\n') {
    if (length == 2 && frame[0] == 'B' && frame[1] == '2') {
      if (runActive) finishRun(F("CANCELLED"));
      else startRun();
    }
    length = 0;
  } else if (length < sizeof(frame)) {
    frame[length++] = c;
  } else {
    length = sizeof(frame) + 1;  // Відкидаємо весь задовгий кадр до '\n'.
  }
}

void setup() {
  digitalWrite(HEATER_PIN, LOW);
  pinMode(HEATER_PIN, OUTPUT);
  digitalWrite(GATE_PIN, LOW);
  pinMode(GATE_PIN, OUTPUT);
  pinMode(ZERO_CROSS_PIN, INPUT);
  TIMSK1 = 0;
  TCCR1A = 0;
  TCCR1B = _BV(CS11);
  attachInterrupt(digitalPinToInterrupt(ZERO_CROSS_PIN), onZeroCross, RISING);

  pinMode(FLOW_PIN, INPUT_PULLUP);
  PCMSK2 = _BV(PCINT21);
  PCIFR = _BV(PCIF2);
  PCICR |= _BV(PCIE2);

  Serial.begin(115200);
  panel.begin(19200);
  panel.print(F("P20\n"));
  Serial.println(F("READY - press B2"));
}

void loop() {
  if (panel.available()) readPanelByte(panel.read());
  if (runActive) updateRun();
}
