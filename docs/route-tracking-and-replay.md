c# Route Tracking and Replay

A practical approach is to record GPS waypoints while you drive manually, then
replay them with closed-loop navigation—not by repeating motor timings.

The project already lists TinyGPSPlus in
[`platformio.ini`](../platformio.ini), but [`main.cpp`](../src/main.cpp) does not
currently read GPS data. You’ll need a GPS module connected to an ESP32 UART and
code that feeds its NMEA data to TinyGPSPlus. During recording, make sure GPS
parsing continues even when the IR-mode branch returns early—ideally in its own
task.

## Recording

When a GPS fix is valid, save latitude, longitude, and sequence number,
optionally with timestamp and speed. Record at a time interval or after the car
moves a minimum distance, rather than saving every GPS update. Store the points
in a separate `route_points` table or a local file; the existing distance-reading
table stores sonar data, not routes.

## Replay

Load the points in order, navigate toward the next waypoint, and advance when
the car gets within a chosen radius. For a differential-drive car, steering
requires a heading estimate. A GPS receiver alone gives a useful course only
while moving and is typically too imprecise for tight turns. A compass/IMU and
wheel encoders improve replay substantially; GPS-only replay is best suited to
slow, open outdoor routes.

Keep IR override available as a manual takeover, and stop replay if GPS fix is
lost or an obstacle is detected. The current MySQL steering path can issue
direct motor writes during a pass already in progress, so synchronize any
future replay motor control with IR override before relying on an immediate
takeover. You’ll also need to identify the GPS module and its wiring before
choosing UART pins or implementing the GPS task.

## Hardware Connections

### Compass/IMU

Connect the module to the car's existing I²C bus:

| IMU pin | ESP32 connection |
| --- | --- |
| SDA | GPIO 13 |
| SCL | GPIO 14 |
| VCC | 3.3 V, unless the module explicitly supports another supply voltage |
| GND | Common ground |

The PCA9685 and PCF8574 already use this bus. Connect the IMU's SDA and SCL in
parallel, and check that its I²C address does not conflict with another device.

### Wheel Encoders

Connect each encoder's A/B signal outputs to two unused ESP32 GPIO inputs.
One encoder per side is a useful starting point; encoders on all four wheels
can provide more detailed motion estimates. Configure the inputs for interrupts
or use the ESP32 pulse counter (PCNT) peripheral.

Connect encoder and ESP32 grounds together. Verify the encoder output voltage
before connecting it: ESP32 GPIO inputs are not 5 V tolerant, so use a level
shifter if the encoder outputs 5 V. Choose GPIOs only after checking the car's
existing pin assignments. Avoid pins already in use, boot-sensitive pins, and
GPIO 9–11, which are generally connected to flash on ESP32 modules.

### GPS Receiver

Connect GPS TX to an available ESP32 UART RX pin and GPS RX to UART TX. Also
connect GND and provide the voltage specified by the GPS module. Select UART
pins after checking the board pinout and existing connections.

Exact encoder and GPS GPIO choices depend on the module models and the board's
available pins.
