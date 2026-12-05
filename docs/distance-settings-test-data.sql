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

-- Valid steering cases. On a fresh test database, MySQL steering consumes
-- these in ID order, one row per 500 ms poll. Do not batch the exact-center-40
-- boundary; it issues no new motor command.
INSERT INTO distance_readings
  (test_case, left_cm, center_cm, right_cm, expected_action)
VALUES
  ('DIST-01', 50.00, 41.00, 50.00, 'Forward'),
  ('DIST-02', 50.00, 41.00, 24.99, 'Left pivot'),
  ('DIST-03', 24.99, 41.00, 50.00, 'Right pivot'),
  ('DIST-04', 24.99, 41.00, 24.99, 'Left pivot; right-side check wins'),
  ('DIST-05', 25.00, 41.00, 25.00, 'Forward; 25 is not low'),
  ('DIST-06', 50.00, 40.01, 50.00, 'Forward'),
  ('DIST-07', 50.00, 39.99, 50.00, 'Stop; equal sides'),
  ('DIST-08', 30.00, 39.99, 60.00, 'Stop, then right pivot'),
  ('DIST-09', 60.00, 39.99, 30.00, 'Stop, then left pivot'),
  ('DIST-10', 50.00, 24.99, 60.00, 'Stop, then reverse; buzzer alert 1'),
  ('DIST-11', 30.00, 25.00, 60.00, 'Stop, then right pivot'),
  ('DIST-12', 60.00, 25.00, 30.00, 'Stop, then left pivot'),
  ('DIST-14', 50.00, 41.00, 20.00, 'Forward; 20 is not low'),
  ('DIST-15', 20.00, 41.00, 50.00, 'Forward; 20 is not low'),
  ('DIST-16', 300.00, 300.00, 300.00, 'Forward');

-- Verify order and expected results while the firmware consumes the queue.
SELECT id, test_case, left_cm, center_cm, right_cm, expected_action
FROM distance_readings
ORDER BY id ASC;

-- Exact-center-40 boundary: execute alone only from a known stopped state.
-- INSERT INTO distance_readings
--   (test_case, left_cm, center_cm, right_cm, expected_action)
-- VALUES ('DIST-13', 50.00, 40.00, 50.00,
--         'No branch; prior motor command remains unchanged');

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
