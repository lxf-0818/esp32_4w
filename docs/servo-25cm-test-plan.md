# Automatic Servo Scan 25 cm Gate Test Plan

## Requirement

This plan verifies that automatic left/right scanning by servo 1 starts only
when the forward-facing ultrasonic reading is **25 cm or less**. Above 25 cm,
servo 1 stays centered at 90 degrees and the firmware does not take side
readings. When triggered, the scan checks left and right, then returns servo 1
to 90 degrees.

The front approach threshold is also 25 cm so the car can reach the scan
distance without stopping early. The existing 20 cm threshold still controls
the too-close reverse response.

## Test setup

- Secure the car with its wheels lifted or disable the motor drivers.
- Place a flat, stationary target directly in front of the ultrasonic sensor.
  Measure from the sensor face to the target.
- Confirm servo 1 starts at 90 degrees. Record its angle using a visible
  pointer/protractor or by observing its PWM command.
- For the default local loop, use `USE_MYSQL_DISTANCE_STEERING = 0` and leave
  `REGRESS_TEST` undefined.
- Record the center reading, every servo angle change, and whether left/right
  sonar readings were taken.

For deterministic boundary checks, inject or mock center readings of exactly
25.00 cm and 25.01 cm. Physical sonar readings are noisy, so do not rely on a
ruler alone to distinguish them.

## Test cases

| ID | Center reading / setup | Expected servo behavior |
| --- | --- | --- |
| SERVO-25-01 | Target at 30 cm | Stay at 90 degrees; no side scan |
| SERVO-25-02 | Target at 25.01 cm | Stay at 90 degrees; no side scan |
| SERVO-25-03 | Target at exactly 25.00 cm | Scan left and right, then return to 90 degrees |
| SERVO-25-04 | Target at 24.99 cm | Scan left and right, then return to 90 degrees |
| SERVO-25-05 | Target at 10 cm | Scan left and right, then return to 90 degrees |
| SERVO-25-06 | Center reading above 25 cm; a side obstacle is nearby | Do not start a side scan based on the side reading |
| SERVO-25-07 | One triggered scan completes, then center reading rises above 25 cm | Return to 90 degrees; subsequent cycles do not scan the sides |
| SERVO-25-08 | Center sonar times out or returns the 300 cm sentinel | Do not treat the timeout as a near obstacle; remain at 90 degrees |

In the default `get_distance_original(1)` path, the configured scan angles are
120 degrees for left and 60 degrees for right. If testing another scan mode,
record its configured angles and verify it returns to 90 degrees as well.

## Modes and regression checks

1. **Local loop:** Verify the center measurement happens before either
   left/right servo movement. Confirm the servo does not move above 25 cm and
   does scan at exactly 25 cm.
2. **MySQL steering:** If this mode is used, repeat the above/at/below-25
   tests. Database rows control motor steering, not whether local servo scans
   are allowed.
3. **Manual IR servo commands:** Test separately. They are explicit manual
   positioning commands and are not part of this automatic scan gate.

## Pass criteria

- A valid center reading at or below 25 cm is required to initiate an automatic
  left/right scan.
- Above 25 cm, servo 1 remains centered and no side readings are taken.
- Each triggered scan returns to 90 degrees.
- Timeout/invalid readings do not trigger a scan.
- The test does not require or permit wheel movement.
