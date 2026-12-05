# Loop Function Test Plan

This plan tests every branch of `loop()` in `src/main.cpp` and the motor
decision function used by MySQL steering.

## Safety

- Lift the car or place it on a stand before motor tests.
- Keep the car in a clear area for forward and turn tests.
- Test only one database row at a time.
- Stop the firmware if an unexpected motor command occurs.

## Configuration

1. Set `USE_MYSQL_DISTANCE_STEERING` to `1` for database-controlled tests.
2. Set `USE_MYSQL_DISTANCE_STEERING` to `0` for live sonar tests.
3. For MySQL cases, configure the endpoint to use the isolated
   `esp32_car_test` database and run the multi-row `INSERT` from
   [`loop-test-data.sql`](loop-test-data.sql) once to queue all cases.
4. Ensure the test table has no old rows before starting the firmware. Then
   wait for the configured 500 ms poll period between inserted test rows.
5. Observe the serial monitor and wheel movement.

For MySQL tests, the firmware reads the first row whose `id` is greater than
its last-read ID. Insert only the row intended for the current test.

## Distance Categories

The configured thresholds are:

| Symbol | Value | Meaning |
| --- | ---: | --- |
| `LOW_MAX` | 19.99 cm | Below `OBSTACLE_DISTANCE_LOW` (20 cm) |
| `LOW` | 20.00 cm | Equal to `OBSTACLE_DISTANCE_LOW`; not low |
| `MID` | 39.00 cm | Below `OBSTACLE_DISTANCE` |
| `FRONT_LIMIT` | 40.00 cm | Equal to `OBSTACLE_DISTANCE`; not clear |
| `CLEAR` | 41.00 cm | Above `OBSTACLE_DISTANCE` |
| `TIMEOUT` | 300.00 cm | Maximum or no-reading value |

The left, center, and right values are centimeters and normally range from
`0` through `300`.

In the MySQL regression path, a reverse action runs the motors backward for
700 ms, then stops them. A turn action uses a 400 ms pivot pulse, calibrated
from an observed 45-degree turn at 200 ms; verify the angle on the test surface.

The SQL file creates the endpoint-compatible `distance_readings` table in
`esp32_car_test` and provides one labeled multi-row `INSERT` for the MySQL
steering cases.
Local sonar, IR override, servo, and network-failure cases require hardware or
endpoint setup and cannot be triggered by inserting distance rows.

## 1. Loop Entry and Override Tests

| ID | Initial state | Expected behavior |
| --- | --- | --- |
| LOOP-01 | `ir_override_active = false` | `loop()` continues normally |
| LOOP-02 | `ir_override_active = true` | `loop()` delays 10 ms and performs no scan, HTTP action, motor action, or MySQL poll |
| LOOP-03 | IR override starts while MySQL polling executes | Polling or motor code stops using autonomous control because `moveIfAutonomous()` rejects the command |
| LOOP-04 | IR override starts during a local scan | `Servo_Sweep()` may finish its current operation; `loop()` checks override before obstacle decisions where applicable |

## 2. MySQL Steering Branch Matrix

`applyDistanceSteering()` produces the following combinations.

| ID | Center | Right | Left | Expected action |
| --- | ---: | ---: | ---: | --- |
| MYSQL-01 | 41 | 20 | 20 | Forward |
| MYSQL-02 | 41 | 19 | 50 | Turn left |
| MYSQL-03 | 41 | 19 | 19 | Right obstacle wins; turn left |
| MYSQL-04 | 41 | 20 | 19 | Turn right |
| MYSQL-05 | 41 | 20 | 20 | Forward |
| MYSQL-06 | 41 | 20 | 50 | Forward |
| MYSQL-07 | 41 | 50 | 19 | Turn right |
| MYSQL-08 | 41 | 50 | 20 | Forward |
| MYSQL-09 | 41 | 50 | 50 | Forward |
| MYSQL-10 | 40 | 50 | 50 | Stop; center is not reverse-low, left and right tie; turn left |
| MYSQL-11 | 40 | 50 | 30 | Stop; left is lower; turn right |
| MYSQL-12 | 40 | 30 | 50 | Stop; right is lower; turn left |
| MYSQL-13 | 40 | 40 | 40 | Stop; equal sides; turn left |
| MYSQL-14 | 40 | 19 | 50 | Stop; turn left because right side is clearer |
| MYSQL-15 | 40 | 50 | 19 | Stop; turn right because left side is clearer |
| MYSQL-16 | 19 | 50 | 50 | Stop, then reverse |
| MYSQL-17 | 19 | 19 | 50 | Stop, then reverse |
| MYSQL-18 | 19 | 50 | 19 | Stop, then reverse |
| MYSQL-19 | 19 | 19 | 19 | Stop, then reverse |

