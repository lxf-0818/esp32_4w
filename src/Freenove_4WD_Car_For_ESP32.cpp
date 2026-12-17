#include <Arduino.h>
#include <atomic>
#include <cmath>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "Freenove_4WD_Car_For_ESP32.h"

#include "backup_test_distances.h"
#include <PCF8574.h>
void requestBuzzerAlert(int beat, int rebeat);


////////////////////PCF8574 drive area//////////////////////////////
#define PCF8574_ADDRESS 0x20 // Tracking module IIC address
#define PCF8574_SDA 13       // Define the SDA pin number
#define PCF8574_SCL 14       // Define the SCL pin number

unsigned char sensorValue[4] = {0};
std::atomic<bool> turnBreakLights{true};
PCF8574 TRACK_SENSOR(PCF8574_ADDRESS);

// Trace module initialization
void Track_Setup(void)
{
  Wire.begin(PCF8574_SDA, PCF8574_SCL);
  TRACK_SENSOR.begin();
}

// Tracking module reading
void Track_Read(void)
{
  sensorValue[3] = (TRACK_SENSOR.read8() & 0x07); // composite value
  sensorValue[0] = (sensorValue[3] & 0x01) >> 0;  // On the left - 1
  sensorValue[1] = (sensorValue[3] & 0x02) >> 1;  // In the middle - 2
  sensorValue[2] = (sensorValue[3] & 0x04) >> 2;  // On the right - 4
}

/////////////////////PCA9685 drive area///////////////////////////////////
#define PCA9685_SDA 13 // Define SDA pins
#define PCA9685_SCL 14 // Define SCL pins
#ifndef PCA9685_ADDRESS
#define PCA9685_ADDRESS 0x5F
#endif
#define SERVO_FREQUENCY 50      // Define the operating frequency of servo
#define PCA9685_CHANNEL_0 0     // Define PCA9685 channel to control servo 1
#define PCA9685_CHANNEL_1 1     // Define the PCA9685 channel to control servo 2
#define SERVO_MIDDLE_POINT 1500 // Define the middle position of the servo
#define MOTOR_SPEED_MIN -4095   // Define a minimum speed limit for wheels
#define MOTOR_SPEED_MAX 4095    // Define a maximum speed limit for wheels
#define PIN_MOTOR_M1_IN1 15     // Define the positive pole of M1
#define PIN_MOTOR_M1_IN2 14     // Define the negative pole of M1
#define PIN_MOTOR_M2_IN1 9      // Define the positive pole of M2
#define PIN_MOTOR_M2_IN2 8      // Define the negative pole of M2
#define PIN_MOTOR_M3_IN1 12     // Define the positive pole of M3
#define PIN_MOTOR_M3_IN2 13     // Define the negative pole of M3
#define PIN_MOTOR_M4_IN1 10     // Define the positive pole of M4
#define PIN_MOTOR_M4_IN2 11     // Define the negative pole of M4

PCA9685 pca9685; // Instantiate a PCA9685 object
std::atomic<bool> motorEmergencyStopLatched{false};
std::atomic<bool> sonarPingFailureFlashRequested{false};
static SemaphoreHandle_t motor_move_mutex = nullptr;

// PCA9685 initialization
void PCA9685_Setup(void)
{
  motor_move_mutex = xSemaphoreCreateMutex();
  if (motor_move_mutex == nullptr)
  {
    Serial.println("Motor control mutex creation failed");
    return;
  }

  Wire.begin(PCA9685_SDA, PCA9685_SCL);

  Wire.beginTransmission(PCA9685_ADDRESS);
  /*
  These two writes send a register address and its value to the PCA9685 over I²C.

  1) 0x00 selects register 0x00 (MODE1);
  2) 0x00 writes zero to that register.

  In this setup, that puts the chip’s mode bits in their default-zero state,
  including clearing SLEEP so the device is not left in sleep mode.
  */

  Wire.write(0x00);
  Wire.write(0x00);

  Wire.endTransmission();

  pca9685.setupSingleDevice(Wire, PCA9685_ADDRESS);
  pca9685.setToFrequency(SERVO_FREQUENCY);
}

