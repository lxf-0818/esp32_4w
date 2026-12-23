# main.cpp Overview

`src/main.cpp` is the primary control program for the ESP32 4WD robot car. It
initializes the hardware, runs autonomous or MySQL-directed movement, handles
IR remote commands, and coordinates the LED and buzzer tasks.

## Startup

`setup()` performs the following initialization:

- Starts serial communication at 115200 baud.
- Creates the IR-task mutex.
- Starts the WS2812 LED and IR receiver FreeRTOS tasks.
- Initializes the ultrasonic sensor, PCA9685 servo controller, line-tracking
  sensor, and buzzer.
- Creates the buzzer alert queue and startup buzzer task.
- Connects to Wi-Fi in station mode.

If hardware initialization or Wi-Fi connection fails, the affected component
logs an error; some failures, such as Wi-Fi connection failure, halt execution.

## Main Loop

`loop()` first checks `ir_override_active`. When an IR override is active,
autonomous movement is paused.

The active `loop()` selects its distance source in this order:

- **MySQL steering**, when `USE_MYSQL_DISTANCE_STEERING` is `1`, polls the
  latest unread database row every 500 ms and passes it to
  `applyDistanceSteering()`.
- **Regression input**, when MySQL steering is off and `REGRESS_TEST` is
  defined, reads the next SQL row with `get_distance_new()`. When no row is
  available or a read fails, it stops and enters IR override; the IR resume
  command starts playback again from the first row.
- **Live sonar**, otherwise, measures distances with `get_distance(1)`.

The active loop compares center readings against 40 cm and low readings
against 25 cm. Both comparisons are strict. Center values greater than 40 cm
enter the clear-path branch; values less than 40 cm enter the obstacle branch.
Exactly 40 cm matches neither steering branch. The live `get_distance()` scan
can still stop the motors if a side reading is below 25 cm; otherwise a
preceding motor command may remain active.

In the local/regression obstacle branch, `get_distance_original(2)` runs, but
the decision still uses the original local distance array; its additional scan
does not replace those values. The MySQL path also performs local scans inside
`applyDistanceSteering()`, while steering comparisons use the database row.

## FreeRTOS Tasks

### LED Status Task

`taskLedStrip()` updates the WS2812 strip according to current state:

- Orange blinking segments indicate a left or right turn.
- During IR override, solid red indicates a zero motor command and flashing
  red indicates a nonzero motor command.
- Red rear lights indicate braking.
- A rainbow animation is used as the default state.

### Buzzer Task

`taskBuzzer()` waits for `BuzzerAlertRequest` values on the buzzer queue and
passes them to `Buzzer_Alert()`. `requestBuzzerAlert()` sends requests
non-blockingly and drops or logs an alert when the queue is unavailable or full.

### IR Task

`irTask()` polls the IR receiver every 5 ms and sends received NEC commands to
`handleControl()`. Manual control sets `ir_override_active` so that autonomous
movement is temporarily paused.

## Distance Measurement

`Servo_Sweep()` measures three directional readings and returns an
`std::array<float, 3>` indexed by:

- `READ_LEFT`
- `READ_CENTER`
- `READ_RIGHT`

The center is checked at 90 degrees. The left and right sides are scanned until
a valid sonar reading is found. A reading of 300 cm represents the sonar timeout
value. When `TEST_BACKUP` is defined, `GetBackupDistanceValues()` replaces live
measurements for testing.

`get_distance()` is another servo-and-sonar measurement routine that supports
an optional 30-degree angle offset. It stops and returns partially filled
distance data when autonomous control is interrupted.

## Network Steering

`getMysqlDistances()` retrieves unread steering data from
`latest_distance.php`. It validates the response JSON, cursor ID, required
distance fields, and 0–300 cm range before updating the three distance values.

`postDistanceReadings()` sends local left, center, and right measurements to
`distance_api.php` as JSON when `POST_DST` is enabled. The MySQL steering branch
does not POST its input rows.

`applyDistanceSteering()` uses the received row to select motor commands:

- For center greater than 40 cm, a side below 25 cm triggers a turn away from
  the closer side; when both sides tie below 25 cm, the right-side check wins
  and the car turns left. Otherwise it moves forward.
- For center less than 40 cm, it stops first. Center below 25 cm triggers a
  reverse and buzzer alert. Otherwise `left < right` commands a right turn and
  `left > right` commands a left turn; equal sides leave the motors stopped.
- Center exactly 40 cm matches neither steering branch, so no new motor
  command is issued.

The active local and regression loop uses the same branch comparisons, with
motor speeds based on `ir_motor_speed`. MySQL steering uses fixed motor
commands. The local/regression loop's obstacle branch and MySQL steering both
leave equal side readings stopped.

## Motor and Servo Control

`setAutonomousServoAngles()` moves the configured servos while respecting the
IR override and stops movement when override becomes active.

`moveIfAutonomous()` is the guarded motor-control interface. It returns without
moving the motors when IR manual control is active. `performAutonomousTurn()`
supports both guarded autonomous turns and explicit manual-override turns. The
IR left/right commands use manual-override mode, holding the IR mutex through
the turn and stop, then queue buzzer patterns 3 and 4 respectively. The turn
pulse lasts 200 ms normally and 400 ms when `REGRESS_TEST` is defined. If the
mutex cannot be acquired within one second, the turn is skipped and a timeout
is logged. A MySQL steering pass that has already started can still issue
direct motor writes without the IR mutex; the override check prevents the next
loop pass but does not synchronize those writes with an in-progress turn.

`turn()` pivots the robot briefly in one direction and then stops both motor
sides.
