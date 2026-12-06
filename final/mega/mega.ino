#include <Wire.h>
#include <LiquidCrystal.h>

const int rs = 37, en = 36, d4 = 35, d5 = 34, d6 = 33, d7 = 32;
LiquidCrystal lcd(rs, en, d4, d5, d6, d7);

const int joyX = A9;
const int joyY = A8;
const int joyButton = 19;
const int encL = 2;
const int encR = 3;

#define CMPS_ADDRESS 0x60
#define MOTOR_FORWARD 0
#define MOTOR_RETURN 1
#define MOTOR_L_DIR 7
#define MOTOR_R_DIR 8
#define MOTOR_L_PWM 9
#define MOTOR_R_PWM 10

const float PULSES_PER_CM = 13.3;
const int TURN_PWM = 80;
const int TOLERANCE = 4;
const int COMPASS_MOUNT_OFFSET = 0; // compass is mounted backwards on the car; set 0 if it reads right
// Fine-tune: point the car at real north, read the LCD heading (e.g. 350), set this to 360 - that (e.g. 10).
const int COMPASS_TRIM = 0;
const int TURN_SLOW_PWM = 55;          // speed for the last 20 degrees, so the car doesn't coast past
const int DEADZONE = 40;
const int MIN_SPEED = 20;
const int MAX_SPEED = 100;
const unsigned long HEARTBEAT_TIMEOUT = 3000; // ERROR handling

enum Mode { JOYSTICK, ESP };
Mode mode = JOYSTICK;

volatile long pulsesL = 0;
volatile long pulsesR = 0;
volatile bool buttonPressed = false;
unsigned long lastButton = 0;

int heading = 0;
bool compassOk = false;

int speedPercent = 50;
int joyXValue = 512;
int joyYValue = 512;
String lastCmd = "-";
String errorMsg = "";
unsigned long lastPing = 0; // ERROR handling
unsigned long lastLcd = 0;

// Encoder interrupts count wheel pulses; the button interrupt marks a mode-switch request.
void isrL() { pulsesL++; }
void isrR() { pulsesR++; }
void onButton() { buttonPressed = true; }

// Encoder interrupts count wheel pulses; the button interrupt marks a mode-switch request.
void setup() {
  Serial.begin(9600);
  Serial.setTimeout(50);
  Wire.begin();
  lcd.begin(20, 4);

  pinMode(MOTOR_L_DIR, OUTPUT);
  pinMode(MOTOR_R_DIR, OUTPUT);
  pinMode(MOTOR_L_PWM, OUTPUT);
  pinMode(MOTOR_R_PWM, OUTPUT);
  pinMode(joyButton, INPUT_PULLUP);
  pinMode(encL, INPUT_PULLUP);
  pinMode(encR, INPUT_PULLUP);

  attachInterrupt(digitalPinToInterrupt(encL), isrL, RISING);
  attachInterrupt(digitalPinToInterrupt(encR), isrR, RISING);
  attachInterrupt(digitalPinToInterrupt(joyButton), onButton, FALLING);

  compassOk = readRawCompass() >= 0;
  lastPing = millis(); // ERROR handling
}
// Dispatch joystick or ESP control and update the LCD display.
void loop() {
  checkButton();
  readSerial();

  if (mode == JOYSTICK) {
    driveWithJoystick();
  } else {
    checkHeartbeat(); // ERROR handling
  }

  updateLcd(false);
}
// Switch between joystick and ESP control when the button is pressed.
void checkButton() {
  if (!buttonPressed) return;
  buttonPressed = false;
  if (millis() - lastButton < 300) return;
  lastButton = millis();

  stopMotors();
  mode = (mode == JOYSTICK) ? ESP : JOYSTICK;
  errorMsg = "";
  lastPing = millis();  // ERROR handling
  lcd.clear();
  updateLcd(true);
}
// Read one compass byte over I2C and convert it to a 0–359 degree heading.
int readRawCompass() {
  Wire.beginTransmission(CMPS_ADDRESS);
  Wire.write(byte(0x01));
  if (Wire.endTransmission() != 0) return -1;
  Wire.requestFrom(CMPS_ADDRESS, 1);
  if (Wire.available() < 1) return -1;
  return map(Wire.read(), 0, 255, 0, 359);
}
// Update the current compass heading and sensor availability status.
void readCompass() {
  int raw = readRawCompass();
  compassOk = raw >= 0;
  if (compassOk) heading = fixHeading(raw + COMPASS_MOUNT_OFFSET + COMPASS_TRIM);
}
// Normalize a heading to the 0–359 degree range.
int fixHeading(int h) {
  h = h % 360;
  if (h < 0) h += 360;
  return h;
}

// Convert a degree heading to a short compass direction label.
const char* directionName(int h) {
  const char* names[] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
  return names[((h + 22) % 360) / 45];
}

