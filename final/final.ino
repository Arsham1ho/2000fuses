#include <ESP8266WiFi.h>        // Library for Wi-Fi functionality
#include <ESP8266WebServer.h>   // Library to create and manage a web server
#include <FS.h>                 // Library for working with file systems (SPIFFS)
#include <Wire.h>
#include <LiquidCrystal.h>

const char* ssid = "Titenet-IoT";         // Wi-Fi network name (SSID)
const char* password = "7kDtaphg";  // Wi-Fi network password

ESP8266WebServer server(80);    // Create an instance of the WebServer on port 80 (default HTTP port)


// PIN definitions
const int rs = 37, en = 36, d4 = 35, d5 = 34, d6 = 33, d7 = 32;
LiquidCrystal lcd(rs, en, d4, d5, d6, d7);
const int js_x = A8, js_y = A9; // JOYSTICK PIN DEFINITIONS ARE FUCKED WHEN USING ESP, DON'T KNOW HOW TO FIX
int buttonPin = 19;
int buttonState = 1;
const int SDA_pin = 20; // serial data
const int SCL_pin = 21; // serial clock
int incomingByte;
int incomingByte2;
const int encL_pin = 2;
const int encR_pin = 3;

// Definitions
#define CMPS_address 0x60
#define Motor_forward 0
#define Motor_return 1
#define Motor_L_dir_pin 7
#define Motor_R_dir_pin 8
#define Motor_L_pwm_pin 9
#define Motor_R_pwm_pin 10


// Predefined global variables
volatile bool pushFlag = false;
volatile unsigned int modeLastStateChange = 0;
volatile long pulsesL = 0;
volatile long pulsesR = 0;
int reading = 0;
int initial_reading = 0;
int offset = 0;
bool compassOk = false;
const int TOLERANCE = 4;
const int PWM_25 = 64;
const int PWM_50 = 128;
const int PWM_75 = 191;
const float PULSES_PER_CM = 10.0;   // CALIBRATE THIS
const bool RUN_AT_START = true;

void isrL() {
  pulsesL++;
}
void isrR() {
  pulsesR++;
}

void onJoystickPush() {
  pushFlag = true;
}

// written like the example in the slides, functionality not tested yet
void compassCalibration() {
Wire.beginTransmission(CMPS_address);
  Wire.write(byte(0x01));
  Wire.endTransmission();

  Wire.requestFrom(CMPS_address, 1);

  compassOk = false;
  if (Wire.available() >= 1) {
    initial_reading = map(Wire.read(), 0, 255, 0, 359);
    compassOk = true;
  }
  offset = 0 - initial_reading;
}

void setup() {
  Serial.begin(9600);
  // Initialize the file system (SPIFFS) on the ESP8266
  if (!SPIFFS.begin()) {        // Initialize and check success on SPIFFS
    Serial.println("Error while mounting SPIFFS");
    return;
  }

  // Connect to the Wi-Fi network using the provided SSID and password
  Serial.print("\nConnecting to " + (String)ssid);
  WiFi.begin(ssid, password);               // Begin connecting to Wi-Fi
  while (WiFi.status() != WL_CONNECTED) {   // Wait in a loop until the connection is successful
    delay(500);
    Serial.print(".");
  } Serial.println("\nIP address: " + WiFi.localIP().toString()); // Print the IP address of the ESP8266 when connected


  // Set up the web pages (URLS) and files that the server will show/use when someone visits the site
  server.serveStatic("/", SPIFFS, "/index.html");             // Serves and shows the main webpage (HTML file) when someone visits the home page
  server.serveStatic("/style.css", SPIFFS, "/style.css");     // Serve the CSS file for styling
  server.serveStatic("/script.js", SPIFFS, "/script.js");     // Serve the JavaScript file
  server.serveStatic("/favicon.ico", SPIFFS, "/favicon.png"); // Serve a favicon (small icon) for the website


  // Define custom actions/function calls for specific URLs (ie when a button press from webpage requests a particular URL)
  server.on("/forwards5", []() { handleMove(5); });      // When requesting URL "/forwards5", call the handleMove function with parameter 5
  server.on("/forwards20", []() { handleMove(20); });    // [](){ handleMove(x); } is a lambda function that contains the code
  server.on("/backwards5", []() { handleMove(-5); });    // to be executed when the route is visited. These lambda functions call
  server.on("/backwards20", []() { handleMove(-20); });  // handleMove(x) as soon as it's triggered.
  server.on("/compass", handleCompass);                 // When requesting URL "/compass", call the handleCompass function

  //  If someone tries to access a URL that does not exist (e.g. due to a typo), call the handleNotFound function
  server.onNotFound(handleNotFound);


  // Start the web server
  server.begin();
  
  Wire.begin();

  pinMode(buttonPin, INPUT_PULLUP);
  pinMode(Motor_L_dir_pin, OUTPUT);
  pinMode(Motor_R_dir_pin, OUTPUT);
  pinMode(Motor_L_pwm_pin, OUTPUT);
  pinMode(Motor_R_pwm_pin, OUTPUT);
  pinMode(encL_pin, INPUT_PULLUP);
  pinMode(encR_pin, INPUT_PULLUP);

  attachInterrupt(digitalPinToInterrupt(encL_pin), isrL, RISING);
  attachInterrupt(digitalPinToInterrupt(encR_pin), isrR, RISING);

  lcd.begin(20, 4);
  
}
/* ------------------------------------ SERVER FUNCTIONS BEGIN ------------------------------------ */
// This function is called when a non-existing URL is accessed (404 error)
void handleNotFound() {
  server.send(404, "text/plain", "404: Not Found"); // Send a 404 response with a plain text message
}


