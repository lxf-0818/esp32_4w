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

The build can use one of two movement modes:

- **MySQL steering**, enabled by `USE_MYSQL_DISTANCE_STEERING`, polls the
  latest unread distance row every 500 ms and applies it with
  `applyDistanceSteering()`.
- **Local obstacle avoidance**, used when MySQL steering is disabled, scans
  distances with `Servo_Sweep()`, posts them to the HTTP endpoint, and decides
  whether to move forward, stop, reverse, or pivot.

## FreeRTOS Tasks

### LED Status Task

`taskLedStrip()` updates the WS2812 strip according to current state:

- Orange blinking segments indicate a left or right turn.
- Red indicates IR manual override.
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

`postDistanceReadings()` sends live left, center, and right measurements to
`distance.php` as JSON.

`applyDistanceSteering()` converts the received readings into motor commands:

- Stops when the center is too close.
- Pivots left or right to avoid obstacles on the side.
- Moves forward when the front remains clear.
- Reverses or turns in tighter obstacle situations.

## Motor and Servo Control

`setAutonomousServoAngles()` moves the configured servos while respecting the
IR override and stops movement when override becomes active.

`moveIfAutonomous()` is the guarded motor-control interface. It returns without
moving the motors when IR manual control is active.

`turn()` pivots the robot briefly in one direction and then stops both motor
sides.
