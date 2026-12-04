/* SEMI-AUTOMATIC WHITEBOARD WIPER
   Arduino Uno + L298N (channel A) + 6 V TT gear motor, rack-and-pinion drive.
   Cycle: home -> forward until END switch -> pause -> reverse until HOME switch.
   Runs TOTAL_CYCLES cycles. Travel: 24 cm. A timeout stops the motor
   and shows an error. */
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

LiquidCrystal_I2C lcd(0x27, 16, 2);

// Pins
const byte RUN_PIN = 2;         // rocker switch
const byte HOME_LIMIT_PIN = 4;  // home limit switch
const byte END_LIMIT_PIN = 3;   // end-of-travel limit switch
const byte ENA_PIN = 5, IN1_PIN = 7, IN2_PIN = 8;   // L298N
const byte BUZZER_PIN = 9, GREEN_PIN = 10, RED_PIN = 11;

// Settings
const byte SPEED = 90;                          // PWM (0-255)
const unsigned long MAX_MOVE_TIME_MS = 25000UL; // safety timeout per stroke
const unsigned long PAUSE_TIME_MS = 300UL;      // pause before reversing
const byte TOTAL_CYCLES = 2;

enum State { WAITING, HOMING, FORWARD, PAUSING, REVERSING, COMPLETE, FAULT };
State state = WAITING;
unsigned long startedAt = 0;
bool previousRunOn = false;
byte currentCycle = 0;

void showStatus(const char* l1, const char* l2) {
  lcd.clear();
  lcd.setCursor(0, 0); lcd.print(l1);
  lcd.setCursor(0, 1); lcd.print(l2);
}

void setLeds(bool green, bool red) {
  digitalWrite(GREEN_PIN, green);
  digitalWrite(RED_PIN, red);
}

void beep(byte times) {
  for (byte i = 0; i < times; i++) {
    tone(BUZZER_PIN, 3500); delay(200);
    noTone(BUZZER_PIN);     delay(100);
  }
}

// Limit switch is active LOW, with simple debounce
bool isPressed(byte pin) {
  if (digitalRead(pin) != LOW) return false;
  delay(5);
  return digitalRead(pin) == LOW;
}

void stopMotor() {
  analogWrite(ENA_PIN, 0);
  digitalWrite(IN1_PIN, LOW);
  digitalWrite(IN2_PIN, LOW);
}

void drive(bool forward) {
  stopMotor(); delay(100);
  digitalWrite(IN1_PIN, !forward);
  digitalWrite(IN2_PIN, forward);
  delay(100);
  analogWrite(ENA_PIN, SPEED);
}

void startHoming() {
  state = HOMING;
  setLeds(false, false);
  showStatus("HOMING...", "GOING TO START");
  drive(false);
  startedAt = millis();
}

void startForward() {
  state = FORWARD;
  setLeds(false, false);
  char msg[17];
  snprintf(msg, sizeof(msg), "CYCLE %d/%d - FWD", currentCycle, TOTAL_CYCLES);
  showStatus(msg, "MOVING...");
  drive(true);
  startedAt = millis();
}

void startPause() {
  stopMotor();
  state = PAUSING;
  startedAt = millis();
  showStatus("PAUSE", "REVERSING SOON");
}

void startReverse() {
  state = REVERSING;
  char msg[17];
  snprintf(msg, sizeof(msg), "CYCLE %d/%d - REV", currentCycle, TOTAL_CYCLES);
  showStatus(msg, "MOVING...");
  drive(false);
  startedAt = millis();
}

void finishCycle() {
  stopMotor();
  state = COMPLETE;
  setLeds(true, false);
  beep(1);
  showStatus("ALL CYCLES DONE", "TURN SWITCH OFF");
}

void fault(const char* reason) {
  stopMotor();
  state = FAULT;
  setLeds(false, true);
  showStatus("TIMEOUT ERROR", reason);
  beep(3);
}

void setup() {
  pinMode(RUN_PIN, INPUT_PULLUP);
  pinMode(HOME_LIMIT_PIN, INPUT_PULLUP);
  pinMode(END_LIMIT_PIN, INPUT_PULLUP);
  pinMode(ENA_PIN, OUTPUT); pinMode(IN1_PIN, OUTPUT); pinMode(IN2_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(GREEN_PIN, OUTPUT); pinMode(RED_PIN, OUTPUT);
  setLeds(false, false);
  stopMotor();
  lcd.init();
  lcd.backlight();
  previousRunOn = (digitalRead(RUN_PIN) == LOW);
  if (previousRunOn) showStatus("TURN SWITCH OFF", "THEN TURN ON");
  else               showStatus("WHITEBOARD CLEAN", "TURN SWITCH ON");
}

void loop() {
  bool runOn = (digitalRead(RUN_PIN) == LOW);

  // Switch OFF: manual stop / reset
  if (!runOn) {
    if (state == HOMING || state == FORWARD ||
        state == PAUSING || state == REVERSING) {
      stopMotor();
      state = WAITING;
      currentCycle = 0;
      setLeds(false, true);
      showStatus("STOPPED", "TURN SWITCH ON");
      beep(1);
    } else if (state == COMPLETE || state == FAULT) {
      stopMotor();
      state = WAITING;
      currentCycle = 0;
      setLeds(false, false);
      noTone(BUZZER_PIN);
      showStatus("WHITEBOARD CLEAN", "TURN SWITCH ON");
    }
    previousRunOn = false;
    return;
  }

  // Switch ON: start a run
  if (!previousRunOn) {
    previousRunOn = true;
    if (state == WAITING) {
      currentCycle = 1;
      if (isPressed(HOME_LIMIT_PIN)) startForward();
      else startHoming();
    }
  }

  unsigned long elapsed = millis() - startedAt;

  if (state == HOMING) {
    if (isPressed(HOME_LIMIT_PIN)) { stopMotor(); delay(300); startForward(); }
    else if (elapsed >= MAX_MOVE_TIME_MS) fault("HOMING FAILED");
  }
  else if (state == FORWARD) {
    if (isPressed(END_LIMIT_PIN)) startPause();
    else if (elapsed >= MAX_MOVE_TIME_MS) fault("END NOT REACHED");
  }
  else if (state == PAUSING) {
    if (elapsed >= PAUSE_TIME_MS) startReverse();
  }
  else if (state == REVERSING) {
    if (isPressed(HOME_LIMIT_PIN)) {
      stopMotor();
      if (currentCycle < TOTAL_CYCLES) {
        currentCycle++;
        delay(300);
        startForward();
      } else {
        finishCycle();
      }
    }
    else if (elapsed >= MAX_MOVE_TIME_MS) fault("HOME NOT REACHED");
  }
}