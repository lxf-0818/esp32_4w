-- Run as a MySQL administrator against an isolated test database.
-- Configure the latest-distance endpoint with DB_NAME=esp32_car_test.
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

-- The endpoint reads only these four columns; test_case and expected_action
-- are retained for verifying the queue in SQL.
GRANT SELECT ON esp32_car_test.distance_readings
  TO 'esp32_reader'@'127.0.0.1';

-- Valid steering cases. On a fresh test database, the firmware consumes these
-- in ID order, one row per poll.
INSERT INTO distance_readings
  (test_case, left_cm, center_cm, right_cm, expected_action)
VALUES
  ('DB-01', 50.00, 41.00, 50.00, 'Forward'),
  ('DB-02', 50.00, 40.01, 24.99, 'Turn left'),
  ('DB-03', 24.99, 41.00, 50.00, 'Turn right'),
  ('DB-04', 24.99, 41.00, 24.99, 'Turn left; right-side check wins'),
  ('DB-05', 25.00, 41.00, 25.00, 'Forward; 25 is not low'),
  ('DB-06', 50.00, 40.00, 50.00, 'Stop, then turn left'),
  ('DB-07', 50.00, 40.01, 50.00, 'Forward'),
  ('DB-08', 60.00, 25.00, 50.00, 'Stop, then turn left'),
  ('DB-09', 50.00, 24.99, 60.00, 'Stop, then reverse'),
  ('DB-10', 24.00, 30.00, 60.00, 'Stop, then turn right'),
  ('DB-11', 60.00, 30.00, 24.00, 'Stop, then turn left'),
  ('DB-12', 40.00, 30.00, 40.00, 'Stop, then turn left; equal sides'),
  ('DB-13', 0.00, 0.00, 0.00, 'Stop, then reverse'),
  ('DB-14', 300.00, 300.00, 300.00, 'Forward'),
  ('DB-15', 300.00, 40.00, 300.00, 'Stop, then turn left; equal sides');

-- Verify order and expected results while the firmware consumes the queue.
SELECT id, test_case, left_cm, center_cm, right_cm, expected_action
FROM distance_readings
ORDER BY id ASC;

-- Negative-range cases: execute exactly one INSERT at a time, after the
-- valid queue has been consumed. The firmware rejects an invalid row without
-- advancing its cursor, so remove that row before inserting the next case.
-- Repeat for each column to verify all three fields.
--
-- INSERT INTO distance_readings
--   (test_case, left_cm, center_cm, right_cm, expected_action)
-- VALUES ('NET-LEFT-LOW', -0.01, 50.00, 50.00, 'Reject row; stop motors');
--
-- INSERT INTO distance_readings
--   (test_case, left_cm, center_cm, right_cm, expected_action)
-- VALUES ('NET-CENTER-LOW', 50.00, -0.01, 50.00, 'Reject row; stop motors');
--
-- INSERT INTO distance_readings
--   (test_case, left_cm, center_cm, right_cm, expected_action)
-- VALUES ('NET-RIGHT-LOW', 50.00, 50.00, -0.01, 'Reject row; stop motors');
--
-- INSERT INTO distance_readings
--   (test_case, left_cm, center_cm, right_cm, expected_action)
-- VALUES ('NET-LEFT-HIGH', 300.01, 50.00, 50.00, 'Reject row; stop motors');
--
-- INSERT INTO distance_readings
--   (test_case, left_cm, center_cm, right_cm, expected_action)
-- VALUES ('NET-CENTER-HIGH', 50.00, 300.01, 50.00, 'Reject row; stop motors');
--
-- INSERT INTO distance_readings
--   (test_case, left_cm, center_cm, right_cm, expected_action)
-- VALUES ('NET-RIGHT-HIGH', 50.00, 50.00, 300.01, 'Reject row; stop motors');
--
-- After verifying each invalid row, remove only that test row, for example:
-- DELETE FROM distance_readings WHERE test_case = 'NET-LEFT-LOW';
