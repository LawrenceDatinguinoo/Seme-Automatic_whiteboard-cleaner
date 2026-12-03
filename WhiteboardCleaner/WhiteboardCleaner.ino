/*
  ==============================================
       semi-AUTOMATIC WHITEBOARD CLEANER
  ==============================================

  MECHANISM:
    RACK AND PINION
    SINGLE TT GEAR MOTOR
    L298N MOTOR DRIVER - CHANNEL A

  WHITEBOARD SIZE: 15 cm x 20 cm
  POWER SUPPLY: 12V

  LIMIT SWITCHES (COM to GND, NO to pin, INPUT_PULLUP):
    HOME switch  -> D3  (pressed when frame is parked at start)
    END switch   -> D4  (pressed at end of travel)

  MOVEMENT PER CYCLE:
    1. HOMING   : if not at home, reverse until HOME switch is pressed
    2. FORWARD  : until END switch is pressed
    3. PAUSE    : 0.3 seconds (just to let the motor settle)
    4. REVERSE  : until HOME switch is pressed

  SAFETY:
    If a switch is not reached within MAX_MOVE_TIME_MS,
    the motor stops and the LCD shows an error.

  Set USE_LIMIT_SWITCHES to false to go back to
  the old time-based movement (8 s forward, 8 s reverse).
*/

#include <Wire.h>
#include <LiquidCrystal_I2C.h>

LiquidCrystal_I2C lcd(0x27, 16, 2);

// ==============================================
// PINS
// ==============================================

const byte RUN_PIN        = 2;   // rocker switch
const byte HOME_LIMIT_PIN = 3;   // limit switch A (home)
const byte END_LIMIT_PIN  = 4;   // limit switch B (end of travel)

const byte ENA_PIN = 5;
const byte IN1_PIN = 7;
const byte IN2_PIN = 8;

const byte BUZZER_PIN = 9;
const byte GREEN_PIN  = 10;
const byte RED_PIN    = 11;

// ==============================================
// SETTINGS
// ==============================================

const byte FORWARD_SPEED = 90;
const byte REVERSE_SPEED = 90;

const bool USE_LIMIT_SWITCHES = true;

const unsigned long MOVE_TIME_MS     = 8000UL;   // used only when USE_LIMIT_SWITCHES = false
const unsigned long MAX_MOVE_TIME_MS = 12000UL;  // safety timeout when using switches
const unsigned long PAUSE_TIME_MS    = 300UL;    // maikling hinto lang bago bumalik

const byte TOTAL_CYCLES = 1;

// ==============================================
// STATES
// ==============================================

enum State {
  WAITING,
  HOMING,
  GOING_FORWARD,
  PAUSING,
  REVERSING,
  COMPLETE,
  FAULT
};

State state = WAITING;

unsigned long movementStartedAt = 0;
unsigned long pauseStartedAt = 0;

bool previousRunOn = false;
int lastCountdown = -1;
byte currentCycle = 0;

// ==============================================
// LCD
// ==============================================

void showStatus(const char* line1, const char* line2) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(line1);
  lcd.setCursor(0, 1);
  lcd.print(line2);

  Serial.print(line1);
  Serial.print(" | ");
  Serial.println(line2);
}

void updateCountdown(unsigned long elapsed) {
  unsigned long remaining = (elapsed >= MOVE_TIME_MS) ? 0 : (MOVE_TIME_MS - elapsed);
  int secondsLeft = (remaining + 999UL) / 1000UL;

  if (secondsLeft != lastCountdown) {
    lcd.setCursor(0, 1);
    lcd.print("TIME LEFT: ");
    lcd.print(secondsLeft);
    lcd.print("s   ");
    lastCountdown = secondsLeft;
  }
}

// ==============================================
// LEDS AND BUZZER
// ==============================================

void setLeds(bool green, bool red) {
  digitalWrite(GREEN_PIN, green ? HIGH : LOW);
  digitalWrite(RED_PIN, red ? HIGH : LOW);
}

