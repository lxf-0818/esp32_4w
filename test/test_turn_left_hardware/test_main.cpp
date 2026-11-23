#include <Arduino.h>
#include <unity.h>

#include "../../src/PCF8574.cpp"
#include "../../src/Freenove_4WD_Car_For_ESP32.cpp"

namespace
{
constexpr int TURN_LEFT_SPEED = 800;
constexpr unsigned long TURN_LEFT_DURATION_MS = 700;
}

void test_turn_left_hardware()
{
  Serial.println("HARDWARE TEST: turning left");
  Serial.println("Lift the wheels or keep the car in a clear area");

  Motor_Turn_Left(TURN_LEFT_SPEED, TURN_LEFT_DURATION_MS);
  Motor_Move(0, 0, 0, 0);

  Serial.println("HARDWARE TEST: left turn complete; motors stopped");
  TEST_PASS_MESSAGE("Turn-left hardware command completed");
}

void setup()
{
  Serial.begin(115200);
  delay(1000);

  PCA9685_Setup();
  Motor_Move(0, 0, 0, 0);

  UNITY_BEGIN();
  RUN_TEST(test_turn_left_hardware);
  UNITY_END();
}

void loop()
{
  Motor_Move(0, 0, 0, 0);
  delay(100);
}
