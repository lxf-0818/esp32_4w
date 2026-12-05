-- Run against an isolated test database, not the live esp32_car database.
-- Configure latest_distance.php with DB_NAME=esp32_car_test before testing.
-- This multi-row queue is for USE_MYSQL_DISTANCE_STEERING mode. In
-- REGRESS_TEST mode, feed one row at a time and disable POST_DST first.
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

-- Run as a MySQL administrator; the reader account must already exist.
GRANT SELECT ON esp32_car_test.distance_readings
  TO 'esp32_reader'@'127.0.0.1';

-- Optional fresh-run reset. Stop the firmware before running this statement;
-- its read cursor restarts at zero and would otherwise replay old test rows.
-- TRUNCATE TABLE distance_readings;

-- Database steering cases: columns are always left, center, right.
-- Center 40 is deliberately excluded: it matches neither steering branch and
-- leaves the previous motor command unchanged. Run that boundary separately
-- from a known stopped state.
INSERT INTO distance_readings
  (test_case, left_cm, center_cm, right_cm, expected_action)
VALUES
  ('STEER-01', 50.00, 41.00, 50.00, 'Forward'),
  ('STEER-02', 50.00, 41.00, 24.99, 'Left pivot'),
  ('STEER-03', 24.99, 41.00, 50.00, 'Right pivot'),
  ('STEER-04', 24.99, 41.00, 24.99, 'Left pivot; right-side check wins'),
  ('STEER-05', 25.00, 41.00, 25.00, 'Forward; 25 is not low'),
  ('STEER-06', 50.00, 40.01, 50.00, 'Forward'),
  ('STEER-07', 50.00, 39.99, 50.00, 'Stop; sides tie'),
  ('STEER-08', 30.00, 39.99, 60.00, 'Stop, then right pivot'),
  ('STEER-09', 60.00, 39.99, 30.00, 'Stop, then left pivot'),
  ('STEER-10', 50.00, 24.99, 60.00, 'Stop, then reverse; buzzer alert 1'),
  ('STEER-11', 30.00, 25.00, 60.00, 'Stop, then right pivot'),
  ('STEER-12', 60.00, 25.00, 30.00, 'Stop, then left pivot'),
  ('STEER-14', 50.00, 41.00, 20.00, 'Forward; 20 is not low'),
  ('STEER-15', 20.00, 41.00, 50.00, 'Forward; 20 is not low'),
  ('STEER-16', 300.00, 300.00, 300.00, 'Forward');

-- Exact-center-40 boundary: execute individually only after stopping the car.
-- INSERT INTO distance_readings
--   (test_case, left_cm, center_cm, right_cm, expected_action)
-- VALUES ('STEER-13', 50.00, 40.00, 50.00,
--         'No branch; prior motor command remains unchanged');

-- Check which rows have been queued and their expected results.
SELECT id, test_case, left_cm, center_cm, right_cm, expected_action
FROM distance_readings
ORDER BY id ASC;