void beep(byte times) {
  for (byte i = 0; i < times; i++) {
    tone(BUZZER_PIN, 3500);
    delay(200);
    noTone(BUZZER_PIN);
    delay(100);
  }
}

// ==============================================
// LIMIT SWITCH (LOW = pressed), with simple debounce
// ==============================================

bool isPressed(byte pin) {
  if (digitalRead(pin) != LOW) return false;
  delay(5);
  return digitalRead(pin) == LOW;
}

// ==============================================
// MOTOR
// ==============================================

void stopMotor() {
  analogWrite(ENA_PIN, 0);
  digitalWrite(IN1_PIN, LOW);
  digitalWrite(IN2_PIN, LOW);
}

void driveForward() {
  stopMotor();
  delay(100);
  digitalWrite(IN1_PIN, HIGH);
  digitalWrite(IN2_PIN, LOW);
  delay(100);
  analogWrite(ENA_PIN, FORWARD_SPEED);

  Serial.print("FORWARD PWM: ");
  Serial.println(FORWARD_SPEED);
}

void driveReverse() {
  stopMotor();
  delay(100);
  digitalWrite(IN1_PIN, LOW);
  digitalWrite(IN2_PIN, HIGH);
  delay(100);
  analogWrite(ENA_PIN, REVERSE_SPEED);

  Serial.print("REVERSE PWM: ");
  Serial.println(REVERSE_SPEED);
}

// ==============================================
// STATE STARTERS
// ==============================================

void startHoming() {
  state = HOMING;
  setLeds(false, false);
  showStatus("HOMING...", "GOING TO START");
  driveReverse();
  movementStartedAt = millis();
}

void startForward() {
  setLeds(false, false);
  state = GOING_FORWARD;
  lastCountdown = -1;

  char message[17];
  snprintf(message, sizeof(message), "CYCLE %d/%d - FWD", currentCycle, TOTAL_CYCLES);

  showStatus(message, USE_LIMIT_SWITCHES ? "MOVING..." : "TIME LEFT: 8s");

  driveForward();
  movementStartedAt = millis();

  if (!USE_LIMIT_SWITCHES) updateCountdown(0);
}

void startPause() {
  stopMotor();
  state = PAUSING;
  pauseStartedAt = millis();
  showStatus("PAUSE", "REVERSING SOON");
}

void startReverse() {
  state = REVERSING;
  lastCountdown = -1;

  char message[17];
  snprintf(message, sizeof(message), "CYCLE %d/%d - REV", currentCycle, TOTAL_CYCLES);

  showStatus(message, USE_LIMIT_SWITCHES ? "MOVING..." : "TIME LEFT: 8s");

  driveReverse();
  movementStartedAt = millis();

  if (!USE_LIMIT_SWITCHES) updateCountdown(0);
}

void beginRun() {
  if (USE_LIMIT_SWITCHES && !isPressed(HOME_LIMIT_PIN)) {
    startHoming();
  } else {
    startForward();
  }
}

void finishCycle() {
  stopMotor();
  state = COMPLETE;
  setLeds(true, false);
  beep(1);

  showStatus("ALL CYCLES DONE", "TURN SWITCH OFF");

  Serial.println("==========================");
  Serial.println("CLEANSWEEP+ COMPLETED");
  Serial.println("==========================");
}

void fault(const char* reason) {
  stopMotor();
  state = FAULT;
  setLeds(false, true);
  showStatus("TIMEOUT ERROR", reason);
  beep(3);

  Serial.print("FAULT: ");
  Serial.println(reason);
}

// ==============================================
// SETUP
// ==============================================

