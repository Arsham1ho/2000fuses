# 2000fuses: Wi-Fi controlled robot car

A small two-motor car that you drive with a joystick or from a web page over Wi-Fi. Built by the 2000fuses team for the Embedded Projects 1 course at Tampere University of Applied Sciences (TAMK), autumn 2026.

## What it does

- **Two modes.** Press the joystick button to switch between joystick and web control.
- **Drives a set distance.** Wheel encoders count pulses through interrupts (13.3 pulses per cm, measured on the car) and keep the two wheels in step.
- **Turns to a heading.** A compass gives the direction. The car slows down for the last 20 degrees so that it doesn't turn too far.
- **Finds north, east, south or west** from a button on the web page.
- **Shows its state** on a 20x4 LCD: mode, heading, distance per wheel, last command and errors.

## How it works

The car runs two separate programs that talk over a serial link (UART, 9600 baud).

```
Browser --Wi-Fi/HTTP--> ESP8266 --UART--> Arduino Mega --> motors, LCD
                                               ^
                                    encoders, compass, joystick
```

| Part | Code | Job |
|---|---|---|
| ESP8266 | `final/esp` | Serves the web page and turns button presses into commands |
| Arduino Mega 2560 | `final/mega` | Reads the sensors, drives the motors and updates the LCD |

Commands are single text lines:

| Command | Meaning |
|---|---|
| `Move:50` | Drive 50 cm forwards (negative is backwards) |
| `Turn:90` | Turn 90 degrees from the current heading |
| `find:North` | Turn to a compass direction |
| `Speed:60` | Set the speed, 20 to 100 percent |
| `Ping` | Heartbeat, sent every second by the web page |

## Error handling

- In web mode, if no command or ping arrives for 3 seconds, the Mega stops the motors and shows `ERR no heartbeat`.
- A move stops after 10 seconds at most, and each turn step after 8 seconds.
- If the compass doesn't answer, the car doesn't turn and the LCD shows `compass ?`.
- Speed values outside 20 to 100 are rejected on the web page, the ESP8266 and the Mega.

**Known limit:** the heartbeat is checked between commands, not during a move or a turn, so only the time limits apply while one is running.

## Hardware

Arduino Mega 2560, ESP8266 (NodeMCU v2), two DC motors with a driver, two wheel encoders, an I2C compass (address `0x60`), an analog joystick with a button, and a 20x4 character LCD. The pin numbers are at the top of `final/mega/mega.ino`.

## Running it

1. Open `final/mega/mega.ino` in the Arduino IDE and upload it to the Mega.
2. Copy `final/esp/secrets.example.h` to `final/esp/secrets.h` and fill in your Wi-Fi name and password. Git ignores this file.
3. Unplug the wire from Mega TX to ESP RX, connect the ESP8266 by USB and close the Serial Monitor.
4. On a Mac with the Arduino IDE and the ESP8266 board package installed, run `final/esp/upload-esp.sh`. It uploads the program and the web page.
5. Open the Serial Monitor at 9600 baud, read the IP address and open it in a browser on the same network.
6. Reconnect the wire and press the joystick button to switch to web mode.

## Folders

- `final/`: the finished car
- `Week*/` and `lab-*/`: weekly exercises that led to it
