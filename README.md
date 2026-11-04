# ESP32 4WD Smart Car

Firmware for a Freenove 4WD car built around an ESP32. The program scans for
nearby obstacles with an ultrasonic sensor, drives the motors to avoid them,
and runs a rainbow animation on a WS2812 LED strip.

## Features

- Reads left, center, and right distances using a servo-mounted ultrasonic
  sensor.
- Drives or turns the four motors based on the measured distances.
- Animates a 12-pixel WS2812 LED strip in a separate FreeRTOS task.
- Initializes the buzzer and plays an alert during startup.
- Prints sensor readings and diagnostics to the serial monitor.

## Hardware

| Component | Connection / configuration |
| --- | --- |
| Board | ESP32, PlatformIO environment `upesy_wrover` |
| Motor and servo controller | PCA9685 at I2C address `0x5F` |
| PCA9685 I2C | SDA GPIO 13, SCL GPIO 14 |
| Ultrasonic sensor | Trigger GPIO 12, echo GPIO 15 |
| WS2812 LED strip | 12 LEDs on GPIO 32 |
| Buzzer | GPIO 2 |
| Serial monitor | 115200 baud |

Servo channels, motor channels, and motor direction settings are defined in
[`src/Freenove_4WD_Car_For_ESP32.cpp`](src/Freenove_4WD_Car_For_ESP32.cpp) and
[`src/Freenove_4WD_Car_For_ESP32.h`](src/Freenove_4WD_Car_For_ESP32.h).

## Build and upload

1. Install [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html)
   or the PlatformIO IDE extension for VS Code.
2. Connect the ESP32 and make sure the required board and libraries can be
   installed by PlatformIO.
3. From the project directory, build the firmware:

   ```sh
   pio run -e upesy_wrover
   ```

4. Upload it to the connected board:

   ```sh
   pio run -e upesy_wrover -t upload
   ```

5. Open the serial monitor:

   ```sh
   pio device monitor -e upesy_wrover
   ```

The configured environment and dependency are listed in
[`platformio.ini`](platformio.ini).

## Runtime behavior

At startup, the firmware starts the LED animation when the strip initializes,
sets up the ultrasonic sensor and PCA9685, sounds the buzzer, and performs a
servo scan. In the main loop, it measures distances and selects forward,
reverse, or turning motor commands according to the obstacle thresholds.

The default obstacle thresholds and left/center/right array indexes are
defined in [`src/Freenove_4WD_Car_For_ESP32.h`](src/Freenove_4WD_Car_For_ESP32.h).
The motor drive and turn speeds are configured by `DRIVE_SPEED` and
`TURN_SPEED` in [`src/main.cpp`](src/main.cpp).

## Project layout

- `src/main.cpp` — application setup, obstacle-avoidance loop, distance
  measurements, and LED task.
- `src/Freenove_4WD_Car_For_ESP32.cpp` — PCA9685, motor, servo, buzzer, and
  ultrasonic driver functions.
- `src/Freenove_4WD_Car_For_ESP32.h` — driver declarations and shared
  configuration.
- `platformio.ini` — PlatformIO board, framework, monitor, and dependency
  configuration.