// Set the rotation parameters of servo 1, and the parameters are 0-180 degrees
void Servo_1_Angle(float angle)
{
#if DISABLE_SERVOS
  (void)angle;
#else
  angle = constrain(angle, 0, 180);
  angle = map(angle, 0, 180, 102, 512);
  pca9685.setChannelPulseWidth(PCA9685_CHANNEL_0, int(angle));
#endif
}

// Set the rotation parameters of servo 2, and the parameters are 0-180 degrees
void Servo_2_Angle(float angle)
{
#if DISABLE_SERVOS
  (void)angle;
#else
  angle = constrain(angle, 0, 180);
  angle = map(angle, 0, 180, 102, 512);
  pca9685.setChannelPulseWidth(PCA9685_CHANNEL_1, int(angle));
#endif
}

// Servo sweep function
void Servo_Sweep(int servo_id, int angle_start, int angle_end)
{
  if (servo_id == 1)
  {
    angle_start = constrain(angle_start, 0, 180);
    angle_end = constrain(angle_end, 0, 180);
  }
  else if (servo_id == 2)
  {
    angle_start = constrain(angle_start, 90, 150);
    angle_end = constrain(angle_end, 90, 150);
  }

  if (angle_start > angle_end)
  {
    for (int i = angle_start; i >= angle_end; i--)
    {
      if (servo_id == 1)
        Servo_1_Angle(i);
      else if (servo_id == 2)
        Servo_2_Angle(i);
      delay(10);
    }
    if (angle_start < angle_end)
    {
      for (int i = angle_start; i <= angle_end; i++)
      {
        if (servo_id == 1)
          Servo_1_Angle(i);
        else if (servo_id == 2)
          Servo_2_Angle(i);
        delay(10);
      }
    }
  }
}

// Non-blocking timing gate: move the servos every SERVO_STEP_MS milliseconds.
// const uint32_t now = millis();
// if (now - last_servo_step_ms >= SERVO_STEP_MS)
// {
//   Serial.print("Distance: " + String(Get_Sonar()) + "\n"); // Print ultrasonic distance
//   last_servo_step_ms = now;
//   // Advance the target angle in the current sweep direction.
//   current_servo_angle += servo_direction * SERVO_STEP_DEG;

//   // Bounce at the configured limits to create a continuous back-and-forth sweep.
//   if (current_servo_angle >= SERVO_MAX_ANGLE)
//   {
//     current_servo_angle = SERVO_MAX_ANGLE;
//     servo_direction = -1;
//   }
//   else if (current_servo_angle <= SERVO_MIN_ANGLE)
//   {
//     current_servo_angle = SERVO_MIN_ANGLE;
//     servo_direction = 1;
//   }

//   // Apply the same target angle to both steering servos.
//   Servo_1_Angle(current_servo_angle);
//   // Servo_2_Angle(current_servo_angle);

//   // Motor_Move(1000, 1000, 1000, 1000);
//   // Motor_Move(0, 0, 0, 0); // stop
//   Motor_Move(400, 1000, 400, 1000);
//   delay(500);
//   Motor_Move(0, 0, 0, 0);
//   Serial.print("Distance: " + String(Get_Sonar()) + "\n"); // Print ultrasonic distance
//   delay(1000);

