CREATE DATABASE IF NOT EXISTS esp32_car_test
  CHARACTER SET utf8mb4
  COLLATE utf8mb4_unicode_ci;

USE esp32_car;

CREATE TABLE IF NOT EXISTS distance_readings_test (
  id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
  left_cm DECIMAL(6, 2) NOT NULL,
  center_cm DECIMAL(6, 2) NOT NULL,
  right_cm DECIMAL(6, 2) NOT NULL,
  extra VARCHAR(100) NOT NULL,
  recorded_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
  PRIMARY KEY (id)
);

ALTER TABLE distance_readings_test
  ADD COLUMN IF NOT EXISTS extra VARCHAR(100) NOT NULL
  AFTER right_cm;

ALTER TABLE distance_readings
  ADD COLUMN IF NOT EXISTS attempts INT NOT NULL
  AFTER extra;  

CREATE USER IF NOT EXISTS 'esp32_writer'@'127.0.0.1'
  IDENTIFIED BY 'REPLACE_WITH_A_LONG_RANDOM_PASSWORD';

GRANT INSERT ON esp32_car.distance_readings
  TO 'esp32_writer'@'127.0.0.1';

CREATE USER IF NOT EXISTS 'esp32_reader'@'127.0.0.1'
  IDENTIFIED BY 'REPLACE_WITH_A_LONG_RANDOM_PASSWORD';

GRANT SELECT ON esp32_car.distance_readings
  TO 'esp32_reader'@'127.0.0.1';

INSERT INTO distance_readings_reverse
  (left_cm, center_cm, right_cm, expected_action)
VALUES
  (80.00, 2.00, 80.00, 'reverse');