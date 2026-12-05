-- Run against an isolated test database, not the live esp32_car database.
-- Configure latest_distance.php with DB_NAME=esp32_car_test before testing.
-- Run the schema setup once, then execute the multi-row INSERT once to queue
-- all MySQL steering cases.
CREATE DATABASE IF NOT EXISTS esp32_car_test
  CHARACTER SET utf8mb4
  COLLATE utf8mb4_unicode_ci;

USE esp32_car_test;

CREATE TABLE IF NOT EXISTS distance_readings (
  id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
  left_cm DECIMAL(6, 2) NOT NULL,
  center_cm DECIMAL(6, 2) NOT NULL,
  right_cm DECIMAL(6, 2) NOT NULL,
  test_case VARCHAR(20) NOT NULL,
  expected_action VARCHAR(100) NOT NULL,
  recorded_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
  PRIMARY KEY (id)
);

-- Optional fresh-run reset. Stop the firmware before running this statement;
-- its read cursor restarts at zero and would otherwise replay old test rows.
-- DELETE FROM distance_readings;

-- Database steering cases: columns are always left, center, right.
INSERT INTO distance_readings
  (test_case, left_cm, center_cm, right_cm, expected_action)
VALUES
  ('MYSQL-01', 20.00, 41.00, 20.00, 'Forward'),
  ('MYSQL-02', 50.00, 41.00, 19.00, 'Turn left'),
  ('MYSQL-03', 19.00, 41.00, 19.00, 'Turn left; right obstacle branch wins'),
  ('MYSQL-04', 19.00, 41.00, 20.00, 'Turn right'),
  ('MYSQL-05', 20.00, 41.00, 20.00, 'Forward'),
  ('MYSQL-06', 50.00, 41.00, 20.00, 'Forward'),
  ('MYSQL-07', 19.00, 41.00, 50.00, 'Turn right'),
  ('MYSQL-08', 20.00, 41.00, 50.00, 'Forward'),
  ('MYSQL-09', 50.00, 41.00, 50.00, 'Forward'),
  ('MYSQL-10', 50.00, 40.00, 50.00, 'Stop; equal sides; turn left'),
  ('MYSQL-11', 30.00, 40.00, 50.00, 'Stop; turn right'),
  ('MYSQL-12', 50.00, 40.00, 30.00, 'Stop; turn left'),
  ('MYSQL-13', 40.00, 40.00, 40.00, 'Stop; equal sides; turn left'),
  ('MYSQL-14', 19.00, 40.00, 50.00, 'Stop; turn left'),
  ('MYSQL-15', 50.00, 40.00, 19.00, 'Stop; turn right'),
  ('MYSQL-16', 50.00, 19.00, 50.00, 'Stop, then reverse'),
  ('MYSQL-17', 19.00, 19.00, 50.00, 'Stop, then reverse'),
  ('MYSQL-18', 50.00, 19.00, 19.00, 'Stop, then reverse'),
  ('MYSQL-19', 19.00, 19.00, 19.00, 'Stop, then reverse'),
  ('MYSQL-B01', 50.00, 40.00, 50.00, 'Obstacle; equal sides; turn left'),
  ('MYSQL-B02', 50.00, 40.01, 50.00, 'Clear center; forward'),
  ('MYSQL-B03', 50.00, 41.00, 20.00, 'Clear center; right at 20 is not low'),
  ('MYSQL-B04', 50.00, 41.00, 19.99, 'Clear center; turn left'),
  ('MYSQL-B05', 19.99, 41.00, 50.00, 'Clear center; turn right'),
  ('MYSQL-B06', 20.00, 41.00, 50.00, 'Clear center; left at 20 is not low');

-- Check which rows have been queued and their expected results.
SELECT id, test_case, left_cm, center_cm, right_cm, expected_action
FROM distance_readings
ORDER BY id ASC;