// A function to control the car motor
void Motor_Move(int m1_speed, int m2_speed, int m3_speed, int m4_speed)
{

  if (motor_move_mutex == nullptr ||
      xSemaphoreTake(motor_move_mutex, portMAX_DELAY) != pdTRUE)
  {
    Serial.println("Motor command could not acquire its mutex");
    return;
  }

  if (motorEmergencyStopLatched.load(std::memory_order_relaxed))
    m1_speed = m2_speed = m3_speed = m4_speed = 0;

  turnBreakLights.store(m1_speed == 0 && m2_speed == 0 &&
                        m3_speed == 0 && m4_speed == 0);

  m1_speed = MOTOR_1_DIRECTION * constrain(m1_speed, MOTOR_SPEED_MIN, MOTOR_SPEED_MAX);
  m2_speed = MOTOR_2_DIRECTION * constrain(m2_speed, MOTOR_SPEED_MIN, MOTOR_SPEED_MAX);
  m3_speed = MOTOR_3_DIRECTION * constrain(m3_speed, MOTOR_SPEED_MIN, MOTOR_SPEED_MAX);
  m4_speed = MOTOR_4_DIRECTION * constrain(m4_speed, MOTOR_SPEED_MIN, MOTOR_SPEED_MAX);

#if DISABLE_MOTORS
  m1_speed = m2_speed = m3_speed = m4_speed = 0;
#endif

  if (m1_speed >= 0)
  {
    pca9685.setChannelPulseWidth(PIN_MOTOR_M1_IN1, m1_speed);
    pca9685.setChannelPulseWidth(PIN_MOTOR_M1_IN2, 0);
  }
  else
  {
    m1_speed = -m1_speed;
    pca9685.setChannelPulseWidth(PIN_MOTOR_M1_IN1, 0);
    pca9685.setChannelPulseWidth(PIN_MOTOR_M1_IN2, m1_speed);
  }
  if (m2_speed >= 0)
  {
    pca9685.setChannelPulseWidth(PIN_MOTOR_M2_IN1, m2_speed);
    pca9685.setChannelPulseWidth(PIN_MOTOR_M2_IN2, 0);
  }
  else
  {
    m2_speed = -m2_speed;
    pca9685.setChannelPulseWidth(PIN_MOTOR_M2_IN1, 0);
    pca9685.setChannelPulseWidth(PIN_MOTOR_M2_IN2, m2_speed);
  }
  if (m3_speed >= 0)
  {
    pca9685.setChannelPulseWidth(PIN_MOTOR_M3_IN1, m3_speed);
    pca9685.setChannelPulseWidth(PIN_MOTOR_M3_IN2, 0);
  }
  else
  {
    m3_speed = -m3_speed;
    pca9685.setChannelPulseWidth(PIN_MOTOR_M3_IN1, 0);
    pca9685.setChannelPulseWidth(PIN_MOTOR_M3_IN2, m3_speed);
  }
  if (m4_speed >= 0)
  {
    pca9685.setChannelPulseWidth(PIN_MOTOR_M4_IN1, m4_speed);
    pca9685.setChannelPulseWidth(PIN_MOTOR_M4_IN2, 0);
  }
  else
  {
    m4_speed = -m4_speed;
    pca9685.setChannelPulseWidth(PIN_MOTOR_M4_IN1, 0);
    pca9685.setChannelPulseWidth(PIN_MOTOR_M4_IN2, m4_speed);
  }

  xSemaphoreGive(motor_move_mutex);
}
//
// Example: Motor_Turn_Left(2000, 700); Adjust the duration to get a roughly 180° turn on your car and surface.

// Pivot counterclockwise, then stop. Calibrate duration_ms for a 180-degree turn.
void Motor_Turn_Left(int speed, unsigned long duration_ms)
{
  const int turn_speed = constrain(speed, 0, MOTOR_SPEED_MAX);
  Serial.printf("turn left %d\n", speed);

  Motor_Move(-turn_speed, -turn_speed, turn_speed, turn_speed);
  delay(duration_ms);
  //  Motor_Move(0, 0, 0, 0);
}
// Pivot clockwise, then stop. Calibrate duration_ms for a 180-degree turn.
void Motor_Turn_Around_Right(int speed, unsigned long duration_ms)
{
  const int turn_speed = constrain(speed, 0, MOTOR_SPEED_MAX);
  Serial.printf("turn right %d\n", speed);
  Motor_Move(turn_speed, turn_speed, -turn_speed, -turn_speed);
  delay(duration_ms);
  // Motor_Move(0, 0, 0, 0);
}

//////////////////////Buzzer drive area///////////////////////////////////
// Buzzer pin definition
#define PIN_BUZZER 2          // Define the pins for the ESP32 control buzzer
#define BUZZER_CHN 0          // Define the PWM channel for ESP32
#define BUZZER_FREQUENCY 2000 // Define the resonant frequency of the buzzer

