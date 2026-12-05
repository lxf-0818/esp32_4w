# MySQL Distance Steering Test Plan

Run motor tests with the wheels lifted or the car secured in a clear area.
Keep an emergency stop available.

## Configuration

1. Ensure the `esp32_reader` account exists and can read the isolated test
   database. The fixture grants it `SELECT`.
2. Set `DB_NAME=esp32_car_test`, `DB_READER_USER=esp32_reader`, and
   `DB_READER_PASSWORD` in the PHP process environment for
   `latest_distance.php`.
3. Set `USE_MYSQL_DISTANCE_STEERING` to `1` in `src/main.cpp`, then build and
   upload the firmware.
4. Run [`loop-test-data.sql`](loop-test-data.sql) as a MySQL administrator to
   create the isolated table and queue steering cases. Start from an empty
   test table, or account for all rows with IDs greater
   than the firmware's cursor. The cursor starts at zero on each boot.
5. Do not include an exact-center-40 row in a moving batch: it issues no motor
   command and can leave the previous command active.

Set `USE_MYSQL_DISTANCE_STEERING` back to `0` to restore the normal live-sonar
or regression-input path.

## Steering expectations

The row contains `left_cm`, `center_cm`, and `right_cm` in centimeters.
Threshold checks are strict: clear center is `center > 40`; the obstacle branch
is `center < 40`; low is `< 25`. Center exactly `40` matches neither branch
and does not issue a new motor command.

| Input condition | Expected motor behavior |
| --- | --- |
| Center `> 40`; neither side `< 25` | Forward |
| Center `> 40`; right `< 25` and `left >= right` | Left pivot |
| Center `> 40`; left `< 25` and `left < right` | Right pivot |
| Center `< 40` and `< 25` | Stop, then reverse and queue buzzer alert 1 |
| Center `25` through `< 40`; left `< right` | Stop, then right pivot |
| Center `25` through `< 40`; left `> right` | Stop, then left pivot |
| Center `25` through `< 40`; equal sides | Stop and remain stopped |
| Center exactly `40` | No steering branch; no new motor command |

`applyDistanceSteering()` performs a local sonar scan, but uses the received
database row for its steering comparisons. It issues direct motor commands for
steering, so an IR override beginning during an in-progress MySQL decision may
not interrupt that command. Verify manual takeover with the wheels lifted.

## Database and endpoint verification

Insert a single row in the isolated database:

```sql
INSERT INTO esp32_car_test.distance_readings
  (left_cm, center_cm, right_cm, test_case, expected_action)
VALUES
  (50.00, 41.00, 50.00, 'MANUAL-01', 'Forward');
```

Read the next row after ID `0`:

```powershell
curl.exe -i "http://192.168.1.9/latest_distance.php?after_id=0"
```

Use the returned ID as the next cursor:

```powershell
curl.exe -i "http://192.168.1.9/latest_distance.php?after_id=RETURNED_ID"
```

Inspect queued rows:

```sql
SELECT id, left_cm, center_cm, right_cm, recorded_at
FROM esp32_car_test.distance_readings
ORDER BY id ASC;
```

The firmware polls every 500 ms and consumes one row per successful poll, in
ascending ID order. A `204` response or failed read stops the motors rather
than reusing a stale row.

## Failure cases

| ID | Condition | Expected behavior |
| --- | --- | --- |
| NET-01 | No row has an ID greater than the cursor | HTTP `204`; motors are requested to stop |
| NET-02 | Wi-Fi disconnected or GET fails | Error is logged; motors are requested to stop |
| NET-03 | Missing field, malformed response, or invalid ID | Reject response; motors are requested to stop |
| NET-04 | Any distance is below `0` or above `300` | Reject response; motors are requested to stop |
| NET-05 | Distance is exactly `0` or `300` | Accept the value |

To verify out-of-range values, insert one invalid row at a time and remove it
after the test. An invalid row is not consumed as a valid steering row.

## Pass criteria

- The endpoint returns the first row with `id > after_id`.
- The firmware consumes one row per 500 ms poll and advances its cursor only
  after a valid response.
- The printed left, center, and right values match the database row.
- Every steering case matches the rules above.
- Missing rows, failed reads, and invalid responses do not steer using stale
  values.
- Returning `USE_MYSQL_DISTANCE_STEERING` to `0` restores the non-MySQL mode.
