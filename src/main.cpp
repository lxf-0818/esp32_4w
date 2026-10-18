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
#include <Freenove_WS2812_Lib_for_ESP32.h>
#include "Freenove_4WD_Car_For_ESP32.h"

#define LED_STRIP_DELAY_MS 5
#define TASK_STACK_SIZE 2048
#define LEDS_COUNT 12 // Define the count of WS2812
#define LEDS_PIN 32   // Define the pin number for ESP32
#define CHANNEL 0     // Define the channels that control WS2812

constexpr int SERVO_MIN_ANGLE = 0;
constexpr int SERVO_MAX_ANGLE = 180;
constexpr int SERVO_STEP_DEG = 2;
constexpr uint32_t SERVO_STEP_MS = 40;

uint32_t led_strip_delay = LED_STRIP_DELAY_MS;
int current_servo_angle = SERVO_MIN_ANGLE;
int servo_direction = 1;
uint32_t last_servo_step_ms = 0;
TaskHandle_t led_strip_task_handle;
Freenove_ESP32_WS2812 strip = Freenove_ESP32_WS2812(LEDS_COUNT, LEDS_PIN, CHANNEL, TYPE_GRB);

void taskLedStrip(void *pvParameters);
void PCA9685_Setup();
void Motor_Move(int m1_speed, int m2_speed, int m3_speed, int m4_speed);

void setup()
{
  Serial.begin(115200); // Monitor_speed = 115200  (put in platformio.h)
                        //  Servo_Setup();        // Servo is an i2c device this snip was missing in 01.6_WS2812.cpp example code from Freenova
  PCA9685_Setup();      // PCA9685 chip initializes
  Buzzer_Setup();       // Buzzer initialization function
  Buzzer_Alert(4, 3);   // Control the buzzer to sound 3 times, 4 sounds each time
  

  //Freenove_ESP32_WS2812 strip = Freenove_ESP32_WS2812(LEDS_COUNT, LEDS_PIN, CHANNEL, TYPE_GRB);
  if (strip.begin()) // Instantiate WS2812 object
  {
    strip.setBrightness(10); // Set the brightness of WS2812
    xTaskCreatePinnedToCore(taskLedStrip, "ledStrip", TASK_STACK_SIZE,
                            (uint32_t *)&led_strip_delay, 1,
                            &led_strip_task_handle, 0);
  }
  else
  {
    Serial.printf("WS2812 init failed on GPIO %d. LED task disabled.\n", LEDS_PIN);
  }

  Servo_1_Angle(current_servo_angle);
  Servo_2_Angle(current_servo_angle);
  Serial.println("hello world");
}

void loop()
{
  // Non-blocking timing gate: move the servos every SERVO_STEP_MS milliseconds.
  const uint32_t now = millis();
  if (now - last_servo_step_ms >= SERVO_STEP_MS)
  {
    last_servo_step_ms = now;
    // Advance the target angle in the current sweep direction.
    current_servo_angle += servo_direction * SERVO_STEP_DEG;

    // Bounce at the configured limits to create a continuous back-and-forth sweep.
    if (current_servo_angle >= SERVO_MAX_ANGLE)
    {
      current_servo_angle = SERVO_MAX_ANGLE;
      servo_direction = -1;
    }
    else if (current_servo_angle <= SERVO_MIN_ANGLE)
    {
      current_servo_angle = SERVO_MIN_ANGLE;
      servo_direction = 1;
    }

    // Apply the same target angle to both steering servos.
    // Servo_1_Angle(current_servo_angle);
    // Servo_2_Angle(current_servo_angle);

    Motor_Move(1000, 1000, 1000, 1000);
    Motor_Move(0, 0, 0, 0); // stop
  }
}

void taskLedStrip(void *pvParameters)
{
  uint32_t led_strip_delay = *((uint32_t *)pvParameters);
  const TickType_t xDelay = led_strip_delay / portTICK_PERIOD_MS;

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
