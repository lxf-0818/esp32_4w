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
 * @author Leon Freimour
 * @date 2026-10-10
 * @version 1.0.0
 */

#include <Arduino.h>
#include <array>
#include <Freenove_WS2812_Lib_for_ESP32.h>
#include <Freenove_4WD_Car_For_ESP32.h>

#define LED_STRIP_DELAY_MS 5
#define TASK_STACK_SIZE 2048
#define LEDS_COUNT 12 // Define the count of WS2812
#define LEDS_PIN 32   // Define the pin number for ESP32
#define CHANNEL 0     // Define the channels that control WS2812

constexpr int SERVO_MIN_ANGLE = 0;
constexpr int SERVO_MAX_ANGLE = 180;
constexpr int SERVO_STEP_DEG = 2;
constexpr uint32_t SERVO_STEP_MS = 40;
constexpr int DRIVE_SPEED = 600;
constexpr int TURN_SPEED = 800;

uint32_t led_strip_delay = LED_STRIP_DELAY_MS;
int current_servo_angle = SERVO_MIN_ANGLE;
int servo_direction = 1;
uint32_t last_servo_step_ms = 0;
TaskHandle_t led_strip_task_handle;
Freenove_ESP32_WS2812 strip = Freenove_ESP32_WS2812(LEDS_COUNT, LEDS_PIN, CHANNEL, TYPE_GRB);

void taskLedStrip(void *pvParameters);
void PCA9685_Setup();
void Motor_Move(int m1_speed, int m2_speed, int m3_speed, int m4_speed);
std::array<float, 3> get_distance(int angle_offset_mode);
void Motor_Turn_Left(int speed, unsigned long duration_ms);
void Motor_Turn_Around_Right(int speed, unsigned long duration_ms);


void setup()
{
  Serial.begin(115200); // Monitor_speed = 115200  (put in platformio.h)
  if (strip.begin())    // Instantiate WS2812 object
  {
    xTaskCreatePinnedToCore(taskLedStrip, "ledStrip", TASK_STACK_SIZE,
                            (uint32_t *)&led_strip_delay, 1,
                            &led_strip_task_handle, 0);
  }
  else
    Serial.printf("WS2812 init failed on GPIO %d. LED task disabled.\n", LEDS_PIN);

  // Moved Ultrasonic_Setup() after "strip.begin()" because strip.began() fails !
  Ultrasonic_Setup();
  PCA9685_Setup();    // PCA9685 chip initializes
  Buzzer_Setup();     // Buzzer initialization function
  Buzzer_Alert(4, 3); // Control the buzzer to sound 3 times, 4 sounds each time
  const auto distance = Servo_Sweep( 0, 180);
  Serial.printf("left %f center %f right %f \n", distance[0],distance[1],distance[2]);

  Serial.println("hello world");
}

void loop()
{
  const auto distance = get_distance(1);                //Get multiple Angle distance data
  Serial.printf("left %f center %f right %f \n", distance[0],distance[1],distance[2]);
  if (distance[READ_CENTER] > OBSTACLE_DISTANCE)        //There is no obstacle within 40cm of the front of the car
  {
    if (distance[READ_RIGHT] < OBSTACLE_DISTANCE_LOW)   //There is an obstacle on the right
      Motor_Move(-DRIVE_SPEED, -DRIVE_SPEED, TURN_SPEED, TURN_SPEED);
    else if (distance[READ_LEFT] < OBSTACLE_DISTANCE_LOW)  //There is an obstacle on the left
      Motor_Move(TURN_SPEED, TURN_SPEED, -DRIVE_SPEED, -DRIVE_SPEED);
    else  //There are no obstacles around
      Motor_Move(DRIVE_SPEED, DRIVE_SPEED, DRIVE_SPEED, DRIVE_SPEED);
    delay(20);
  }
  else                                                   //There is an obstacle ahead
  {
    Motor_Move(0, 0, 0, 0);                              //Stop the car to judge the situation
    auto distance = get_distance(2);
    if (distance[READ_CENTER] < OBSTACLE_DISTANCE_LOW)   //The car got too close to the obstacle
      Motor_Move(-DRIVE_SPEED, -DRIVE_SPEED, -DRIVE_SPEED, -DRIVE_SPEED);            // to reverse m 
    else if (distance[READ_LEFT] < distance[READ_RIGHT]) //There is also an obstacle on the left
      Motor_Move(TURN_SPEED, TURN_SPEED, -TURN_SPEED, -TURN_SPEED);
    else                                                 //There is also an obstacle on the right
      Motor_Move(-TURN_SPEED, -TURN_SPEED, TURN_SPEED, TURN_SPEED);
    delay(200);
  }
}

void taskLedStrip(void *pvParameters)
{
  uint32_t led_strip_delay = *((uint32_t *)pvParameters);
  const TickType_t xDelay = led_strip_delay / portTICK_PERIOD_MS;
  strip.setBrightness(10); // Set the brightness of WS2812

  for (;;)
  {
    for (int j = 0; j < 255; j += 2)
    {
      for (int i = 0; i < LEDS_COUNT; i++)
      {
        strip.setLedColorData(i, strip.Wheel((i * 256 / LEDS_COUNT + j) & 255)); // Set the color of the WS2812
      }
      strip.show(); // Call WS2812 to display colors
      vTaskDelay(xDelay);
    }
  }
}

std::array<float, 3> get_distance(int angle_offset_mode)
{
  const int add_angle = (angle_offset_mode == 1) ? 0 : 30;
  std::array<float, 3> distances;
  // testing
  //  distances[0] = 1; // Left
  //  distances[1] = 2; // Center
  //  distances[2] = 3; // Right

  Servo_2_Angle(90);
  Servo_1_Angle(120 + add_angle);
  delay(100);
  distances[READ_LEFT] = Get_Sonar(); // Left

  Servo_1_Angle(90);
  delay(100);
  distances[READ_CENTER] = Get_Sonar(); // Center

  Servo_1_Angle(60 - add_angle);
  delay(100);
  distances[READ_RIGHT] = Get_Sonar(); // Right

 // Servo_1_Angle(90);

  return distances;
}
