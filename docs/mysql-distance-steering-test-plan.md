# MySQL Distance Steering Test Plan

## Configuration

1. Apply [`database.sql`](../database.sql) after replacing placeholder passwords.
2. Configure the PHP environment with `DB_READER_USER=esp32_reader` and
   `DB_READER_PASSWORD=<reader password>`.
3. Set `USE_MYSQL_DISTANCE_STEERING` to `1` in `src/main.cpp`.
4. Lift the car or place it in a clear area.
5. Upload the firmware and open the serial monitor.

Set `USE_MYSQL_DISTANCE_STEERING` back to `0` to restore live sonar steering.

## Test Cases

| ID | Database values | Expected steering |
| --- | --- | --- |
| DB-ST-01 | left `25`, center `50`, right `25` | Forward |
| DB-ST-02 | left `10`, center `50`, right `30` | Turn right |
| DB-ST-03 | left `30`, center `50`, right `10` | Turn left |
| DB-ST-04 | left `30`, center `10`, right `60` | Reverse or obstacle-turn logic |
| DB-ST-05 | No row has an ID greater than the cursor | HTTP `204`; motors stop until a new row is available |
| DB-ST-06 | Wi-Fi disconnected | Firmware skips MySQL polling |
| DB-ST-07 | Endpoint unavailable | Firmware logs the HTTP failure |
| DB-ST-08 | Values outside `0` to `300` | Firmware rejects the response |
| DB-ST-09 | Insert several known rows from the database writer | The firmware reads them in ascending ID order, one per poll |
| DB-ST-10 | Fail the GET request | Motors stop; the firmware does not steer using a stale row |

## Verification

Insert known values:

```sql
INSERT INTO esp32_car.distance_readings
  (left_cm, center_cm, right_cm)
VALUES
  (25.00, 50.00, 25.00);
```

Read the next row after ID `0`:

```sh
curl.exe -i "http://192.168.1.9/latest_distance.php?after_id=0"
```

Use the returned `id` as the next cursor to fetch the following row:

```sh
curl.exe -i "http://192.168.1.9/latest_distance.php?after_id=RETURNED_ID"
```

Inspect rows in the order the firmware consumes them:

```sql
SELECT id, left_cm, center_cm, right_cm, recorded_at
FROM esp32_car.distance_readings
ORDER BY id ASC;
```

## Pass Criteria

- `GET /latest_distance.php?after_id=N` returns the first row with `id > N`.
- Each row is consumed once per firmware boot and in ascending ID order.
- Left, center, and right values are in range.
- The ESP32 prints the database values and steers accordingly.
- The firmware does not insert or update database rows in MySQL steering mode.
- HTTP, Wi-Fi, JSON, and database failures do not generate out-of-range motor
  commands.
- Restoring the compile-time option to `0` restores live ultrasonic steering.
