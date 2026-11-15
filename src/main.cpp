/**
 * @file main.cpp
 * @brief ESP32-based 4WD Robot Car with WS2812 LED Strip Control
 *
 * @description
 * Main control program for a Freenove 4WD robot car built on the ESP32 microcontroller.
 * Features include:
 * - Dual servo control for directional movement/steering
 * - WS2812 RGB LED strip (12 LEDs) with rainbow color animation
 * - Asynchronous LED task management using FreeRTOS
 * - Serial communication at 115200 baud for debugging
 *
 * @hardware
 * - Microcontroller: ESP32
 * - Servos: 2 servos controlled via I2C (angles 0-90 degrees)
 * - LEDs: 12x WS2812 RGB LEDs on GPIO 32
 * - Serial: USB/UART at 115200 baud
 *
 * @tasks
 * - Main loop: Servo control with 1-second cycle (0° → 90°)
 * - ledStrip (core 0): Async LED animation task (~5ms update rate)
 *
 * @author Leon Rosenfeild
 * @date 2026-10-10
 * @version 1.0.0
 */

#include <Arduino.h>
#include <array>
#include <atomic>
#include <Freenove_WS2812_Lib_for_ESP32.h>
#include <Freenove_4WD_Car_For_ESP32.h>
#include <Freenove_IR_Lib_for_ESP32.h>
#include "backup_test_distances.h"
#define RECV_PIN 0 // Infrared receiving pin

#define LED_STRIP_DELAY_MS 5
#define TASK_STACK_SIZE 2048
#define LEDS_COUNT 12 // Define the count of WS2812
#define LEDS_PIN 32   // Define the pin number for ESP32
#define CHANNEL 0     // Define the channels that control WS2812

constexpr uint32_t TURN_SIGNAL_BLINK_MS = 250;
constexpr int TURN_SIGNAL_NONE = 0;
constexpr int TURN_SIGNAL_LEFT = -1;
constexpr int TURN_SIGNAL_RIGHT = 1;
constexpr int SERVO_MIN_ANGLE = 0;
constexpr int SERVO_MAX_ANGLE = 180;
constexpr int SERVO_STEP_DEG = 2;
constexpr uint32_t SERVO_STEP_MS = 40;
constexpr int DRIVE_SPEED = 600;
constexpr int TURN_SPEED = 800;
constexpr uint32_t TURN_90_MS = 200;
constexpr int MOTOR_SPEED = 1000;

SemaphoreHandle_t xMutex_IR;

// declares a global, thread-safe Boolean flag initialized to false. IR task sets the flag when manual override is active.
// The autonomous driving loop and LED task read it to decide whether to pause autonomous control and show
// the override indicator. std::atomic makes those reads and writes safe across
// tasks without needing a mutex just to access the flag.
std::atomic<bool> ir_override_active{false};
std::atomic<int> turn_signal_direction{TURN_SIGNAL_NONE};

uint32_t led_strip_delay = LED_STRIP_DELAY_MS;
uint32_t ir_task_delay = LED_STRIP_DELAY_MS;
int current_servo_angle = SERVO_MIN_ANGLE;
int servo_direction = 1;
uint32_t last_servo_step_ms = 0;
TaskHandle_t led_strip_task_handle, ir_task_handle;
Freenove_ESP32_WS2812 strip = Freenove_ESP32_WS2812(LEDS_COUNT, LEDS_PIN, CHANNEL, TYPE_GRB);
Freenove_ESP32_IR_Recv ir_recv(RECV_PIN); // Create a class object used to receive class

void taskLedStrip(void *pvParameters);
void handleControl(unsigned long value);
void irTask(void *pvParameters);
void PCA9685_Setup();
void Motor_Move(int m1_speed, int m2_speed, int m3_speed, int m4_speed);
bool setAutonomousServoAngles(float angle, bool set_second_servo = false);
bool moveIfAutonomous(int m1_speed, int m2_speed, int m3_speed, int m4_speed);
std::array<float, 3> get_distance(int angle_offset_mode);