void setup() {
  Serial.begin(9600);

  pinMode(RUN_PIN, INPUT_PULLUP);
  pinMode(HOME_LIMIT_PIN, INPUT_PULLUP);
  pinMode(END_LIMIT_PIN, INPUT_PULLUP);

  pinMode(ENA_PIN, OUTPUT);
  pinMode(IN1_PIN, OUTPUT);
  pinMode(IN2_PIN, OUTPUT);

  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(GREEN_PIN, OUTPUT);
  pinMode(RED_PIN, OUTPUT);

  digitalWrite(BUZZER_PIN, LOW);
  setLeds(false, false);
  stopMotor();

  lcd.init();
  lcd.backlight();

  previousRunOn = (digitalRead(RUN_PIN) == LOW);

  if (previousRunOn) {
    showStatus("TURN SWITCH OFF", "THEN TURN ON");
  } else {
    showStatus("WHITEBOARD CLEAN", "TURN SWITCH ON");
  }

  Serial.println("CLEANSWEEP+ READY");
}

// ==============================================
// MAIN LOOP
// ==============================================

void loop() {
  bool runOn = (digitalRead(RUN_PIN) == LOW);

  // ----------------------------------------------
  // SWITCH OFF: manual stop and reset
  // ----------------------------------------------
  if (!runOn) {

    if (state == HOMING || state == GOING_FORWARD ||
        state == PAUSING || state == REVERSING) {

      stopMotor();
      state = WAITING;
      currentCycle = 0;
      setLeds(false, true);
      showStatus("STOPPED", "TURN SWITCH ON");
      beep(1);
      Serial.println("MANUAL STOP");
    }

    if (state == COMPLETE || state == FAULT) {
      stopMotor();
      state = WAITING;
      currentCycle = 0;
      setLeds(false, false);
      noTone(BUZZER_PIN);
      digitalWrite(BUZZER_PIN, LOW);
      showStatus("WHITEBOARD CLEAN", "TURN SWITCH ON");
    }

    previousRunOn = false;
    return;
  }

  // ----------------------------------------------
  // SWITCH ON: start
  // ----------------------------------------------
  if (!previousRunOn) {
    previousRunOn = true;

    if (state == WAITING) {
      currentCycle = 1;
      Serial.println("START CLEANING");
      beginRun();
    }
  }

  // ----------------------------------------------
  // HOMING
  // ----------------------------------------------
  if (state == HOMING) {

    unsigned long elapsed = millis() - movementStartedAt;

    if (isPressed(HOME_LIMIT_PIN)) {
      stopMotor();
      Serial.println("HOME REACHED");
      delay(300);
      startForward();
    }
    else if (elapsed >= MAX_MOVE_TIME_MS) {
      fault("HOMING FAILED");
    }
  }

  // ----------------------------------------------
  // FORWARD
  // ----------------------------------------------
  else if (state == GOING_FORWARD) {

    unsigned long elapsed = millis() - movementStartedAt;

    if (USE_LIMIT_SWITCHES) {

      if (isPressed(END_LIMIT_PIN)) {
        Serial.println("END SWITCH HIT");
        startPause();
      }
      else if (elapsed >= MAX_MOVE_TIME_MS) {
        fault("END NOT REACHED");
      }

    } else {

      updateCountdown(elapsed);

      if (elapsed >= MOVE_TIME_MS) {
        Serial.println("FORWARD COMPLETE");
        startPause();
      }
    }
  }

  // ----------------------------------------------
  // PAUSE BEFORE REVERSE (non-blocking)
  // ----------------------------------------------
  else if (state == PAUSING) {

    if (millis() - pauseStartedAt >= PAUSE_TIME_MS) {
      startReverse();
    }
  }

  // ----------------------------------------------
  // REVERSE
  // ----------------------------------------------
  else if (state == REVERSING) {

    unsigned long elapsed = millis() - movementStartedAt;
    bool done = false;

    if (USE_LIMIT_SWITCHES) {

      if (isPressed(HOME_LIMIT_PIN)) {
        done = true;
      }
      else if (elapsed >= MAX_MOVE_TIME_MS) {
        fault("HOME NOT REACHED");
        return;
      }

    } else {

      updateCountdown(elapsed);

      if (elapsed >= MOVE_TIME_MS) {
        done = true;
      }
    }

    if (done) {
      stopMotor();
      Serial.println("REVERSE COMPLETE");

      if (currentCycle < TOTAL_CYCLES) {
        currentCycle++;
        startForward();
      } else {
        finishCycle();
      }
    }
  }
}