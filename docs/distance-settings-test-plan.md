# Distance Settings Test Plan

## Scope and safety

Verify how the left, center, and right distance settings affect the active
local/regression and MySQL steering paths. Values are centimeters and are
ordered `left, center, right`. Run motor tests with the wheels lifted or the
car secured in a clear area, and keep an emergency stop available.

The thresholds in `src/Freenove_4WD_Car_For_ESP32.h` are:

| Setting | Value | Comparison |
| --- | ---: | --- |
| `OBSTACLE_DISTANCE_LOW` | 25 cm | Strictly less than 25 is low |
| `OBSTACLE_DISTANCE` | 40 cm | Strictly greater than 40 is clear |
| MySQL accepted range | 0–300 cm inclusive | Out-of-range rows are rejected |

## Active steering rules

Both active steering paths use these comparisons:

- **Center greater than 40:** if right is below 25 and `left >= right`, pivot
  left. Otherwise, if left is below 25 and `left < right`, pivot right.
  Otherwise, drive forward. If both sides tie below 25, the right-side
  condition takes precedence and the car pivots left.
- **Center less than 40:** stop first. If center is below 25, reverse and
  request buzzer alert 1. Otherwise, `left < right` pivots right,
  `left > right` pivots left, and equal sides remain stopped.
- **Center exactly 40:** neither `> 40` nor `< 40` branch executes. No new
  steering command is selected, so a preceding command may remain active. The
  live sonar scan can still stop the motors if a side reading is below 25 cm.
  Test this boundary only from a known stopped state with the wheels lifted.

The local/regression branch uses `ir_motor_speed` (with the obstacle pivot
using twice that speed); MySQL mode uses fixed motor speeds. MySQL comparisons
use the database row even though `applyDistanceSteering()` also performs a
local scan. In the local/regression obstacle branch, the additional
`get_distance_original(2)` scan writes the global `distance` array, while the
local input array shadows it; the decision uses the original input values.

## Threshold values to exercise

| Category | Value (cm) |
| --- | ---: |
| Minimum accepted | 0 |
| Just below low threshold | 24.99 |
| Exactly low threshold | 25.00 |
| Just above low threshold | 25.01 |
| Just below clear-center threshold | 39.99 |
| Exactly clear-center threshold | 40.00 |
| Just above clear-center threshold | 40.01 |
| Maximum accepted / timeout sentinel | 300 |

For MySQL validation, test `-0.01` and `300.01` separately for each field.
Both are outside the accepted range; `0` and `300` are valid inputs.

## Steering test cases

Use one unread database row per MySQL test. Live-sonar cases require arranging
an obstacle to produce the listed readings; record actual readings as well as
the motor action.

| ID | Distances (left, center, right cm) | Expected action |
| --- | --- | --- |
| DIST-01 | `50, 41, 50` | Forward |
| DIST-02 | `50, 41, 24.99` | Left pivot |
| DIST-03 | `24.99, 41, 50` | Right pivot |
| DIST-04 | `24.99, 41, 24.99` | Left pivot; right-side check wins |
| DIST-05 | `25, 41, 25` | Forward; 25 is not low |
| DIST-06 | `50, 40.01, 50` | Forward |
| DIST-07 | `50, 39.99, 50` | Stop and remain stopped; side tie |
| DIST-08 | `30, 39.99, 60` | Stop, then right pivot |
| DIST-09 | `60, 39.99, 30` | Stop, then left pivot |
| DIST-10 | `50, 24.99, 60` | Stop, then reverse; buzzer alert 1 |
| DIST-11 | `30, 25, 60` | Stop, then right pivot |
| DIST-12 | `60, 25, 30` | Stop, then left pivot |
| DIST-13 | `50, 40, 50` | No new motor command; start from stopped state |
| DIST-14 | `50, 41, 20` | Forward; right at 20 is not low |
| DIST-15 | `20, 41, 50` | Forward; left at 20 is not low |
| DIST-16 | `300, 300, 300` | Forward |

The database fixtures [`loop-test-data.sql`](loop-test-data.sql) and
[`distance-settings-test-data.sql`](distance-settings-test-data.sql) provide
multi-row test inserts. Do not queue the exact-center-40 case alongside cases
that move the car; at 40 the firmware does not issue a stop or a new direction.

## MySQL input and failure cases

Test invalid values one at a time, changing only one field for each case.

| ID | Input / condition | Expected result |
| --- | --- | --- |
| NET-01 | Any one distance is `-0.01` | Reject response; request motor stop |
| NET-02 | Any one distance is `300.01` | Reject response; request motor stop |
| NET-03 | Distances are `0, 0, 0` | Accept; stop, then reverse |
| NET-04 | Distances are `300, 300, 300` | Accept; forward |
| NET-05 | No unread row or HTTP `204` | Request stop; do not reuse stale readings |
| NET-06 | Wi-Fi, GET, or response validation fails | Log/reject failure and request stop |

## Execution and pass criteria

1. For MySQL steering, enable `USE_MYSQL_DISTANCE_STEERING`, insert test rows
   into the isolated test database, and account for the 500 ms poll interval.
2. For live sonar, disable MySQL steering and position obstacles to produce
   the listed distances. Repeat boundary tests at least three times.
3. For regression input (`REGRESS_TEST`), feed one SQL row at a time. Disable
   `POST_DST` first; otherwise input rows may be posted back to the endpoint.
4. Confirm serial output uses left, center, right order and compare the actual
   motor direction with the table.
5. Test the exact-center-40 case only from a stopped state. Do not expect the
   firmware to stop at that exact value.

Pass when the results match the table, invalid MySQL data does not produce
steering, and manual IR control remains usable during tests.