// This function handles movement commands like "/forwards5" or "/backwards20"
void handleMove(int distance) {
  Serial.println("Move:" + String(distance));       // Print the movement distance to the serial monitor for Arduino Mega
  server.send(200);                                 // Send a 200 OK response to the client (browser)
}


// This function handles the compass command (like "/compass?value=30")
void handleCompass() {
  if (server.hasArg("value")) {                     // Check if there is a "value" argument in the request URL
    String valueString = server.arg("value");       // Get the "value" argument from the URL
    Serial.println("Turn:" + valueString);          // Print the compass value to the serial monitor
  }
  server.send(200);
}
/* ------------------------------------ SERVER FUNCTIONS END ------------------------------------ */

/* ------------------------------------ CAR FUNCTIONS BEGIN ------------------------------------ */

void moveWithJoystick() {
  // x negative = left
  // x positive = right
  // y negative = back
  // y positive = forward

 int x_value = analogRead(js_x);
 int y_value = analogRead(js_y);
 double x_relative_volts = ( ((double) x_value + 1) * 5.0 ) / 1023.0;
 double y_relative_volts = ( ((double) y_value - 8) * 5.0 ) / 1023.0;
 int x_relative_percentage = abs( (((x_relative_volts / 5) * 100) - 50) * 2 );
 int y_relative_percentage = abs( (((y_relative_volts / 5) * 100) - 50) * 2 );

 int x_rel_pwm = 255 / 100 * x_relative_percentage;
 int y_rel_pwm = 255 / 100 * y_relative_percentage;

 if (x_relative_percentage == 0 && y_relative_percentage == 0) {
  analogWrite(Motor_L_pwm_pin, 0);
  analogWrite(Motor_R_pwm_pin, 0);
 }

  if (x_value > 512) {
    digitalWrite(Motor_R_dir_pin, Motor_return);
    digitalWrite(Motor_L_dir_pin, Motor_return);
    analogWrite(Motor_R_pwm_pin, x_rel_pwm);
    analogWrite(Motor_L_pwm_pin, x_rel_pwm);
  }

  if (x_value < 512) {
    digitalWrite(Motor_R_dir_pin, Motor_forward);
    digitalWrite(Motor_L_dir_pin, Motor_forward);
    analogWrite(Motor_R_pwm_pin, x_rel_pwm);
    analogWrite(Motor_L_pwm_pin, x_rel_pwm);
  }

  if (y_value > 512) {
    digitalWrite(Motor_R_dir_pin, Motor_return);
    digitalWrite(Motor_L_dir_pin, Motor_forward);
    analogWrite(Motor_R_pwm_pin, y_rel_pwm);
    analogWrite(Motor_L_pwm_pin, y_rel_pwm);
  }

    if (y_value < 512) {
    digitalWrite(Motor_R_dir_pin, Motor_forward);
    digitalWrite(Motor_L_dir_pin, Motor_return);
    analogWrite(Motor_R_pwm_pin, y_rel_pwm);
    analogWrite(Motor_L_pwm_pin, y_rel_pwm);
  }
  
}

void printCompassHeading() {
  Wire.beginTransmission(CMPS_address);
  Wire.write(byte(0x01));
  Wire.endTransmission();

  Wire.requestFrom(CMPS_address, 1);

  compassOk = false;
  if (Wire.available() >= 1) {
    reading = map(Wire.read(), 0, 255, 0, 359);
    compassOk = true;
  }

  if (reading < 23) {
    lcd.setCursor(0, 1);
    lcd.print("Direction: ");
    lcd.print("N");

  } else if (reading >= 23 && reading < 68) {
    lcd.setCursor(0, 1);
    lcd.print("Direction: ");
    lcd.print("NE");

  } else if (reading >= 68 && reading < 113) {
    lcd.setCursor(0, 1);
    lcd.print("Direction: ");
    lcd.print("E");

  } else if (reading >= 113 && reading < 158) {
    lcd.setCursor(0, 1);
    lcd.print("Direction: ");
    lcd.print("SE");

  } else if (reading >= 158 && reading < 203) {
    lcd.setCursor(0, 1);
    lcd.print("Direction: ");
    lcd.print("S");

  } else if (reading >= 203 && reading < 248) {
    lcd.setCursor(0, 1);
    lcd.print("Direction: ");
    lcd.print("SW");

  } else if (reading >= 248 && reading < 293) {
    lcd.setCursor(0, 1);
    lcd.print("Direction: ");
    lcd.print("W");

  } else if (reading >= 293 && reading < 338) {
    lcd.setCursor(0, 1);
    lcd.print("Direction: ");
    lcd.print("NW");

  } else {
    lcd.setCursor(0, 1);
    lcd.print("Direction: ");
    lcd.print("N");
  }
  lcd.setCursor(0, 0);
  lcd.print("Reading: ");
  lcd.print(reading);
  lcd.print("   ");
}