// Set each motor direction and PWM value, with values constrained to the safe range.
void setMotors(int left, int right) {
  left = constrain(left, -255, 255);
  right = constrain(right, -255, 255);

  digitalWrite(MOTOR_L_DIR, left >= 0 ? MOTOR_RETURN : MOTOR_FORWARD);
  digitalWrite(MOTOR_R_DIR, right >= 0 ? MOTOR_FORWARD : MOTOR_RETURN);
  analogWrite(MOTOR_L_PWM, abs(left));
  analogWrite(MOTOR_R_PWM, abs(right));
}
// Stop both motors by setting their PWM outputs to zero.
void stopMotors() {
  analogWrite(MOTOR_L_PWM, 0);
  analogWrite(MOTOR_R_PWM, 0);
}
// Convert joystick X/Y positions into differential motor control.
void driveWithJoystick() {
  joyXValue = analogRead(joyX);
  joyYValue = analogRead(joyY);

  int forward = 512 - joyYValue;
  int turn = joyXValue - 512;
  if (abs(forward) < DEADZONE) forward = 0;
  if (abs(turn) < DEADZONE) turn = 0;

  forward = map(forward, -512, 512, -255, 255);
  turn = map(turn, -512, 512, -255, 255);

  setMotors(forward + turn, forward - turn);
}
// Convert the configured speed percentage to an analog PWM value.
int speedToPwm() {
  return map(speedPercent, 0, 100, 0, 255);
}
// Drive forward or backward for a specified distance using encoder feedback.
void drive(int cm) {
  long target = (long)(abs(cm) * PULSES_PER_CM);
  int dir = cm >= 0 ? 1 : -1;
  int pwm = speedToPwm();

  noInterrupts();
  long startL = pulsesL;
  long startR = pulsesR;
  interrupts();

  unsigned long start = millis();
  while (millis() - start < 10000) {
    noInterrupts();
    long l = pulsesL - startL;
    long r = pulsesR - startR;
    interrupts();

    if ((l + r) / 2 >= target) break;

    int diff = constrain((l - r) * 2, -30, 30);
    int leftPwm = constrain(pwm - diff, 0, 255);
    int rightPwm = constrain(pwm + diff, 0, 255);
    setMotors(dir * leftPwm, dir * rightPwm);
    updateLcd(false);
  }

  stopMotors();
  delay(200);
}
// Calculate the shortest signed heading error toward a target heading.
int headingError(int target) {
  return ((target - heading + 540) % 360) - 180;
}

// Rotate until the car reaches the target compass heading or times out.
void turnToHeading(int target) {
  readCompass();
  unsigned long start = millis();

  while (compassOk && abs(headingError(target)) > TOLERANCE) {
    if (millis() - start > 8000) break;

    // error > 0 means target is clockwise, so spin right (left wheel back, right wheel forward on this car)
    int err = headingError(target);
    int pwm = abs(err) > 20 ? TURN_PWM : TURN_SLOW_PWM;
    if (err > 0) {
      setMotors(-pwm, pwm);
    } else {
      setMotors(pwm, -pwm);
    }
    readCompass();
    updateLcd(false);
  }

  stopMotors();
  delay(200);
}
// Turn by a relative number of degrees in 90-degree or smaller steps.
void turn(int degrees) {
  readCompass();
  if (!compassOk) return;

  int target = heading;
  int left = degrees;

  while (left != 0) {
    int step = constrain(left, -90, 90);
    target = fixHeading(target + step);
    turnToHeading(target);
    left -= step;
  }
}
// Turn toward the magnetic heading associated with a named cardinal direction.
void findDirection(String dir) {
  dir.toLowerCase();
  if (dir == "north") turnToHeading(0);
  else if (dir == "east") turnToHeading(90);
  else if (dir == "south") turnToHeading(180);
  else if (dir == "west") turnToHeading(270);
}
// Parse ESP serial commands and dispatch movement, turn, find, or speed actions.
void readSerial() {
  if (Serial.available() == 0) return;

  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  int colon = cmd.indexOf(':');

  if (cmd == "Ping") { // ERROR handling
    lastPing = millis();  // ERROR handling
    return; // ERROR handling
  } // ERROR handling

  if (colon < 0 || mode != ESP) return;

  String name = cmd.substring(0, colon);
  String value = cmd.substring(colon + 1);
  lastCmd = cmd;
  updateLcd(true);

  if (name == "Move") {
    drive(value.toInt());
  } else if (name == "Turn") {
    turn(value.toInt());
  } else if (name == "find") {
    findDirection(value);
  } else if (name == "Speed") {
    int s = value.toInt();
    if (s >= MIN_SPEED && s <= MAX_SPEED) speedPercent = s;
  }

  lastPing = millis(); // ERROR handling
}
// Stop motors and report an error if ESP heartbeat messages stop arriving.
void checkHeartbeat() {
  if (millis() - lastPing > HEARTBEAT_TIMEOUT) { // ERROR handling
    stopMotors(); // ERROR handling
    errorMsg = "ERR no heartbeat"; // ERROR handling
  } else { // ERROR handling
    errorMsg = ""; // ERROR handling
  } // ERROR handling
}
// Pad, trim, and print text on one LCD row.
void printLine(int row, String text) {
  while (text.length() < 20) text += " ";
  lcd.setCursor(0, row);
  lcd.print(text.substring(0, 20));
}
// Refresh compass, encoder, mode, and status information on the LCD.
void updateLcd(bool force) {
  if (!force && millis() - lastLcd < 250) return;
  lastLcd = millis();

  readCompass();

  noInterrupts();
  long l = pulsesL;
  long r = pulsesR;
  interrupts();

  String top = mode == ESP ? "ESP " : "JOY ";
  if (compassOk) top += String(heading) + " " + directionName(heading);
  else top += "compass ?";
  printLine(0, top);

  printLine(1, "L " + String(l) + "p " + String(l / PULSES_PER_CM, 1) + "cm");
  printLine(2, "R " + String(r) + "p " + String(r / PULSES_PER_CM, 1) + "cm");

  if (mode == JOYSTICK) {
    printLine(3, "X " + String(joyXValue) + " Y " + String(joyYValue));
  } else if (errorMsg.length() > 0) {
    printLine(3, errorMsg);  // ERROR handling
  } else {
    printLine(3, lastCmd + " " + String(speedPercent) + "%");
  }
}
