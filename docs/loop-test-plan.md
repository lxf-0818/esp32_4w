# Loop Function Test Plan

This plan covers the active `loop()` input modes and the steering branches in
`src/main.cpp`. Run every motor test with the wheels lifted or the car secured
in a clear area.

## Safety and configuration

- Keep an emergency stop available and stop testing if a motor command is
  unexpected.
- `USE_MYSQL_DISTANCE_STEERING` is currently `0`.
- With `REGRESS_TEST` commented out, `loop()` uses live `get_distance(1)`.
- With `REGRESS_TEST` enabled and MySQL steering disabled, `loop()` reads SQL
  rows through `get_distance_new()`. After the last row or a failed read, it
  stops and enters IR override; using the IR resume command resets playback to
  the first row. It can consume rows as quickly as the HTTP request completes;
  unlike MySQL steering mode, it has no 500 ms poll interval. Feed it one row
  at a time.
- `POST_DST` is enabled in the source. When using SQL rows for regression,
  disable `POST_DST` so each input is not posted back as a new database row.
- With `USE_MYSQL_DISTANCE_STEERING` enabled, rows are polled every 500 ms and
  the fixture in [`loop-test-data.sql`](loop-test-data.sql) queues cases for
  this mode. Start with a fresh test table or ensure its old rows will not be
  replayed after firmware restart.

Run the fixture as a MySQL administrator after ensuring the
`esp32_reader`@`127.0.0.1` account exists. It creates the isolated
`esp32_car_test` table and grants that account `SELECT`. Do not run test
inserts against the live database.

## Thresholds and active steering rules

The configured values are `OBSTACLE_DISTANCE = 40` cm and
`OBSTACLE_DISTANCE_LOW = 25` cm. Both comparisons are strict:

- Center `> 40`: clear-path branch.
- Center `< 40`: obstacle branch.
- Center `== 40`: neither steering branch runs. The live sonar scan can still
  stop the motors if a side reading is below 25 cm; otherwise, a motor command
  from the preceding cycle may remain active. Test this boundary only from a
  known stopped state with the wheels lifted.
- In the clear-path branch, a right reading `< 25` with `left >= right`
  commands a left pivot. Otherwise, a left reading `< 25` with `left < right`
  commands a right pivot. If neither condition matches, the car drives forward.
  When both sides are equally low, the right-side check wins and the car pivots
  left.
- In the obstacle branch, the motors are stopped first. Center `< 25` commands
  reverse and queues buzzer alert 1. Otherwise `left < right` commands a right
  pivot, `left > right` commands a left pivot, and equal sides remain stopped.

These comparisons are used by both the local/regression branch and
`applyDistanceSteering()`. Local/regression motor speeds use
`ir_motor_speed`; MySQL steering uses fixed speeds. MySQL steering also scans
locally, but the steering decisions continue to use the database row.

The local/regression obstacle branch calls `get_distance_original(2)`, but the
local `distance` array shadows the global array written by that function. The
additional scan therefore does not replace the input values used for the
decision.

## Steering cases

Use the listed order `left, center, right`. For SQL input, load the equivalent
rows from the fixture. The `40.00` center case is intentionally separate
because it issues no command and can leave the preceding motor output active.

| ID | Distances (cm) | Expected motor behavior |
| --- | --- | --- |
| STEER-01 | `50, 41, 50` | Forward |
| STEER-02 | `50, 41, 24.99` | Left pivot |
| STEER-03 | `24.99, 41, 50` | Right pivot |
| STEER-04 | `24.99, 41, 24.99` | Left pivot; right-side check wins |
| STEER-05 | `25, 41, 25` | Forward; 25 is not low |
| STEER-06 | `50, 40.01, 50` | Forward |
| STEER-07 | `50, 39.99, 50` | Stop and remain stopped; sides tie |
| STEER-08 | `30, 39.99, 60` | Stop, then right pivot |
| STEER-09 | `60, 39.99, 30` | Stop, then left pivot |
| STEER-10 | `50, 24.99, 60` | Stop, then reverse; buzzer alert 1 |
| STEER-11 | `30, 25, 60` | Stop, then right pivot; 25 is not reverse-low |
| STEER-12 | `60, 25, 30` | Stop, then left pivot |
| STEER-13 | `50, 40, 50` | No branch and no new motor command; use stopped start |

For clear-path boundary coverage, also test right `20.00` and left `20.00`
with center `41.00`; neither side is low, so the expected action is forward.
For center boundaries, compare `39.99`, `40.00`, and `40.01` with sides set
to `50.00`.

## Loop override and network tests

| ID | Condition | Expected behavior |
| --- | --- | --- |
| LOOP-01 | IR override active before `loop()` begins | The loop delays 10 ms and returns without taking a new reading |
| LOOP-02 | Local/regression action passes through `moveIfAutonomous()` while IR override is active | The motor command is rejected |
| LOOP-03 | No unread SQL row or a failed read in regression mode | The loop stops, enters IR override, and resets its cursor; IR resume starts at the first row |
| LOOP-04 | MySQL row has valid distances in the inclusive `0` to `300` cm range | The row is passed to the steering logic |
| LOOP-05 | MySQL response is malformed, missing required data, or outside range | The response is rejected; the MySQL path requests a stop |

MySQL steering contains direct `Motor_Move()` calls for steering decisions.
Do not assume the `moveIfAutonomous()` guard can interrupt a steering pass
already in progress; verify IR takeover on the stand, especially while testing
MySQL mode.

## IR turn tests

| ID | IR action | Expected behavior |
| --- | --- | --- |
| IR-01 | Left turn | `performAutonomousTurn()` holds the IR mutex through the pivot and stop, then queues buzzer pattern 3 |
| IR-02 | Right turn | `performAutonomousTurn()` holds the IR mutex through the pivot and stop, then queues buzzer pattern 4 |
| IR-03 | Left/right turn with `REGRESS_TEST` off | Pivot pulse is 200 ms |
| IR-04 | Left/right turn with `REGRESS_TEST` on | Pivot pulse is 400 ms |
| IR-05 | IR mutex unavailable for 1 second | Turn is skipped and `Manual turn timed out waiting for IR mutex` is logged |

## Test procedure and pass criteria

1. Use the same input mode as the test case and confirm the serial distances
   are ordered left, center, right.
2. Compare the observed motor command with the expected behavior above. Repeat
   live sonar boundary cases at least three times and record the actual
   readings.
3. Use a stopped starting state for center `40.00`; the firmware does not
   automatically stop or change direction at that exact value.
4. Confirm each IR turn stops after its pulse and queues the specified buzzer
   pattern.
5. Confirm missing/invalid MySQL data does not steer using a stale row.

Pass when all expected actions match, the car remains controllable by IR, and
no unexpected movement occurs. Do not use an on-robot automated run for the
center-40 boundary or regression input batches.