For the clear-center rows, right side is checked before left side. Therefore,
when both sides are below 20 cm, the right-side branch takes precedence and
the car turns left.

### MySQL Threshold Boundary Cases

| ID | Center | Left | Right | Expected action |
| --- | ---: | ---: | ---: | --- |
| MYSQL-B01 | 40.00 | 50.00 | 50.00 | Obstacle; equal sides; turn left |
| MYSQL-B02 | 40.01 | 50.00 | 50.00 | Clear center; equal sides; forward |
| MYSQL-B03 | 41.00 | 50.00 | 20.00 | Clear center; right is exactly 20; not low |
| MYSQL-B04 | 41.00 | 50.00 | 19.99 | Clear center; turn left |
| MYSQL-B05 | 41.00 | 19.99 | 50.00 | Clear center; turn right |
| MYSQL-B06 | 41.00 | 20.00 | 50.00 | Clear center; left is exactly 20; not low |

## 3. Live Local-Loop Clear-Center Matrix

This matrix applies when the first `Servo_Sweep()` result has
`center > 40`.

| ID | Center | Right | Left | Expected action |
| --- | ---: | ---: | ---: | --- |
| LOCAL-C01 | 50 | 20 | 20 | Forward |
| LOCAL-C02 | 50 | 19 | 50 | Turn left; 100 ms |
| LOCAL-C03 | 50 | 19 | 19 | Turn left; right checked first |
| LOCAL-C04 | 50 | 20 | 19 | Turn right; 100 ms |
| LOCAL-C05 | 50 | 20 | 50 | Forward |
| LOCAL-C06 | 50 | 50 | 19 | Turn right |
| LOCAL-C07 | 50 | 50 | 20 | Forward |
| LOCAL-C08 | 50 | 50 | 50 | Forward |
| LOCAL-C09 | 40 | 50 | 50 | Obstacle path; second sweep |
| LOCAL-C10 | 39 | 50 | 50 | Obstacle path; second sweep |

The local clear path performs a 10 ms delay after the motor command.

## 4. Live Local-Loop Obstacle Matrix

This matrix applies when the first scan has `center <= 40`.
The second scan replaces the distance array and is then evaluated.

| ID | Second center | Second left | Second right | Expected action |
| --- | ---: | ---: | ---: | --- |
| LOCAL-O01 | 19 | 50 | 50 | Reverse |
| LOCAL-O02 | 19 | 19 | 50 | Reverse; center takes precedence |
| LOCAL-O03 | 19 | 50 | 19 | Reverse |
| LOCAL-O04 | 20 | 30 | 60 | Turn left |
| LOCAL-O05 | 20 | 60 | 30 | Turn right |
| LOCAL-O06 | 25 | 30 | 60 | Turn left |
| LOCAL-O07 | 25 | 60 | 30 | Turn right |
| LOCAL-O08 | 25 | 30 | 30 | Turn right |
| LOCAL-O09 | 25 | 60 | 60 | Turn right |
| LOCAL-O10 | 39 | 30 | 30 | Turn right |
| LOCAL-O11 | 40 | 50 | 50 | Turn right |
| LOCAL-O12 | 40 | 30 | 60 | Turn left |
| LOCAL-O13 | 40 | 60 | 30 | Turn right |

For the local second-sweep comparison:

