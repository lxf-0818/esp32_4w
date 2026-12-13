# ESP32 4WD Smart Car

Firmware for a Freenove 4WD car built around an ESP32. The program scans for
nearby obstacles with an ultrasonic sensor, drives the motors to avoid them,
and runs a rainbow animation on a WS2812 LED strip.

## Features

- Reads left, center, and right distances using a servo-mounted ultrasonic
  sensor.
- Drives or turns the four motors based on the measured distances.
- Supports IR manual movement and left/right turns, with autonomous movement
  paused during manual control.
- Animates a 12-pixel WS2812 LED strip in a separate FreeRTOS task.
- Shows solid red during a stopped IR override and flashes red while an IR
  motor command is active.
- Queues buzzer alerts at startup, on reverse actions, and on IR turns.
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

At startup, the firmware initializes the LED strip, ultrasonic sensor, PCA9685,
IR receiver, and buzzer task. The active `loop()` selects one of three inputs:
live sonar by default, SQL rows when `REGRESS_TEST` is enabled, or unread MySQL
rows when `USE_MYSQL_DISTANCE_STEERING` is enabled. The distance thresholds
are strict: center values above 40 cm enter the clear-path branch, values
below 40 cm enter the obstacle branch, and exactly 40 cm matches neither
steering branch. The live sonar scan may still issue a stop if a side is below
25 cm; otherwise, the existing motor command can remain active at exactly 40.
IR override pauses new loop iterations; however, a MySQL steering pass already
in progress uses direct motor writes and is not synchronized through the IR
mutex.

The default obstacle thresholds and left/center/right array indexes are
defined in [`src/Freenove_4WD_Car_For_ESP32.h`](src/Freenove_4WD_Car_For_ESP32.h).
`OBSTACLE_DISTANCE` is 40 cm and `OBSTACLE_DISTANCE_LOW` is 25 cm; comparisons
are strict. IR forward/reverse commands run for 100 ms before stopping. IR turns
use `TURN_90_MS` (200 ms normally, 400 ms with `REGRESS_TEST`) and queue left
and right buzzer patterns 3 and 4 respectively. Each manual turn waits up to
one second for the IR mutex; if it cannot acquire the mutex, the turn is
skipped and a timeout is logged.

## Sending distances to MySQL

When `POST_DST` is enabled, the firmware POSTs local readings to
`http://192.168.1.9/distance_api.php` as JSON with `left`, `center`, and
`right` values in centimeters. Deploy
[`distance_api.php`](distance_api.php) to the web server at that URL. The
endpoint currently takes its database connection settings from the PHP file,
not the commented environment-variable settings. Configure those values
locally before deployment, and ensure the target `distance_readings` table has
the columns used by the endpoint (`left_cm`, `center_cm`, `right_cm`, and
`extra`).
If any submitted distance is exactly 300 cm (the sonar timeout sentinel), the
endpoint responds with HTTP 204 and skips the insert without reporting an
error.

[`database.sql`](database.sql) contains account grants and legacy table setup;
it is not a complete schema for the active POST endpoint. Verify the table
names and grants against the endpoint before running it as a MySQL
administrator. Before running it, replace
`REPLACE_WITH_A_LONG_RANDOM_PASSWORD` in `database.sql` with a strong password.
Set the connection settings in `distance_api.php` to use the `esp32_car`
database and `esp32_writer` account with the matching password. The SQL account
host is `127.0.0.1`; change it if PHP connects from a different machine. The
account is intended to have only `INSERT` access to `distance_readings` when
the corresponding grant succeeds. Keep the endpoint accessible only from the
trusted local network.

For database verification and negative cases, follow the
[MySQL distance steering test plan](docs/mysql-distance-steering-test-plan.md).
It uses a separate read-only account for database assertions; the ESP32 writer
account should not be granted `SELECT`.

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
The database row supplies steering decisions. The current
`applyDistanceSteering()` implementation also performs local servo/sonar scans,
but those scan results do not replace the database row. This mode does not POST
new readings; another source must insert rows if the steering values should
change. When no newer row is available, the endpoint returns `204` and the
motors stop until another row is added. Deploy
[`latest_distance.php`](latest_distance.php) to the same web directory as
`distance_api.php`; the POST-only distance collection endpoint remains
unchanged.

`latest_distance.php` reads its database settings from the PHP process
environment:

- `DB_HOST` and `DB_NAME` for the database connection.
- `DB_READER_USER=esp32_reader` and `DB_READER_PASSWORD=...` for read access.

Ensure the `esp32_reader` account exists and has `SELECT` access to the database
used by the endpoint. The isolated test fixture
[`distance-settings-test-data.sql`](docs/distance-settings-test-data.sql)
creates the test table and grants this account read access to it.

To retrieve the most recently stored left, center, and right readings without
the firmware's `after_id` cursor, deploy [`last_results.php`](last_results.php)
to the same web directory and send a GET request:

```sh
curl.exe -i "http://192.168.1.9/last_results.php"
```

It returns JSON containing `id`, the lowest `distance`, its `direction`
(`left`, `center`, or `right`), and `recorded_at` for the newest row. If there
is a tie, the direction is chosen in left-center-right order. If there are no
readings, it responds with HTTP 204. It uses the same `DB_HOST`, `DB_NAME`,
`DB_READER_USER`, and `DB_READER_PASSWORD` environment variables as
`latest_distance.php`.

Verify the latest value with:

```sh
curl.exe -i "http://192.168.1.9/latest_distance.php?after_id=0"
```

Set the option back to `0` to restore live ultrasonic steering.

## Project layout

- `src/main.cpp` — application setup, obstacle-avoidance loop, distance
  measurements, and LED task.
- `distance_api.php`, `latest_distance.php`, and `database.sql` — HTTP
  collection/read endpoints and existing database account/setup SQL.
- `src/Freenove_4WD_Car_For_ESP32.cpp` — PCA9685, motor, servo, buzzer, and
  ultrasonic driver functions.
- `src/Freenove_4WD_Car_For_ESP32.h` — driver declarations and shared
  configuration.
- `platformio.ini` — PlatformIO board, framework, monitor, and dependency
  configuration.
