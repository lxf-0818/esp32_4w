# Distance Settings Test Plan

## Scope and safety

Verify how every left, center, and right distance setting affects autonomous
steering in live-sonar and MySQL modes. Distances are centimeters, ordered
`left, center, right`. Run motor tests with the wheels lifted or the car secured
in a clear area. Keep an emergency stop available.

The current thresholds in `src/Freenove_4WD_Car_For_ESP32.h` are:

| Setting | Value | Comparison used |
| --- | ---: | --- |
| `OBSTACLE_DISTANCE_LOW` | 25 cm | Strictly less than 25 is low |
| `OBSTACLE_DISTANCE` | 40 cm | Strictly greater than 40 is a clear center |
| Accepted MySQL range | 0–300 cm inclusive | Any value outside this range rejects the row |

Do not use the older 20 cm low-threshold examples in other test notes; they do
not match the current firmware constant.

## Distance values to exercise

For each sensor independently, test the following representatives. Use the
exact threshold and immediately adjacent values to verify strict comparisons.

| Category | Value (cm) |
| --- | ---: |
| Minimum accepted | 0 |
| Below low threshold | 24.99 |
| Exactly low threshold | 25.00 |
| Above low threshold | 25.01 |
| Just below clear-center threshold | 39.99 |
| Exactly clear-center threshold | 40.00 |
| Just above clear-center threshold | 40.01 |
| Maximum accepted / timeout sentinel | 300 |

For MySQL validation, also submit `-0.01` and `300.01` for each of left, center,
and right individually. Each must reject the entire row. Confirm `0` and `300`
are accepted.

## Steering rules to verify

These are the current expected rules; use them as the oracle for the test cases
below.

### MySQL mode (`USE_MYSQL_DISTANCE_STEERING = 1`)

- If center is greater than 40:
  - If right is less than 25, turn left (right-side obstruction has priority).
  - Otherwise, if left is less than 25, turn right.
  - Otherwise, drive forward.
- If center is 40 or less:
  - Stop first.
  - If center is less than 25, reverse.
  - Otherwise, compare sides: if left is less than right, turn right; otherwise
    turn left. Equal sides therefore turn left.

### Live-sonar mode (`USE_MYSQL_DISTANCE_STEERING = 0`)

- On the first scan, center greater than 40 enters the clear-path decision:
  - Right less than 25 turns left (checked first).
  - Otherwise, left less than 25 turns right.
  - Otherwise, drive forward.
- Center 40 or less enters the obstacle decision using the second scan:
  - Center less than 25 reverses.
  - Otherwise, left less than right turns left; left greater than right turns
    right; equal sides hold.

The second scan replaces the first scan's distances before the obstacle
decision. Capture both scans when verifying this path. The local and MySQL
obstacle decisions intentionally differ for side comparisons and equal sides.

## MySQL steering cases

Each row gives `left, center, right` and the expected motor action. Run each with
one unread database row, then check the serial output and wheel command.

| ID | Distances (cm) | Expected action |
| --- | --- | --- |
| DB-01 | `50, 41, 50` | Forward |
| DB-02 | `50, 40.01, 24.99` | Turn left |
| DB-03 | `24.99, 41, 50` | Turn right |
| DB-04 | `24.99, 41, 24.99` | Turn left; right-side check wins |
| DB-05 | `25, 41, 25` | Forward; 25 is not low |
| DB-06 | `50, 40, 50` | Stop, then turn left; center 40 is not clear |
| DB-07 | `50, 40.01, 50` | Forward; just over 40 is clear |
| DB-08 | `60, 25, 50` | Stop, then turn left; center 25 is not reverse-low |
| DB-09 | `50, 24.99, 60` | Stop, then reverse |
| DB-10 | `24, 30, 60` | Stop, then turn right |
| DB-11 | `60, 30, 24` | Stop, then turn left |
| DB-12 | `40, 30, 40` | Stop, then turn left; equal sides |
| DB-13 | `0, 0, 0` | Stop, then reverse |
| DB-14 | `300, 300, 300` | Forward |
| DB-15 | `300, 40, 300` | Stop, then turn left; equal sides |

For complete integer-domain coverage, run all `301^3` valid triplets
(`left`, `center`, and `right` independently set to every integer from 0 through
300) through a steering test harness. Compare each result with the rules above.
Record mismatches with the exact triplet. Keep this exhaustive run off the
robot; use the hardware only for representative cases and threshold boundaries.

## SQL test data

The [SQL test-data script](distance-settings-test-data.sql) creates an isolated
`esp32_car_test` database, queues the valid MySQL steering cases above, and
includes one-at-a-time negative-range examples. Configure the read endpoint
with `DB_NAME=esp32_car_test` and the existing read-only account credentials.
Run the valid queue on a fresh test database, then execute each negative example
individually and remove its rejected row before proceeding. Invalid rows do not
advance the firmware's read cursor.

## Live-sonar obstacle cases

Arrange for the first scan to have center at or below 40, then produce the
listed second-scan values. Observe stop/reverse/turn/hold behavior.

| ID | Second scan (left, center, right cm) | Expected action |
| --- | --- | --- |
| LIVE-01 | `50, 24.99, 60` | Reverse |
| LIVE-02 | `30, 25, 60` | Turn left |
| LIVE-03 | `60, 25, 30` | Turn right |
| LIVE-04 | `30, 25, 30` | Hold; equal sides |
| LIVE-05 | `24.99, 40, 60` | Turn left |
| LIVE-06 | `60, 40, 24.99` | Turn right |
| LIVE-07 | `300, 300, 300` | First scan is clear; drive forward |

Also test the first-scan center boundary with side readings at 50 cm:

| ID | First scan center | Expected path |
| --- | ---: | --- |
| LIVE-B01 | 39.99 | Obstacle path; take a second scan |
| LIVE-B02 | 40.00 | Obstacle path; take a second scan |
| LIVE-B03 | 40.01 | Clear-path decision |

## MySQL input and failure cases

Test each invalid field separately (left, center, then right); do not change the
other two valid fields between cases.

| ID | Input / condition | Expected result |
| --- | --- | --- |
| NET-01 | Any one distance is `-0.01` | Reject row; stop motors |
| NET-02 | Any one distance is `300.01` | Reject row; stop motors |
| NET-03 | Distances are `0, 0, 0` | Accept row; apply DB-13 |
| NET-04 | Distances are `300, 300, 300` | Accept row; apply DB-14 |
| NET-05 | Missing or nonnumeric distance field | Reject row; stop motors |
| NET-06 | Malformed JSON or non-200 response | Reject row; stop motors |
| NET-07 | No new row (HTTP 204) | Stop motors; do not reuse stale readings |
| NET-08 | Wi-Fi disconnected | Skip read and stop motors |

## Execution and pass criteria

1. For MySQL cases, enable MySQL steering, insert one test row, and wait for
   the next 500 ms poll. Ensure earlier rows cannot be consumed first.
2. For live-sonar cases, disable MySQL steering and position obstacles to
   obtain the requested measurements. Repeat threshold cases at least three
   times and record actual readings as well as action.
3. Verify that serial output reports left, center, and right in the expected
   order and that observed motor direction matches the expected action.
4. Confirm no invalid MySQL row produces movement and no failed read reuses a
   previous distance sample.
5. Pass when all listed cases match, the exhaustive integer triplet run has no
   mismatches, and the robot remains controllable by the manual override.