- `left < right` turns left.
- `left > right` turns right.
- `left == right` takes the right/turn-right branch.

The local code differs from MySQL steering: equal side distances turn right,
and center equal to 40 is not reverse-low.

### Local Threshold Boundary Cases

| ID | Second center | Second left | Second right | Expected action |
| --- | ---: | ---: | ---: | --- |
| LOCAL-B01 | 19.99 | 50 | 50 | Reverse |
| LOCAL-B02 | 20.00 | 50 | 50 | Compare left/right |
| LOCAL-B03 | 39.99 | 30 | 60 | Turn left |
| LOCAL-B04 | 40.00 | 30 | 60 | Turn left |
| LOCAL-B05 | 40.01 | 30 | 60 | Second center does not change this second-sweep branch |

## 5. HTTP and Network Combinations

| ID | Wi-Fi | HTTP | JSON | Expected behavior |
| --- | --- | --- | --- | --- |
| NET-01 | Disconnected | Not sent | - | MySQL polling stops motors and logs disconnected Wi-Fi |
| NET-02 | Connected | 204 | - | Stop motors; no stale steering row is used |
| NET-03 | Connected | 200 | Valid row | Apply the row once |
| NET-04 | Connected | 200 | Missing field | Reject row and stop motors |
| NET-05 | Connected | 200 | Invalid JSON | Reject row and stop motors |
| NET-06 | Connected | 400/500 | - | Stop motors and log HTTP failure |
| NET-07 | Connected | 200 | Left `< 0` | Reject row and stop motors |
| NET-08 | Connected | 200 | Center `> 300` | Reject row and stop motors |
| NET-09 | Connected | 200 | Right `< 0` | Reject row and stop motors |
| NET-10 | Connected | 200 | ID does not advance | Reject row and stop motors |

If Wi-Fi or data fails, `runMysqlDistanceSteering()` sets the turn signal to
none and invokes `moveIfAutonomous(0, 0, 0, 0)`.

## 6. Live HTTP POST Combinations

Only relevant when `POST_DST` is active:

| ID | Wi-Fi | HTTP response | Expected behavior |
| --- | --- | --- | --- |
| POST-01 | Disconnected | - | POST skipped; scanning continues |
| POST-02 | Connected | 2xx | Reading posted successfully |
| POST-03 | Connected | 400/500 | POST failure logged; steering continues |

## 7. Motor Guard and Servo Interrupt Tests

| ID | Condition | Expected behavior |
| --- | --- | --- |
| GUARD-01 | IR override false | Motor command executes |
| GUARD-02 | IR override true | Motor command is rejected and `moveIfAutonomous()` returns false |
| GUARD-03 | IR mutex unavailable for 1 second | Motor command is not applied and timeout is logged |
| SERVO-01 | IR override false | Servo angle is applied |
| SERVO-02 | IR override true | Servo angle is rejected |
| SERVO-03 | IR override starts while servo function holds the mutex | Final override check prevents the angle change |

## 8. Test Procedure

For each database-controlled case:

1. Run the multi-row `INSERT` from [`loop-test-data.sql`](loop-test-data.sql)
   once to queue all database cases.
2. Confirm that `after_id` returns rows in ascending ID order.
3. Confirm each row is consumed on a subsequent poll and compare its action
   with `expected_action`.
4. Confirm the serial distances.
5. Confirm the turn signal and motor command.
6. Record pass or fail.

For each live-sonar case:

1. Position a test obstacle to produce the requested left, center, and right
   measurements.
2. Confirm the values with the serial output.
3. Compare the actual motor action with the table.
4. Repeat the case three times to allow for sonar noise.

## Pass Criteria

- Every listed branch produces the expected motor command.
- Exact threshold values behave consistently with strict comparisons.
- IR override prevents every autonomous motor and servo command.
- Failed or missing MySQL data produces no movement.
- Equal side distances follow the implementation-specific MySQL or local rule.
- No stale motor command remains after a turn or stop.
- A test with all values at `300` stops or times out according to the
  implementation branch rather than producing an unexpected turn.