// Buzzer initialization
void Buzzer_Setup(void)
{
  pinMode(PIN_BUZZER, OUTPUT);
  ledcAttachChannel(PIN_BUZZER, BUZZER_FREQUENCY, 10, BUZZER_CHN);
  ledcWriteTone(PIN_BUZZER, 0);
  delay(10);
}

// Buzzer alarm function
void Buzzer_Alert(int beat, int rebeat)
{
  beat = constrain(beat, 1, 9);
  rebeat = constrain(rebeat, 1, 255);
  for (int j = 0; j < rebeat; j++)
  {
    for (int i = 0; i < beat; i++)
    {
      ledcWriteTone(PIN_BUZZER, BUZZER_FREQUENCY);
      delay(100);
      ledcWriteTone(PIN_BUZZER, 0);
      delay(100);
    }
    delay(500);
  }
  ledcWriteTone(PIN_BUZZER, 0);
}

////////////////////Battery drive area/////////////////////////////////////
#define PIN_BATTERY 32         // Set the battery detection voltage pin
#define LOW_VOLTAGE_VALUE 2100 // Set the minimum battery voltage

float batteryVoltage = 0;       // Battery voltage variable
float batteryCoefficient = 3.4; // Set the proportional coefficient

// Gets the battery ADC value
int Get_Battery_Voltage_ADC(void)
{
  pinMode(PIN_BATTERY, INPUT);
  int batteryADC = 0;
  for (int i = 0; i < 5; i++)
    batteryADC += analogRead(PIN_BATTERY);
  return batteryADC / 5;
}

// Get the battery voltage value
float Get_Battery_Voltage(void)
{
  int batteryADC = Get_Battery_Voltage_ADC();
  if (batteryADC <= LOW_VOLTAGE_VALUE)
  {
    return 0;
  }
  batteryVoltage = (batteryADC / 4096.0 * 3.3) * batteryCoefficient;
  return batteryVoltage;
}

void Set_Battery_Coefficient(float coefficient)
{
  batteryCoefficient = coefficient;
}

/////////////////////Photosensitive drive area//////////////////////////
#define PHOTOSENSITIVE_PIN 33

// Photosensitive initialization
void Photosensitive_Setup(void)
{
  pinMode(PHOTOSENSITIVE_PIN, INPUT);
}

// Gets the photosensitive resistance value
int get_Photosensitive(void)
{
  int photosensitiveADC = analogRead(PHOTOSENSITIVE_PIN);
  return photosensitiveADC;
}

/////////////////////Ultrasonic drive area//////////////////////////////
#define PIN_SONIC_TRIG 12                 // define Trig pin
#define PIN_SONIC_ECHO 15                 // define Echo pin
#define MAX_DISTANCE 300                  // cm
#define SONIC_TIMEOUT (MAX_DISTANCE * 60) // calculate timeout
#define SOUND_VELOCITY 340                // soundVelocity: 340m/s

// Ultrasonic initialization
void Ultrasonic_Setup(void)
{
  pinMode(PIN_SONIC_TRIG, OUTPUT); // set trigPin to output mode
  pinMode(PIN_SONIC_ECHO, INPUT);  // set echoPin to input mode
  digitalWrite(PIN_SONIC_TRIG, LOW);
}

// Obtain ultrasonic distance data
float get_Sonar(void)
{
  unsigned long pingTime;
  float distance;
  digitalWrite(PIN_SONIC_TRIG, HIGH); // make trigPin output high level lasting for 10μs to triger HC_SR04,
  delayMicroseconds(10);
  digitalWrite(PIN_SONIC_TRIG, LOW);
  pingTime = pulseIn(PIN_SONIC_ECHO, HIGH, SONIC_TIMEOUT); // Wait HC-SR04 returning to the high level and measure out this waitting time
  if (pingTime != 0)
    distance = (float)pingTime * SOUND_VELOCITY / 2 / 10000; // calculate the distance according to the time
  else
  {
    distance = MAX_DISTANCE + 1;
    Serial.printf("pingtime = 0 \n");
  }
  return distance; // return the distance value
}