void setup()
{
  Serial.begin(115200); // Monitor_speed = 115200  (put in platformio.h)

  xMutex_IR = xSemaphoreCreateMutex();
  if (xMutex_IR == NULL)
  {
    Serial.println("Mutex IR can not be created");
  }
  if (strip.begin()) // Instantiate WS2812 object
  {
    xTaskCreatePinnedToCore(taskLedStrip, "ledStrip", TASK_STACK_SIZE,
                            (uint32_t *)&led_strip_delay, tskIDLE_PRIORITY,
                            &led_strip_task_handle, 0);

    xTaskCreatePinnedToCore(irTask, "irTask", TASK_STACK_SIZE * 2,
                            (uint32_t *)&ir_task_delay, configMAX_PRIORITIES - 1,
                            &ir_task_handle, 0);
  }
  else
    Serial.printf("WS2812 init failed on GPIO %d. LED task disabled.\n", LEDS_PIN);

  // Moved Ultrasonic_Setup() after "strip.begin()" because strip.began() fails !
  Ultrasonic_Setup();
  PCA9685_Setup();    // PCA9685 chip initializes
  Buzzer_Setup();     // Buzzer initialization function
  Buzzer_Alert(4, 3); // Control the buzzer to sound 3 times, 4 sounds each time

  Serial.println("hello world");
}

/**
 * @brief Runs the autonomous obstacle-avoidance control loop.
 *
 * Pauses while manual IR control is active, scans surrounding distances, and
 * drives forward or maneuvers around obstacles based on the sonar readings.
 */
void loop()
{
  if (ir_override_active.load())
  {
    vTaskDelay(pdMS_TO_TICKS(10));
    return;
  }

  //  const auto distance = get_distance(1);                    // Get multiple Angle distance data
  const auto distance = Servo_Sweep();
  if (distance[READ_CENTER] > OBSTACLE_DISTANCE) // There is no obstacle within 40cm of the front of the car
  {
    if (distance[READ_RIGHT] < OBSTACLE_DISTANCE_LOW) // There is an obstacle on the right
    {
      moveIfAutonomous(-DRIVE_SPEED, -DRIVE_SPEED, TURN_SPEED, TURN_SPEED);
      //  delay(TURN_90_MS);
      moveIfAutonomous(0, 0, 0, 0);
    }
    else if (distance[READ_LEFT] < OBSTACLE_DISTANCE_LOW) // There is an obstacle on the left
    {
      moveIfAutonomous(TURN_SPEED, TURN_SPEED, -DRIVE_SPEED, -DRIVE_SPEED);
      //    delay(TURN_90_MS);
      moveIfAutonomous(0, 0, 0, 0);
    }
    else // There are no obstacles around
      moveIfAutonomous(DRIVE_SPEED, DRIVE_SPEED, DRIVE_SPEED, DRIVE_SPEED);
    delay(10);
  }
  else // There is an obstacle ahead
  {
    if (!moveIfAutonomous(0, 0, 0, 0))
      return;
    auto distance = Servo_Sweep();
    if (ir_override_active.load())
      return;

    if (distance[READ_CENTER] < OBSTACLE_DISTANCE)
    {
      Buzzer_Alert(1, 1);
      moveIfAutonomous(-DRIVE_SPEED, -DRIVE_SPEED, -DRIVE_SPEED, -DRIVE_SPEED); // to reverse
    } // The car got too close to the obstacle
    else if (distance[READ_LEFT] < distance[READ_RIGHT])
    { // There is also an obstacle on the left
      moveIfAutonomous(MOTOR_SPEED, MOTOR_SPEED, -MOTOR_SPEED, -MOTOR_SPEED);
      delay(800);
      moveIfAutonomous(0, 0, 0, 0);
    // Buzzer_Alert(2, 2);
    }

    else // There is also an obstacle on the right
    {
      moveIfAutonomous(MOTOR_SPEED, MOTOR_SPEED, -MOTOR_SPEED, -MOTOR_SPEED); // Turn right
      delay(800);
      moveIfAutonomous(0, 0, 0, 0);
    //  Buzzer_Alert(3, 3);
    }
    delay(10);
  }
}