void turnLeft() {
  // left motor still goes the opposite way
  digitalWrite(Motor_R_dir_pin, Motor_forward);
  digitalWrite(Motor_L_dir_pin, Motor_forward);
  analogWrite(Motor_R_pwm_pin, 80);
  analogWrite(Motor_L_pwm_pin, 80);
}

void turnRight() {
  digitalWrite(Motor_R_dir_pin, Motor_return);
  digitalWrite(Motor_L_dir_pin, Motor_return);
  analogWrite(Motor_R_pwm_pin, 80);
  analogWrite(Motor_L_pwm_pin, 80);
}

void stopMotors() {
  analogWrite(Motor_R_pwm_pin, 0);
  analogWrite(Motor_L_pwm_pin, 0);
}
int headingError(int heading) {
  return ( (heading - reading + 540) % 360 ) - 180;
}
void turnToHeading(unsigned int heading) {
  printCompassHeading();
  while (compassOk && abs(headingError((int)heading)) > TOLERANCE) {
    if (headingError(heading) > 0) {
      turnRight();
    } else {
      turnLeft();
    }
    printCompassHeading();
  }
  stopMotors();
  delay(300);
}

// keep heading between 0 and 359
int fixHeading(int h) {
  h = h % 360;
  if (h < 0) {
    h = h + 360;
  }
  return h;
}

// positive = right, negative = left
void turnDegrees(int deg) {
  printCompassHeading();
  if (!compassOk) {
    Serial.println("Compass not working");
    return;
  }

  int target = reading;
  int left = deg;

  // turn max 90 deg at a time so it goes the right way
  while (left != 0) {
    int step = left;
    if (step > 90) step = 90;
    if (step < -90) step = -90;

    target = fixHeading(target + step);
    turnToHeading(target);
    left = left - step;
  }
}

void driveCm(int cm, int pwm) {
  int target = (int) (abs(cm) * PULSES_PER_CM);

  noInterrupts();
  pulsesL = 0;
  pulsesR = 0;
  interrupts();

  if (cm > 0) {
    digitalWrite(Motor_R_dir_pin, Motor_forward);
    digitalWrite(Motor_L_dir_pin, Motor_return);
  } else if (cm < 0) {
    digitalWrite(Motor_R_dir_pin, Motor_return);
    digitalWrite(Motor_L_dir_pin, Motor_forward);
  }

  analogWrite(Motor_R_pwm_pin, pwm);
  analogWrite(Motor_L_pwm_pin, pwm);
  printCompassHeading();
  unsigned long startTime = millis();
  while (millis() - startTime < 10000) {
    noInterrupts();
    long l = pulsesL;
    long r = pulsesR;
    interrupts();

    if ((l + r) / 2 >= target) break;
  }

  stopMotors();
  delay(300);
}

void espHandler() {
  if (Serial.available() > 0) {
    String cmd_msg = Serial.readStringUntil('\n');
    Serial.println(cmd_msg);
    int pos_dist = cmd_msg.indexOf("Move");
    int pos_deg = cmd_msg.indexOf("Turn");
    int pos_north = cmd_msg.indexOf("Turn:0");

    if (pos_dist > -1) {
      lcd.setCursor(0, 3);
      lcd.print("Cmd: ");
      lcd.print(cmd_msg);
      pos_dist = cmd_msg.indexOf(":");

      if (pos_dist > -1) {
        int inputDist = cmd_msg.substring(pos_dist + 1).toInt();
        driveCm(inputDist, PWM_25);
        Serial.println("Please give command \"Move:\" or \"Turn:\"");
      }
    }

    if (pos_deg > -1) {
      lcd.setCursor(0, 3);
      lcd.print("Cmd: ");
      lcd.print(cmd_msg);
      pos_deg = cmd_msg.indexOf(":");

      if (pos_deg > -1) {
        int inputDeg = cmd_msg.substring(pos_deg + 1).toInt();
        if (pos_deg > -1) {
          int inputDeg = cmd_msg.substring(pos_deg + 1).toInt();
          turnDegrees(inputDeg);
          Serial.println("Please give command \"dist:\" or \"degree:\"");
        }
        if (pos_north > -1) {
          lcd.setCursor(0, 3);
          lcd.print("Cmd: ");
          lcd.print(cmd_msg);

          // workkk please
          turnToHeading(0);
          Serial.println("Facing North");
        }
      }
    }

    printCompassHeading();
    delay(500);
    lcd.clear();
  }
}

/* ------------------------------------ CAR FUNCTIONS END ------------------------------------ */

void loop() {
  // put your main code here, to run repeatedly:
  server.handleClient();  // Listen for incoming HTTP requests and respond to them
  espHandler();
}