static bool getLastResultDistance(float &distance, uint64_t &id)
{
  if (WiFi.status() != WL_CONNECTED)
  {
    Serial.println("Last distance lookup skipped: WiFi is disconnected");
    return false;
  }

  HTTPClient request;
  request.setConnectTimeout(1000);
  request.setTimeout(1000);
  if (!request.begin("http://192.168.1.9/last_results.php"))
  {
    Serial.println("Last distance lookup failed to initialize HTTP client");
    return false;
  }

  const int responseCode = request.GET();
  if (responseCode != HTTP_CODE_OK)
  {
    Serial.printf("Last distance lookup failed with HTTP code: %d\n", responseCode);
    request.end();
    return false;
  }

  JsonDocument document;
  const String payload = request.getString();
  request.end();

  const DeserializationError error = deserializeJson(document, payload);
  if (error)
  {
    Serial.printf("Last distance JSON parse failed: %s\n", error.c_str());
    return false;
  }

  if (!document["distance"].is<float>() &&
      !document["distance"].is<double>() &&
      !document["distance"].is<int>())
  {
    Serial.println("Last distance JSON is missing a numeric distance");
    return false;
  }

  if (!document["id"].is<int>() && !document["id"].is<unsigned int>())
  {
    Serial.println("Last distance JSON is missing a numeric id");
    return false;
  }

  const float result = document["distance"].as<float>();
  const uint64_t resultId = document["id"].as<uint64_t>();
  if (!std::isfinite(result) || result < 1.0f || result > MAX_DISTANCE)
  {
    Serial.println("Last distance value is out of range");
    return false;
  }
  else
    Serial.printf("last result id %llu: %.2f cm\n",
                  static_cast<unsigned long long>(resultId), result);

  distance = result;
  id = resultId;
  return true;
}

/**
 * @brief Measures the distance to the nearest object using the ultrasonic sensor.
 *
 * Tries up to five echo measurements, with a minimum interval between pings.
 * If no valid echo is received, it stops the motors and returns the latest
 * database reading when available, or 0.01 cm as a fallback.
 *
 * @param position Reserved for the sonar measurement position.
 * @return Distance to the object in centimeters and number of sonar attempts.
 */
SonarReading get_Sonar(int position)
{
  (void)position; // used for overload 
  //todo add 
  constexpr uint32_t minimum_ping_interval_ms = 60;
  constexpr uint8_t maximum_ping_attempts = 5;
  static uint32_t last_ping_ms = 0;
  static bool has_pinged = false;
  float distance;
  unsigned long pingTime = 0;
  uint8_t fails = 0;
  uint8_t attempts;
  for (attempts = 0; attempts < maximum_ping_attempts && pingTime == 0; ++attempts)
  {
    if (has_pinged)
    {
      const uint32_t elapsed_ms = millis() - last_ping_ms;
      if (elapsed_ms < minimum_ping_interval_ms)
        delay(minimum_ping_interval_ms - elapsed_ms);
    }

    digitalWrite(PIN_SONIC_TRIG, LOW);
    delayMicroseconds(2);
    last_ping_ms = millis();
    has_pinged = true;
    digitalWrite(PIN_SONIC_TRIG, HIGH);
    delayMicroseconds(10);
    digitalWrite(PIN_SONIC_TRIG, LOW);

    pingTime = pulseIn(PIN_SONIC_ECHO, HIGH, SONIC_TIMEOUT); // Wait for the echo pulse and measure its duration
    if (pingTime == 0)
    {
      Serial.printf("pingtime = 0 %u\n", static_cast<unsigned>(attempts + 1));
      sonarPingFailureFlashRequested.store(true);
    //  requestBuzzerAlert(5,1);
      fails++;
    }
  }

  if (pingTime != 0)
  {
    distance = (float)pingTime * SOUND_VELOCITY / 2 / 10000; // calculate the distance according to the time
    if (distance < OBSTACLE_DISTANCE_LOW)
      Motor_Move(0, 0, 0, 0);
  }
  else
  {
    Motor_Move(0, 0, 0, 0);
    delay(500);
    uint64_t resultId = 0;
    if (!getLastResultDistance(distance, resultId))
      distance = .01;
  }
  Serial.printf("attempts %d fails %d\n", attempts,fails);
  return {distance, attempts,fails};
}