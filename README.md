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

## Hardware turn-left test

The dedicated turn-left test is excluded from normal test runs because it
physically moves the wheels. Before running it, lift the car so the wheels
cannot touch the table or place it in a clear area.

```sh
pio test -e turn_left_test -f test_turn_left_hardware --upload-port COM_PORT
```

Replace `COM_PORT` with the ESP32 serial port. Adjust `TURN_LEFT_SPEED` and
`TURN_LEFT_DURATION_MS` in
[`test/test_turn_left_hardware/test_main.cpp`](test/test_turn_left_hardware/test_main.cpp)
to calibrate the turn. The test stops all motors after the configured duration.

## Runtime behavior

At startup, the firmware starts the LED animation when the strip initializes,
sets up the ultrasonic sensor and PCA9685, sounds the buzzer, and performs a
servo scan. In the main loop, it measures distances and selects forward,
reverse, or turning motor commands according to the obstacle thresholds.

The default obstacle thresholds and left/center/right array indexes are
defined in [`src/Freenove_4WD_Car_For_ESP32.h`](src/Freenove_4WD_Car_For_ESP32.h).
The motor drive and turn speeds are configured by `DRIVE_SPEED` and
`TURN_SPEED` in [`src/main.cpp`](src/main.cpp).

## Sending distances to MySQL

The firmware POSTs each completed scan to `http://192.168.1.9/distance.php` as
JSON with `left`, `center`, and `right` values in centimeters. Deploy
[`distance.php`](distance.php) to the web server at that URL and create the
database/table by running [`database.sql`](database.sql) with MySQL.

Run the SQL as a MySQL administrator. Before running it, replace
`REPLACE_WITH_A_LONG_RANDOM_PASSWORD` in `database.sql` with a strong password.
Configure the PHP server environment with `DB_NAME=esp32_car`,
`DB_USER=esp32_writer`, and `DB_PASSWORD` set to the same password. `DB_HOST`
defaults to `127.0.0.1`; change the account host in the SQL if PHP connects from
a different machine. The account is granted only `INSERT` access to the
`distance_readings` table. Keep the endpoint accessible only from the trusted
local network.

For database verification and negative cases, follow the
[MySQL distance reading test plan](docs/mysql-distance-test-plan.md). It uses a
separate read-only account for database assertions; the ESP32 writer account
should not be granted `SELECT`.

## Use MySQL distances to steer the car

The MySQL steering option is disabled by default. Set
`USE_MYSQL_DISTANCE_STEERING` to `1` in
[`src/main.cpp`](src/main.cpp), then rebuild and upload:

```sh
pio run -e upesy_wrover -t upload
```

When enabled, the ESP32 polls `GET http://192.168.1.9/latest_distance.php`
every 500 ms and consumes rows in ascending `id` order, one row per poll.
It sends its last-read ID as `after_id`; the endpoint returns the next row.
This mode does not scan or POST new distances; another source must insert rows
if the steering values should change. When no newer row is available, the
endpoint returns `204` and the motors stop until another row is added. Deploy
[`latest_distance.php`](latest_distance.php) to the same web directory as
`distance.php`; the POST-only distance collection endpoint remains unchanged.

Configure the PHP process with separate database credentials:

- `DB_USER` and `DB_PASSWORD` for the insert-only writer account.
- `DB_READER_USER=esp32_reader` and `DB_READER_PASSWORD=...` for read access.

[`database.sql`](database.sql) creates the reader account and grants it only
`SELECT` on `distance_readings`. Replace both placeholder passwords before
running the SQL.

Verify the latest value with:

```sh
curl.exe -i "http://192.168.1.9/latest_distance.php?after_id=0"
```

Set the option back to `0` to restore live ultrasonic steering.

## Project layout

- `src/main.cpp` — application setup, obstacle-avoidance loop, distance
  measurements, and LED task.
- `distance.php` and `database.sql` — HTTP endpoint and MySQL table definition
  for recorded distance scans.
- `src/Freenove_4WD_Car_For_ESP32.cpp` — PCA9685, motor, servo, buzzer, and
  ultrasonic driver functions.
- `src/Freenove_4WD_Car_For_ESP32.h` — driver declarations and shared
  configuration.
- `platformio.ini` — PlatformIO board, framework, monitor, and dependency
  configuration.
