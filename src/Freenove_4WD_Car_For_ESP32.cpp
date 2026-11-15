#include <Arduino.h>
#include "Freenove_4WD_Car_For_ESP32.h"
#include "backup_test_distances.h"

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

// PCA9685 initialization
void PCA9685_Setup(void)
{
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
  angle = constrain(angle, 0, 180);
  angle = map(angle, 0, 180, 102, 512);
  pca9685.setChannelPulseWidth(PCA9685_CHANNEL_0, int(angle));
}

// Set the rotation parameters of servo 2, and the parameters are 0-180 degrees
void Servo_2_Angle(float angle)
{
  angle = constrain(angle, 0, 180);
  angle = map(angle, 0, 180, 102, 512);
  pca9685.setChannelPulseWidth(PCA9685_CHANNEL_1, int(angle));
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

// Scan the left side in 5-degree steps from 10 to 70 degrees, read the center
// at 90 degrees, then scan the right side from 100 to 170 degrees. Each side
// scan stops at its first sonar reading other than the 300 cm timeout value.
// The returned array uses READ_LEFT, READ_CENTER, and READ_RIGHT indexes.
// If no valid reading is found for left or right, the corresponding entry in the returned array
// will remain at the default value (SONAR_TIMEOUT_DISTANCE), indicating no valid measurement was obtained.
std::array<float, 3> Servo_Sweep()
{
  constexpr float SONAR_TIMEOUT_DISTANCE = 300.0f;
  std::array<float, 3> distances = {SONAR_TIMEOUT_DISTANCE, SONAR_TIMEOUT_DISTANCE, SONAR_TIMEOUT_DISTANCE};

  Servo_1_Angle(90);
  delay(100);
  distances[READ_CENTER] = Get_Sonar(); // Center
  Serial.printf("center distance fixed: %.2f cm ", distances[READ_CENTER]);

  int angle_start = 10; 
  int angle_end = 80;

  for (int i = angle_start; i <= angle_end; i += 5)
  {
    Servo_1_Angle(i);
    delay(100);
    const float reading = Get_Sonar();
    if (reading >= 0 && reading != 300)
    {
      distances[READ_LEFT] = reading;
      Serial.printf("left Angle: %d, distance: %.2f cm ", i, reading);
      break;
    }
  }
  angle_start = 100;
  angle_end = 170;

  for (int i = angle_start; i <= angle_end; i += 5)
  {
    Servo_1_Angle(i);
    delay(100);
    const float reading = Get_Sonar();
    if (reading >= 0 && reading != 300)
    {
      distances[READ_RIGHT] = reading;
      Serial.printf("right Angle: %d, distance: %.2f cm \n", i, reading);
      break;
    }
  }

  Servo_1_Angle(90);
  delay(100);
// #define TEST_BACKUP
#ifdef TEST_BACKUP
  distances = GetBackupDistanceValues();
#endif
  return distances;
}

// std::array<float, 3> Servo_Sweep(int angle_start, int angle_end)
// {

//   // This line clamps angle_start to the valid range from 0 to 180 degrees.
//   // If the value is below 0, it becomes 0;
//   // if it is above 180, it becomes 180; otherwise, it stays unchanged.
//   // In the servo sweep, this prevents the requested starting angle from exceeding the servo’s allowed range.
//   angle_start = constrain(angle_start, 0, 180);
//   angle_end = constrain(angle_end, 0, 180);

//   Servo_1_Angle(90);
//   delay(100);
//   std::array<float, 3> distances;
//   distances[READ_CENTER] = Get_Sonar(); // Center
//   angle_start = 90;
//   angle_end = 10;

//   if (angle_start > angle_end)
//   {
//     for (int i = angle_start; i >= angle_end; i -= 5)
//     {
//       Servo_1_Angle(i);
//       delay(10);
//       const float reading = Get_Sonar();
//       if (reading >= 0 && reading != 300)
//       {
//         distances[READ_LEFT] = reading;
//         Serial.printf("Angle: %d, distance: %.2f cm\n", i, reading);
//         break;
//       }
//     }
//   }
//   if (angle_start < angle_end)
//   {
//     for (int i = angle_start; i <= angle_end; i += 5)
//     {
//       Servo_1_Angle(i);
//       delay(10);
//       const float reading = Get_Sonar();
//       if (reading >= 0 && reading != 300)
//       {
//         distances[READ_RIGHT] = reading;
//         Serial.printf("Angle: %d, distance: %.2f cm\n", i, reading);
//         break;
//       }
//     }
//   }
//   return distances;
// }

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
  m1_speed = MOTOR_1_DIRECTION * constrain(m1_speed, MOTOR_SPEED_MIN, MOTOR_SPEED_MAX);
  m2_speed = MOTOR_2_DIRECTION * constrain(m2_speed, MOTOR_SPEED_MIN, MOTOR_SPEED_MAX);
  m3_speed = MOTOR_3_DIRECTION * constrain(m3_speed, MOTOR_SPEED_MIN, MOTOR_SPEED_MAX);
  m4_speed = MOTOR_4_DIRECTION * constrain(m4_speed, MOTOR_SPEED_MIN, MOTOR_SPEED_MAX);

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
int Get_Photosensitive(void)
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
float Get_Sonar(void)
{
  constexpr uint32_t minimum_ping_interval_ms = 60;
  constexpr uint8_t maximum_ping_attempts = 3;
  static uint32_t last_ping_ms = 0;
  static bool has_pinged = false;

  unsigned long pingTime = 0;
  for (uint8_t attempt = 0; attempt < maximum_ping_attempts && pingTime == 0; ++attempt)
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
  }

  float distance;
  if (pingTime != 0)
    distance = (float)pingTime * SOUND_VELOCITY / 2 / 10000; // calculate the distance according to the time
  else
    distance = MAX_DISTANCE;
  return distance; // return the distance value
}