void taskLedStrip(void *pvParameters)
{
  uint32_t led_strip_delay = *((uint32_t *)pvParameters);
  const TickType_t xDelay = led_strip_delay / portTICK_PERIOD_MS;
  strip.setBrightness(10); // Set the brightness of WS2812
  uint8_t j = 0;
  bool was_override_active = false;
  bool was_turn_signal_active = false;

  for (;;)
  {
    const bool override_active = ir_override_active.load();
    const int turn_direction = turn_signal_direction.load();
    if (turn_direction != TURN_SIGNAL_NONE)
    {
      const bool blink_on = (millis() / TURN_SIGNAL_BLINK_MS) % 2 == 0;
      for (int i = 0; i < LEDS_COUNT; i++)
      {
        const bool in_range = i >= 0 && i < 3;
        strip.setLedColorData(i, in_range && blink_on ? 0xFF8000 : 0);
      }
      strip.show();
    }
    else if (override_active)
    {
      for (int i = 0; i < LEDS_COUNT; i++)
        strip.setLedColorData(i, 0xFF0000);

      if (!was_override_active || was_turn_signal_active)
        strip.show();
    }
    else
    {
      for (int i = 0; i < LEDS_COUNT; i++)
        strip.setLedColorData(i, strip.Wheel((i * 256 / LEDS_COUNT + j) & 255));

      strip.show();
      j += 2;
    }

    was_override_active = override_active;
    was_turn_signal_active = turn_direction != TURN_SIGNAL_NONE;
    vTaskDelay(xDelay);
  }
}

void irTask(void *pvParameters)
{
  // Poll the IR receiver and dispatch NEC commands every 5 ms.
  for (;;)
  {
    ir_recv.task();
    if (ir_recv.nec_available())
    {
      handleControl(ir_recv.data());
    }
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

std::array<float, 3> get_distance(int angle_offset_mode)
{
  const int add_angle = (angle_offset_mode == 1) ? 0 : 30;
  std::array<float, 3> distances = {};
  // testing
  //  distances[0] = 1; // Left
  //  distances[1] = 2; // Center
  //  distances[2] = 3; // Right

  if (!setAutonomousServoAngles(90) || ir_override_active.load())
    return distances;
  delay(200);
  distances[READ_CENTER] = Get_Sonar(); // Center
  if (distances[READ_CENTER] < OBSTACLE_DISTANCE_LOW)
    moveIfAutonomous(0, 0, 0, 0);
  Serial.printf("center %f ", distances[READ_CENTER]);

  if (!setAutonomousServoAngles(150 + add_angle, true))
    return distances;
  delay(200);
  distances[READ_LEFT] = Get_Sonar(); // Left
  if (distances[READ_LEFT] < OBSTACLE_DISTANCE_LOW)
    moveIfAutonomous(0, 0, 0, 0);
  Serial.printf("left %f ", distances[READ_LEFT]);

  if (!setAutonomousServoAngles(30 - add_angle) || ir_override_active.load())
    return distances;
  delay(200);
  distances[READ_RIGHT] = Get_Sonar(); // Right
  if (distances[READ_LEFT] < OBSTACLE_DISTANCE_LOW)
    moveIfAutonomous(0, 0, 0, 0);
  Serial.printf("right %f \n", distances[READ_RIGHT]);

  setAutonomousServoAngles(90);
  return distances;
}

bool setAutonomousServoAngles(float angle, bool set_second_servo)
{
  if (ir_override_active.load())
    return false;

  if (xSemaphoreTake(xMutex_IR, pdMS_TO_TICKS(1000)) != pdTRUE)
  {
    Serial.println("Autonomous control timed out waiting for IR mutex");
    return false;
  }

  const bool should_continue = !ir_override_active.load();
  if (should_continue)
  {
    if (set_second_servo)
      Servo_2_Angle(90);
    Servo_1_Angle(angle);
  }
  xSemaphoreGive(xMutex_IR);
  return should_continue;
}

bool moveIfAutonomous(int m1_speed, int m2_speed, int m3_speed, int m4_speed)
{
  if (xSemaphoreTake(xMutex_IR, pdMS_TO_TICKS(1000)) != pdTRUE)
  {
    Serial.println("Autonomous control timed out waiting for IR mutex");
    return false;
  }

  const bool should_continue = !ir_override_active.load();
  if (should_continue)
    Motor_Move(m1_speed, m2_speed, m3_speed, m4_speed);

  xSemaphoreGive(xMutex_IR);
  return should_continue;
}

void handleControl(unsigned long value)
{
  constexpr int MOTOR_SPEED = 1000;
  // Handle the commands
  Serial.printf("IR Code:  %#x\r\n", value);

  switch (value)
  {
  case 0xFF6897: // Receive the number '0'
    ir_override_active.store(true);
    if (xSemaphoreTake(xMutex_IR, pdMS_TO_TICKS(1000)) != pdTRUE)
    {
      Serial.println("IR stop command timed out waiting for motor mutex");
      return;
    }
    Motor_Move(0, 0, 0, 0);
    ir_override_active.store(false);
    xSemaphoreGive(xMutex_IR);
    break;
  case 0xFF02FD: // Receive the number '+'
    ir_override_active.store(true);
    Serial.printf("motor move\n");
    if (xSemaphoreTake(xMutex_IR, pdMS_TO_TICKS(1000)) != pdTRUE)
    {
      Serial.println("IR move command timed out waiting for motor mutex");
      return;
    }
    Motor_Move(MOTOR_SPEED, MOTOR_SPEED, MOTOR_SPEED, MOTOR_SPEED); // Go forward
    delay(100);
    Motor_Move(0, 0, 0, 0);
    xSemaphoreGive(xMutex_IR);
    break;
  case 0xFF9867: // Receive the number '-'
    ir_override_active.store(true);
    Serial.printf("motor backup\n");
    if (xSemaphoreTake(xMutex_IR, pdMS_TO_TICKS(1000)) != pdTRUE)
    {
      Serial.println("IR backup command timed out waiting for motor mutex");
      return;
    }
    Motor_Move(-MOTOR_SPEED, -MOTOR_SPEED, -MOTOR_SPEED, -MOTOR_SPEED); // Back up
    delay(100);
    Motor_Move(0, 0, 0, 0);
    xSemaphoreGive(xMutex_IR);
    break;
  case 0xFFE01F: // Receive the number '|<<'
    ir_override_active.store(true);
    Serial.printf("turn left\n");
    if (xSemaphoreTake(xMutex_IR, pdMS_TO_TICKS(1000)) != pdTRUE)
    {
      Serial.println("IR turn right timed out waiting for motor mutex");
      return;
    }
    turn_signal_direction.store(TURN_SIGNAL_LEFT);
    Motor_Move(-MOTOR_SPEED, -MOTOR_SPEED, MOTOR_SPEED, MOTOR_SPEED); // Turn left
    delay(800);
    Motor_Move(0, 0, 0, 0);
    turn_signal_direction.store(TURN_SIGNAL_NONE);
    xSemaphoreGive(xMutex_IR);
    break;
  case 0xFF906F: // Receive the number '>>|'
    ir_override_active.store(true);
    Serial.printf("turn right\n");
    if (xSemaphoreTake(xMutex_IR, pdMS_TO_TICKS(1000)) != pdTRUE)
    {
      Serial.println("IR turn right timed out waiting for motor mutex");
      return;
    }
    turn_signal_direction.store(TURN_SIGNAL_RIGHT);
    Motor_Move(MOTOR_SPEED, MOTOR_SPEED, -MOTOR_SPEED, -MOTOR_SPEED); // Turn right
    delay(800);
    Motor_Move(0, 0, 0, 0);
    turn_signal_direction.store(TURN_SIGNAL_NONE);
    xSemaphoreGive(xMutex_IR);
    break;
  case 0xffa25d: // // Receive the number "power" reboot
    ESP.restart();
    break;

  case 0xff42bd: // Receive the number 7
    Servo_1_Angle(0);
    Serial.println("setting servo 0 degress");
    break;
  case 0xff4ab5: // Receive the number 8
    Servo_1_Angle(90);
    Serial.println("setting servo 90 degress");
    break;
  case 0xff52ad: // Receive the number 9
    Serial.println("setting servo 180 degress");
    Servo_1_Angle(180);
    break;
  case 0xffffffff: // NEC repeat frame; keep the current manual command.
    break;
  default:
    break;
  }
}
