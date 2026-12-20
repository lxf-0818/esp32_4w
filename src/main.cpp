/**
 * @file main.cpp
 * @brief ESP32-based 4WD Robot Car with WS2812 LED Strip Control
 *
 * @description
 * Main control program for an ESP32-based Freenove 4WD robot car. It provides
 * autonomous obstacle avoidance, IR remote control, WS2812 status lighting,
 * and queued buzzer alerts.
 *
 * @hardware
 * - Microcontroller: ESP32
 * - Servos: 2 servos controlled via I2C (angles 0-180 degrees)
 * - LEDs: 12x WS2812 RGB LEDs on GPIO 32
 * - Serial: USB/UART at 115200 baud
 *
 * @tasks
 * - Main loop: Scans for obstacles and controls the motors.
 * - ledStrip: Shows solid red when IR override is active and the motors are
 *   commanded stopped, blinking red for a nonzero IR motor command, and
 *   otherwise turn signals, brake lights, or the default rainbow animation.
 * - irTask: Polls the IR receiver and handles remote commands.
 * - buzzer: Plays queued buzzer alerts.
 *
 * @author Leon Rosenfeild
 * @date 2026-10-10
 * @version 1.0.0
 */

#include <Arduino.h>
#include <array>
#include <atomic>
#include <string>
#include <Freenove_WS2812_Lib_for_ESP32.h>
#include <Freenove_4WD_Car_For_ESP32.h>
#include <Freenove_IR_Lib_for_ESP32.h>
#include "backup_test_distances.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <PCF8574.h>
#include <ArduinoJson.h>
#include <Adafruit_SSD1306.h>
#include "drive_decision.h"
#include "camera_pins.h"

#define RECV_PIN 0 // Infrared receiving pin
// #define POST_DST
#define USE_MYSQL_DISTANCE_STEERING 0
#ifndef DISTANCE_API_KEY
#define DISTANCE_API_KEY "foo"
#endif
#define LED_STRIP_DELAY_MS 5
#define TASK_STACK_SIZE 2048
#define LEDS_COUNT 12        // Define the count of WS2812
#define LEDS_PIN 32          // Define the pin number for ESP32
#define CHANNEL 0            // Define the channels that control WS2812
#define PCF8574_ADDRESS 0x20 // Tracking module IIC address
#define PCF8574_SDA 13       // Define the SDA pin number
#define PCF8574_SCL 14       // Define the SCL pin number
#define SCREEN_WIDTH 128     // OLED display width, in pixels
#define SCREEN_HEIGHT 64     // OLED display height, in pixels
#define SSD_ADDR 0x3c
#define STOP 0

#define REG_TEST

// global vars
constexpr uint32_t TURN_SIGNAL_BLINK_MS = 250;
constexpr int TURN_SIGNAL_NONE = 0;
constexpr int TURN_SIGNAL_LEFT = -1;
constexpr int TURN_SIGNAL_RIGHT = 1;
constexpr int SERVO_MIN_ANGLE = 0;
constexpr int SERVO_MAX_ANGLE = 180;
constexpr int SERVO_STEP_DEG = 2;
constexpr uint32_t SERVO_STEP_MS = 40;
constexpr int HW_DRIVE_SPEED = 2000;
constexpr int CITY_DRIVE_SPEED = 1000;
constexpr int DRIVE_SPEED = 1000;
constexpr int HW_TURN_SPEED = 1000;
constexpr int TURN_SPEED = 600;
constexpr uint32_t IR_RELEASE_TIMEOUT_MS = 250;
#ifdef REGRESS_TEST
constexpr uint32_t TURN_90_MS = 400;
#else
constexpr uint32_t TURN_90_MS = 200;
#endif
constexpr uint32_t REVERSE_DURATION_MS = 700;
constexpr int MOTOR_SPEED = 2000;
constexpr UBaseType_t BUZZER_ALERT_QUEUE_LENGTH = 4;
constexpr uint32_t MYSQL_DISTANCE_POLL_MS = 500;
bool ssd_available = false;
SemaphoreHandle_t xMutex_IR;
QueueHandle_t buzzer_alert_queue = nullptr;
extern std::atomic<bool> turnBreakLights;
void Track_Setup();
uint32_t led_strip_delay = LED_STRIP_DELAY_MS;
uint32_t ir_task_delay = LED_STRIP_DELAY_MS;
int current_servo_angle = SERVO_MIN_ANGLE;
int servo_direction = 1;
uint32_t last_servo_step_ms = 0;
TaskHandle_t led_strip_task_handle, ir_task_handle;
TaskHandle_t buzzer_task_handle;
TaskHandle_t emergency_stop_task_handle = nullptr;
Freenove_ESP32_WS2812 strip = Freenove_ESP32_WS2812(LEDS_COUNT, LEDS_PIN, CHANNEL, TYPE_GRB);
Freenove_ESP32_IR_Recv ir_recv(RECV_PIN); // Create a class object used to receive class
int photosensitive_init_value = 0;
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

// declares a global, thread-safe Boolean flag initialized to false. IR task sets the flag when manual override is active.
// The autonomous driving loop and LED task read it to decide whether to pause autonomous control and show
// the override indicator. std::atomic makes those reads and writes safe across
// tasks without needing a mutex just to access the flag.
std::atomic<bool> ir_override_active{false};
std::atomic<bool> servo_override_active{false};
std::atomic<bool> replay_from_start_requested{false};
std::atomic<int> turn_signal_direction{TURN_SIGNAL_NONE};
std::atomic<int> ir_motor_speed{HW_DRIVE_SPEED};
bool ir_reverse_active = false;
uint32_t ir_reverse_last_signal_ms = 0;

/**
 * @brief Describes a buzzer pattern queued for the buzzer task.
 */
struct BuzzerAlertRequest
{
  int beat;
  int rebeat;
};
struct DistanceScanResult
{
  std::array<float, 3> distances;
  int attempts;
  int pingFailed;
  bool valid;
};
float distance[3];
int get_Photosensitive(void);
void taskLedStrip(void *pvParameters);
void taskBuzzer(void *pvParameters);
void requestBuzzerAlert(int beat, int rebeat);
void handleControl(unsigned long value);
void irTask(void *pvParameters);
bool stopIRReverse();
void taskEmergencyStop(void *pvParameters);
void PCA9685_Setup();
void Photosensitive_Setup(void);
void Motor_Move(int m1_speed, int m2_speed, int m3_speed, int m4_speed);
bool setAutonomousServoAngles(float angle, bool set_second_servo = false);
bool moveIfAutonomous(int m1_speed, int m2_speed, int m3_speed, int m4_speed);
void turn(int direction);
bool postDistanceReadings(const std::array<float, 3> &distances,
                          std::string extra = "", int fails = 0);
String performHttpGet(const char *url);
bool getMysqlDistances(std::array<float, 3> &distances, uint64_t &last_read_id);
void runMysqlDistanceSteering();
void applyDistanceSteering(const std::array<float, 3> &distance);
void performAutonomousTurn(int signal_direction, int m1_speed, int m2_speed,
                           int m3_speed, int m4_speed, int alert_beat,
                           bool manual_override = false);
int get_Photosensitive(void);
std::array<float, 3> Servo_Sweep();
bool readDistancefromMySQL(std::array<float, 3> &distances);
void ClientConnected();
DistanceScanResult get_distance_new(int car_mode, bool regressTest = false);

std::array<float, 3> get_distance(int angle_offset_mode);
#define WIFI_STA WIFI_MODE_STA
void WiFi_Setup_STA(void);
void photosensitive();
void flashSSD(const std::array<float, 3> &distance);
bool checkSSD();
float get_Sonar();

HTTPClient http;
WiFiServer server_Cmd(4000);
WiFiClient command_client;

#define PHOTOSENSITIVE_PIN 33         // Define the pins that ESP32 reads photosensitive
int photosensitiveADC;                // Defines a variable to store ADC values
int photosensitive_sensitivity = 100; // Set the sensitivity of the photosensitive resistor trolley

/**
 * @brief Initializes hardware, starts application tasks, and connects to Wi-Fi.
 *
 * Creates the IR mutex, initializes the LED strip and sensors, starts the
 * buzzer task when its queue is available, and configures the station
 * connection.
 */
void setup()
{
  Serial.begin(115200); // Monitor_speed = 115200  (put in platformio.h)
  pinMode(LED_BUILTIN, OUTPUT);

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
  }
  else
    Serial.printf("WS2812 init failed on GPIO %d. LED task disabled.\n", LEDS_PIN);

  if (xTaskCreatePinnedToCore(irTask, "irTask", TASK_STACK_SIZE * 2,
                              (uint32_t *)&ir_task_delay, configMAX_PRIORITIES - 1,
                              &ir_task_handle, 0) != pdPASS)
  {
    ir_task_handle = nullptr;
    Serial.println("IR task creation failed; remote control unavailable");
  }
  if (xTaskCreate(taskEmergencyStop, "emergencyStop", TASK_STACK_SIZE, nullptr,
                  configMAX_PRIORITIES - 1, &emergency_stop_task_handle) == pdPASS)
  {
    if (motorEmergencyStopLatched.load(std::memory_order_relaxed))
      xTaskNotifyGive(emergency_stop_task_handle);
  }
  else
  {
    emergency_stop_task_handle = nullptr;
    Serial.println("Emergency stop task creation failed; software stop unavailable");
  }
  // Moved Ultrasonic_Setup() after "strip.begin()" because strip.began() fails !
  Ultrasonic_Setup();
  PCA9685_Setup(); // Motor PCA9685 chip initializes

  Track_Setup(); // Trace module initialization

  Photosensitive_Setup();
  photosensitive_init_value = get_Photosensitive();

  Buzzer_Setup(); // Buzzer initialization function
  buzzer_alert_queue = xQueueCreate(BUZZER_ALERT_QUEUE_LENGTH, sizeof(BuzzerAlertRequest));
  if (buzzer_alert_queue == nullptr)
  {
    Serial.println("Buzzer alert queue creation failed");
  }
  else if (xTaskCreate(taskBuzzer, "buzzer", TASK_STACK_SIZE, nullptr,
                       tskIDLE_PRIORITY + 1, &buzzer_task_handle) != pdPASS)
  {
    Serial.println("Buzzer task creation failed");
    vQueueDelete(buzzer_alert_queue);
    buzzer_alert_queue = nullptr;
  }
  else
    requestBuzzerAlert(1, 1);

  WiFi_Setup_STA();

  ssd_available = checkSSD();
  ir_override_active.store(true); // park mode
#ifndef REG_TEST
  if (get_Sonar(1).distance < START_SERVO_SCAN)
    servo_override_active.store(true);
  else
    servo_override_active.store(false);

  Serial.printf("servo override %s\n", servo_override_active.load() ? "true" : "false");
#else
  Serial.printf("Regression Test \n");
#endif
#if DISABLE_MOTORS
  Serial.println("Motor Disabled");
#endif
  Serial.println("hello world");
  Servo_2_Angle(80);
}
void loop()
{
  //  ClientConnected();

#ifdef REG_TEST
  bool reg_test = 1;
#else
  bool reg_test = 0;
#define POST_DST
#endif

  std::string msg;
  if (ir_override_active.load())
  {
    vTaskDelay(pdMS_TO_TICKS(10));
    return;
  }
  const int drive_speed = ir_motor_speed.load();
  const int turn_speed = drive_speed - 1000;
  const int slowDown_speed = drive_speed; //- 1000;

  const auto distance_result = get_distance_new(1, reg_test);
  if (!distance_result.valid)
    return;

  const auto &distance = distance_result.distances;
  const auto &attempts = distance_result.attempts;
  const auto &failedAttempts = distance_result.pingFailed;
  // only the center is measured  when distance > 100cm
  if (distance[READ_CENTER] > OBSTACLE_DISTANCE) // There is no obstacle within 60cm of the front of the car
  {
    msg = "1:clear"; // There are no obstacles around
    if (!moveIfAutonomous(drive_speed, drive_speed, drive_speed, drive_speed))
      return;

#ifdef POST_DST
    postDistanceReadings(std::array<float, 3>{{distance[READ_LEFT], distance[READ_CENTER], distance[READ_RIGHT]}},
                         msg, failedAttempts);
#else
    Serial.printf("%s\n", msg.c_str());
#endif
    delay(20);
  }
  Motor_Move(STOP, STOP, STOP, STOP); // to judge the situation

  const auto distance_wide_result = reg_test ? distance_result : get_distance_new(2, reg_test);
  const auto &distance_wide = distance_wide_result.distances;
  if (distance_wide[1] < OBSTACLE_DISTANCE_LOW) // The car got too close to the obstacle
  {
    msg = "2:too close to the obstacle";
    if (!moveIfAutonomous(-slowDown_speed, -slowDown_speed, -slowDown_speed, -slowDown_speed))
      return;
  }
  else if (distance_wide[READ_LEFT] < distance_wide[READ_RIGHT]) // && distance_wide[READ_LEFT] < OBSTACLE_DISTANCE)
  {
    msg = "2: obstacle on the left";
    if (!moveIfAutonomous(slowDown_speed, slowDown_speed, -slowDown_speed, -slowDown_speed))
      return;
    //  performAutonomousTurn(TURN_SIGNAL_RIGHT, -slowDown_speed, -slowDown_speed, slowDown_speed, slowDown_speed, 4);
  }
  else if (distance_wide[READ_LEFT] >= distance_wide[READ_RIGHT]) // && distance_wide[READ_RIGHT] < OBSTACLE_DISTANCE)
  {
    msg = "2: obstacle on the right";
    if (!moveIfAutonomous(-slowDown_speed, -slowDown_speed, slowDown_speed, slowDown_speed))
      return;
    // performAutonomousTurn(TURN_SIGNAL_LEFT, slowDown_speed, slowDown_speed, -slowDown_speed, -slowDown_speed, 3);
  }
  else
  {
    msg = "2:clear"; // There are no obstacles around
    if (!moveIfAutonomous(slowDown_speed, slowDown_speed, slowDown_speed, slowDown_speed))
      return;
  }

#ifdef POST_DST
  postDistanceReadings(std::array<float,
                                  3>{{distance_wide[READ_LEFT],
                                      distance_wide[READ_CENTER], distance_wide[READ_RIGHT]}},
                       msg, failedAttempts);
#else
  Serial.printf("%s\n", msg.c_str());
#endif
  delay(200);
}


void loop_save()
{

  if (ir_override_active.load())
  {
    vTaskDelay(pdMS_TO_TICKS(10));
    return;
  }

#if USE_MYSQL_DISTANCE_STEERING
  runMysqlDistanceSteering();
  vTaskDelay(pdMS_TO_TICKS(10));
  return;
#else
#ifndef REGRESS_TEST
  // const auto distance = Servo_Sweep();
  const auto distance = get_distance(1);
#else
  std::array<float, 3> distance = {};
  if (!readDistancefromMySQL(distance))
  {
    vTaskDelay(pdMS_TO_TICKS(10));
    return;
  }
#endif
#ifdef POST_DST
  postDistanceReadings(distance);
#endif

  switch (drive::decide_clear_path(distance, OBSTACLE_DISTANCE,
                                   OBSTACLE_DISTANCE_LOW))
  {
  case drive::ClearPathAction::avoid_right:
    performAutonomousTurn(TURN_SIGNAL_LEFT, -DRIVE_SPEED, -DRIVE_SPEED,
                          TURN_SPEED, TURN_SPEED, 3);
    break;

  case drive::ClearPathAction::avoid_left:
    performAutonomousTurn(TURN_SIGNAL_RIGHT, TURN_SPEED, TURN_SPEED,
                          -DRIVE_SPEED, -DRIVE_SPEED, 4);
    break;

  case drive::ClearPathAction::forward:
    moveIfAutonomous(DRIVE_SPEED, DRIVE_SPEED, DRIVE_SPEED, DRIVE_SPEED);
    break;

  case drive::ClearPathAction::obstacle_ahead:
  {
    if (!moveIfAutonomous(0, 0, 0, 0)) // STOP to judge distance
      return;
#ifdef REGRESS_TEST
    const auto judged_distance = distance;
#else
    // const auto judged_distance = Servo_Sweep();
    const auto judged_distance = get_distance(2);

#endif
#ifdef POST_DST
    postDistanceReadings(judged_distance);
#endif
    if (ir_override_active.load())
      return;

    switch (drive::decide_obstacle(judged_distance, OBSTACLE_DISTANCE_LOW))
    {
    case drive::ObstacleAction::reverse:
      requestBuzzerAlert(1, 1);
      if (moveIfAutonomous(-DRIVE_SPEED, -DRIVE_SPEED, -DRIVE_SPEED, -DRIVE_SPEED))
      {
        delay(REVERSE_DURATION_MS);
        moveIfAutonomous(0, 0, 0, 0);
      }
      break;

    case drive::ObstacleAction::obstacle_left:
      performAutonomousTurn(TURN_SIGNAL_LEFT, MOTOR_SPEED, MOTOR_SPEED,
                            -MOTOR_SPEED, -MOTOR_SPEED, 2);
      break;

    case drive::ObstacleAction::obstacle_right:
      performAutonomousTurn(TURN_SIGNAL_RIGHT, -MOTOR_SPEED, -MOTOR_SPEED,
                            MOTOR_SPEED, MOTOR_SPEED, 3);
      break;

    case drive::ObstacleAction::hold:
      break;
    }
    break;
  }
  }
  photosensitiveADC = analogRead(PHOTOSENSITIVE_PIN); // Read the photosensitive resistance value
  delay(10);
#endif
}
//
/**
 * @brief Updates the WS2812 status indicators and idle animation.
 *
 * IR override indication takes priority: the strip is solid red while the
 * motors are stopped and blinks red while they are moving. Otherwise, the task
 * briefly flashes all LEDs red on a failed sonar ping, then displays turn
 * signals with rear brake lights or the default rainbow animation.
 *
 * @param pvParameters Pointer to the LED task delay in milliseconds.
 */
void taskLedStrip(void *pvParameters)
{
  uint32_t led_strip_delay = *((uint32_t *)pvParameters);
  const TickType_t xDelay = led_strip_delay / portTICK_PERIOD_MS;
  strip.setBrightness(10); // Set the brightness of WS2812
  uint8_t j = 0;
  bool was_override_active = false;
  bool was_override_blink_on = false;
  bool was_override_stopped = false;
  bool was_sonar_flash_active = false;
  uint32_t sonar_flash_started_ms = 0;
  constexpr uint32_t SONAR_FAILURE_FLASH_MS = 500;

  for (;;)
  {
    if (sonarPingFailureFlashRequested.exchange(false))
    {
      sonar_flash_started_ms = millis();
      was_sonar_flash_active = true;
    }
    const bool sonar_flash_ended = was_sonar_flash_active &&
                                   millis() - sonar_flash_started_ms >= SONAR_FAILURE_FLASH_MS;
    if (sonar_flash_ended)
      was_sonar_flash_active = false;

    const bool override_active = ir_override_active.load();
    const int turn_direction = turn_signal_direction.load();
    if (was_sonar_flash_active)
    {
      for (int i = 0; i < LEDS_COUNT; i++)
        strip.setLedColorData(i, 0xFF0000);
      strip.show();
    }
    else if (override_active)
    {
      const bool motors_stopped = turnBreakLights.load();
      const bool blink_on = (millis() / TURN_SIGNAL_BLINK_MS) % 2 == 0;
      const uint32_t color = motors_stopped || blink_on ? 0xFF0000 : 0;
      for (int i = 0; i < LEDS_COUNT; i++)
        strip.setLedColorData(i, color);

      if (!was_override_active || motors_stopped != was_override_stopped ||
          (!motors_stopped && blink_on != was_override_blink_on) ||
          sonar_flash_ended)
        strip.show();
      was_override_blink_on = blink_on;
      was_override_stopped = motors_stopped;
    }
    else if (turn_direction == TURN_SIGNAL_LEFT || turn_direction == TURN_SIGNAL_RIGHT)
    {
      const bool blink_on = (millis() / TURN_SIGNAL_BLINK_MS) % 2 == 0;
      const bool brake_lights_active = turnBreakLights.load();
      for (int i = 0; i < LEDS_COUNT; i++)
      {
        // For left signal, LEDs 0-2 and 9-11 blink; for right, LEDs 3-8 blink.
        const bool in_range = (turn_direction == TURN_SIGNAL_LEFT)
                                  ? (i < 3 || i >= 9)
                                  : (i >= 3 && i < 9);
        const uint32_t color = brake_lights_active && i >= 6
                                   ? 0xFF0000
                                   : (in_range && blink_on ? 0xFF8000 : 0);
        strip.setLedColorData(i, color);
      }
      strip.show();
    }
    else
    {
      const bool brake_lights_active = turnBreakLights.load();
      for (int i = 0; i < LEDS_COUNT; i++)
      {
        const uint32_t color = brake_lights_active && i >= 6
                                   ? 0xFF0000
                                   : strip.Wheel((i * 256 / LEDS_COUNT + j) & 255);
        strip.setLedColorData(i, color);
      }

      strip.show();
      j += 2;
    }

    was_override_active = override_active;
    vTaskDelay(xDelay);
  }
}

/**
 * @brief Plays buzzer alerts received from the alert queue.
 *
 * Blocks while waiting for an alert, then plays it before receiving another.
 *
 * @param pvParameters Unused task parameter.
 */
void taskBuzzer(void *pvParameters)
{
  (void)pvParameters;
  BuzzerAlertRequest request;
  for (;;)
  {
    if (xQueueReceive(buzzer_alert_queue, &request, portMAX_DELAY) == pdTRUE)
      Buzzer_Alert(request.beat, request.rebeat);
  }
}

/**
 * @brief Queues a buzzer alert without blocking the caller.
 *
 * @param beat Number of tones in each repetition.
 * @param rebeat Number of repetitions.
 *
 * Logs and drops the alert if the buzzer task is unavailable or its queue is
 * full.
 */
void requestBuzzerAlert(int beat, int rebeat)
{
  if (buzzer_alert_queue == nullptr)
  {
    Serial.println("Buzzer alert skipped: buzzer task is unavailable");
    return;
  }

  const BuzzerAlertRequest request = {beat, rebeat};
  if (xQueueSend(buzzer_alert_queue, &request, 0) != pdPASS)
    Serial.println("Buzzer alert queue is full; alert dropped");
}

/**
 * @brief Polls the IR receiver and dispatches received commands.
 *
 * @param pvParameters Unused task parameter.
 */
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
    if (ir_reverse_active &&
        static_cast<uint32_t>(millis() - ir_reverse_last_signal_ms) >= IR_RELEASE_TIMEOUT_MS)
    {
      stopIRReverse();
    }
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

bool stopIRReverse()
{
  if (!ir_reverse_active)
    return true;

  if (xSemaphoreTake(xMutex_IR, pdMS_TO_TICKS(1000)) != pdTRUE)
  {
    Serial.println("IR reverse stop timed out waiting for IR mutex");
    ir_reverse_last_signal_ms = millis();
    return false;
  }

  Motor_Move(0, 0, 0, 0);
  xSemaphoreGive(xMutex_IR);
  ir_reverse_active = false;
  return true;
}

/**
 * @brief Scans for obstacle distances on the left, center, and right.
 *
 * Reads the center distance at 90 degrees, then scans the left side from
 * 60 degrees downward in 5-degree steps and the right side from 100 degrees
 * upward in 5-degree steps. Each side scan stops at the first valid sonar
 * reading.
 *
 * @return Distances in centimeters, indexed by READ_LEFT, READ_CENTER, and
 *         READ_RIGHT. If no valid side reading is found, that entry remains
 *         at SONAR_TIMEOUT_DISTANCE (300 cm).
 *
 * @note When TEST_BACKUP is defined, the returned array is replaced with
 *       GetBackupDistanceValues() for testing or simulation.
 */
std::array<float, 3> Servo_Sweep()
{
  constexpr float SONAR_TIMEOUT_DISTANCE = 401.0f;
  std::array<float, 3> distances = {SONAR_TIMEOUT_DISTANCE, SONAR_TIMEOUT_DISTANCE, SONAR_TIMEOUT_DISTANCE};

  Servo_1_Angle(90);
  delay(300);
  distances[READ_CENTER] = get_Sonar(1).distance;
  if (distances[READ_CENTER] < OBSTACLE_DISTANCE_LOW)
  {
    Motor_Move(0, 0, 0, 0);
    Serial.printf("sweep stop: %.2f cm ", distances[READ_CENTER]);
  }
  Serial.printf("center: %.2f cm ", distances[READ_CENTER]);

  int angle_start = 0;
  int angle_end = 90;

  for (int i = angle_start; i <= angle_end; i += 5)
  {
    Servo_1_Angle(i);
    delay(350);
    const float reading = get_Sonar(1).distance;
    if (reading >= 0 && reading != SONAR_TIMEOUT_DISTANCE)
    {
      distances[READ_RIGHT] = reading;
      Serial.printf("rigth Angle: %d, distance: %.2f cm ", i, reading);
      break;
    }
  }

  angle_start = 140;
  angle_end = 180;

  for (int i = angle_start; i <= angle_end; i += 5)
  {
    Servo_1_Angle(i);
    delay(350);
    const float reading = get_Sonar(1).distance;
    Serial.printf("right Angle: %d, distance: %.2f cm\n ", i, reading);
    if (reading >= 0 && reading != SONAR_TIMEOUT_DISTANCE)
    {
      distances[READ_LEFT] = reading;
      Serial.printf("right Angle: %d, distance: %.2f cm\n ", i, reading);
      break;
    }
  }

  Servo_1_Angle(90);
  delay(100);

#ifdef TEST_BACKUP
  distances = GetBackupDistanceValues();
#endif
  if (ssd_available)
    flashSSD(distances);

  return distances;
}

/**
 * @brief Reads sonar three times and returns the minimum distance.
 *
 * Stops the autonomous motors as soon as a reading is below stop_distance.
 *
 * @param stop_distance Distance in centimeters that triggers a motor stop.
 * @return The minimum of the three sonar readings, in centimeters.
 */
static float get_minimum_sonar(float stop_distance)
{
  std::array<float, 3> readings{};
  float minimum = 0;
  bool first_reading = true;
  bool stop_applied = false;
  for (float &reading : readings)
  {
    reading = get_Sonar(1).distance;
    if (!stop_applied && reading < stop_distance)
      stop_applied = moveIfAutonomous(0, 0, 0, 0);

    if (first_reading || reading < minimum)
    {
      minimum = reading;
      first_reading = false;
    }
  }
  return minimum;
}

/**
 * @brief Measures minimum sonar distances at the center, left, and right positions.
 *
 * @param angle_offset_mode Uses no angle offset when set to 1; otherwise,
 *                          adds 30 degrees to the left position and subtracts
 *                          30 degrees from the right position.
 * @return The minimum of three sonar readings in centimeters at each position,
 *         indexed by READ_LEFT, READ_CENTER, and READ_RIGHT. The array may be
 *         partially filled if autonomous movement is interrupted.
 */
std::array<float, 3> get_distance(int angle_offset_mode)
{
  const int add_angle = (angle_offset_mode == 1) ? 0 : 30;
  std::array<float, 3> distances = {};

  if (!setAutonomousServoAngles(90) || ir_override_active.load())
    return distances;

  distances[READ_CENTER] = get_minimum_sonar(OBSTACLE_DISTANCE); // Center
  if (distances[READ_CENTER] < OBSTACLE_DISTANCE_LOW)
    moveIfAutonomous(0, 0, 0, 0);

  if (!setAutonomousServoAngles(150 + add_angle, true))
    return distances;
  delay(400);
  distances[READ_LEFT] = get_minimum_sonar(OBSTACLE_DISTANCE_LOW); // Left
  if (distances[READ_LEFT] < OBSTACLE_DISTANCE_LOW)
    moveIfAutonomous(0, 0, 0, 0);

  if (!setAutonomousServoAngles(30 - add_angle) || ir_override_active.load())
    return distances;
  delay(400);
  distances[READ_RIGHT] = get_minimum_sonar(OBSTACLE_DISTANCE_LOW); // Right
  if (distances[READ_RIGHT] < OBSTACLE_DISTANCE_LOW)
    moveIfAutonomous(0, 0, 0, 0);
#define TRACE
#ifdef TRACE
  Serial.printf("left %f ", distances[READ_LEFT]);
  Serial.printf("center %f ", distances[READ_CENTER]);
  Serial.printf("right %f \n", distances[READ_RIGHT]);
#endif

  setAutonomousServoAngles(90);
  return distances;
}
// Get distance values for different angles

DistanceScanResult get_distance_new(int angle_offset_mode, bool regressTest)
{
  DistanceScanResult result{{.97f, .98f, .99f}, 0, 0, false};
  if (!regressTest)
  {
    Servo_1_Angle(90);
    delay(100);
    const SonarReading center_reading = get_Sonar(0);
    result.distances[1] = center_reading.distance; // Get the data in the middle
    result.attempts += center_reading.attempts;
    result.pingFailed += center_reading.attemptsFailed;
    if (result.distances[1] >= START_SERVO_SCAN)
      servo_override_active.store(true);
    else
    {
      servo_override_active.store(false);
      int add_angle = (angle_offset_mode == 1) ? 0 : 30;

      Servo_1_Angle(120 + add_angle);
      delay(100);
      const SonarReading left_reading = get_Sonar(0);
      result.distances[0] = left_reading.distance; // Get the data on the left
      result.attempts += left_reading.attempts;
      result.pingFailed += left_reading.attemptsFailed;

      Servo_1_Angle(60 - add_angle);
      delay(100);
      const SonarReading right_reading = get_Sonar(0);
      result.distances[2] = right_reading.distance; // Get the data on the right
      result.attempts += right_reading.attempts;
      result.pingFailed += right_reading.attemptsFailed;
    }
    result.valid = true;
  }
  else
  {
    static uint64_t last_read_id = 0;
    if (replay_from_start_requested.exchange(false))
    {
      last_read_id = 0;
      Serial.println("Restarting MySQL distance replay from the first row");
    }

    Serial.printf("cursor id %llu\n", static_cast<unsigned long long>(last_read_id));
    if (getMysqlDistances(result.distances, last_read_id))
      result.valid = true;
    else
    {
      turn_signal_direction.store(TURN_SIGNAL_NONE);
      moveIfAutonomous(0, 0, 0, 0);
      ir_override_active.store(true);
    }
    delay(1000);
  }

  if (result.valid)
  {
    Serial.printf("trace enabled ");
    Serial.printf("left %f ", result.distances[READ_LEFT]);
    Serial.printf("center %f ", result.distances[READ_CENTER]);
    Serial.printf("right %f ", result.distances[READ_RIGHT]);
    Serial.printf("attempts %d fails %d \n", result.attempts, result.pingFailed);
  }
  return result;
}
/**
 * @brief Sets servo angles unless manual IR control has taken over.
 *
 * @param angle Target angle for servo 1, in degrees.
 * @param set_second_servo Whether to set servo 2 to its center angle.
 * @return true if the angle was set; false if overridden or the mutex timed out.
 */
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

/**
 * @brief Applies motor speeds unless manual IR control has taken over.
 *
 * @param m1_speed Requested speed for motor 1.
 * @param m2_speed Requested speed for motor 2.
 * @param m3_speed Requested speed for motor 3.
 * @param m4_speed Requested speed for motor 4.
 * @return true if the motor command was applied; false if overridden or the
 *         mutex timed out.
 */
bool moveIfAutonomous(int m1_speed, int m2_speed, int m3_speed, int m4_speed)
{
  if (xSemaphoreTake(xMutex_IR, pdMS_TO_TICKS(1000)) != pdTRUE)
  {
    Serial.println("Autonomous control timed out waiting for IR mutex");
    Motor_Move(0, 0, 0, 0);
    return false;
  }

  const bool should_continue = !ir_override_active.load();
  if (should_continue)
  {
    Motor_Move(m1_speed, m2_speed, m3_speed, m4_speed);
  }
  xSemaphoreGive(xMutex_IR);
  return should_continue;
}

/**
 * @brief Handles a received NEC IR remote command.
 *
 * Dispatches motor, turn, servo-position, and reboot commands. Motor operations
 * are synchronized with autonomous control using the IR mutex.
 *
 * @param value NEC IR command value.
 */
void handleControl(unsigned long value)
{

  constexpr int IR_MOTOR_SPEED_MIN = 0;
  constexpr int IR_MOTOR_SPEED_STEP = 100;
  constexpr unsigned long NEC_REPEAT_CODE = 0xffffffff;
  constexpr unsigned long SERVO_2_BUTTON_CODE = 0xff10ef;
  static bool servo2_button_held = false;
  static bool speed_button_held = false;
  static int servo2_angle = 100;

  if (value != NEC_REPEAT_CODE) // servo2_button_held = value == SERVO_2_BUTTON_CODE;
  {
    if (ir_reverse_active && value != 0xFF9867 && !stopIRReverse())
      return;

    if (value == SERVO_2_BUTTON_CODE)
    {
      servo2_button_held = true;
    }
    else
    {
      servo2_button_held = false;
    }
  }
  else if (ir_reverse_active)
  {
    ir_reverse_last_signal_ms = millis();
  }

  // Handle the commands
  Serial.printf("IR Code:  %#x\r\n", value);

  switch (value)
  {
  case 0xffe21d: // recieved the "MENU"
    Request_Emergency_Stop();
    Servo_2_Angle(90);
    break;
  case 0xffa857: // Receive the number '>'
    Serial.println("IR resume command received");
    Restore_After_Emergency_Stop();
    break;
  case 0xFF02FD: // Receive the number '+'
    ir_override_active.store(true);
    Serial.printf("motor move\n");

    if (xSemaphoreTake(xMutex_IR, pdMS_TO_TICKS(1000)) != pdTRUE)
    {
      Serial.println("IR move command timed out waiting for IR mutex");
      return;
    }
    {
      const int motor_speed = ir_motor_speed.load();
      Motor_Move(motor_speed, motor_speed, motor_speed, motor_speed); // Go forward
    }
    delay(100);
    Motor_Move(0, 0, 0, 0);
    xSemaphoreGive(xMutex_IR);
    break;
  case 0xFF9867: // Receive the number '-'
    ir_override_active.store(true);
    Serial.printf("motor backup\n");

    if (xSemaphoreTake(xMutex_IR, pdMS_TO_TICKS(1000)) != pdTRUE)
    {
      Serial.println("IR backup command timed out waiting for IR mutex");
      return;
    }
    {
      const int motor_speed = ir_motor_speed.load();
      Motor_Move(-motor_speed, -motor_speed, -motor_speed, -motor_speed); // Back up
    }
    xSemaphoreGive(xMutex_IR);
    ir_reverse_active = true;
    ir_reverse_last_signal_ms = millis();
    break;
  case 0xFFE01F: // Receive the number '|<<'
    ir_override_active.store(true);
    Serial.printf("turn left\n");
    {
      const int motor_speed = ir_motor_speed.load();
      performAutonomousTurn(TURN_SIGNAL_LEFT, -motor_speed, -motor_speed,
                            motor_speed, motor_speed, 3, true);
    }
    break;
  case 0xFF906F: // Receive the number '>>|'
    ir_override_active.store(true);
    Serial.printf("turn right\n");
    {
      const int motor_speed = ir_motor_speed.load();
      performAutonomousTurn(TURN_SIGNAL_RIGHT, motor_speed, motor_speed,
                            -motor_speed, -motor_speed, 4, true);
    }
    break;
  case 0xffa25d: // // Receive the number "power" reboot
    ESP.restart();
    break;
  case 0xff18e7: // Restore IR motor speed to its initial value.
    ir_motor_speed.store(1000);
    Serial.println("IR motor speed reset to 1000"); // number 2
    break;

  case 0xff7a85: // Decrease IR motor speed. number 3
  {
    // The braces create a local scope for current_speed and reduced_speed.
    // In C++, case labels share the switch scope, so without the braces, declaring
    // variables in one case can cause errors when control jumps to another case or when names conflict.
    const int current_speed = ir_motor_speed.load();
    const int reduced_speed =
        current_speed > IR_MOTOR_SPEED_MIN + IR_MOTOR_SPEED_STEP
            ? current_speed - IR_MOTOR_SPEED_STEP
            : IR_MOTOR_SPEED_MIN;
    ir_motor_speed.store(reduced_speed);
    Serial.printf("IR motor speed decreased to %d\n", reduced_speed);
  }
  break;
  case SERVO_2_BUTTON_CODE: // Receive the number 4
    ir_override_active.store(true);
    if (xSemaphoreTake(xMutex_IR, pdMS_TO_TICKS(1000)) != pdTRUE)
    {
      Serial.println("IR Mutex timed out waiting for IR mutex");
      servo2_button_held = false;
      return;
    }
    servo2_angle = 90;
    Servo_2_Angle(servo2_angle);
    Serial.println("setting servo 2 degress pointing level");
    xSemaphoreGive(xMutex_IR);
    break;
  case 0xff42bd: // Receive the number 7
    ir_override_active.store(true);
    Servo_1_Angle(0);
    Serial.println("setting servo 1 0 degress pointing right");
    break;
  case 0xff4ab5: // Receive the number 8
    ir_override_active.store(true);
    Servo_1_Angle(90);
    Serial.println("setting servo 1 90 degress pointing ahead");
    break;
  case 0xff52ad: // Receive the number 9
    ir_override_active.store(true);
    Serial.println("setting servo 1 180 degress pointing left");
    Servo_1_Angle(180);
    break;

  case 0xff22dd: // Receive the number "TEST"
    ir_override_active.store(true);
    Serial.println("runing photosensitive test");
    photosensitive();
    break;
    //

  case NEC_REPEAT_CODE: // NEC repeat frame while an IR button is held.
    if (servo2_button_held)
    {
      ir_override_active.store(true);
      if (xSemaphoreTake(xMutex_IR, pdMS_TO_TICKS(1000)) != pdTRUE)
      {
        Serial.println("IR servo 2 timed out waiting for IR mutex");
        break;
      }
      servo_override_active.store(true);
      servo2_angle = constrain(servo2_angle - 5, 0, 180);
      Servo_2_Angle(servo2_angle);
      Serial.printf("setting servo 2 angle to %d degrees\n", servo2_angle);
      xSemaphoreGive(xMutex_IR);
    }
    break;
  default:
    break;
  }
}

/**
 * @brief Pivots the car and then stops its motors.
 *
 * @param direction Nonzero pivots left; zero pivots right.
 */
void turn(int direction)
{
  int motor1, motor2, motor3, motor4;
  motor1 = motor2 = motor3 = motor4 = MOTOR_SPEED;
  if (direction)
  {
    motor1 *= -1; // left
    motor2 *= -1;
  }
  else
  {
    motor3 *= -1; // turn right
    motor4 *= -1;
  }
  Serial.printf("direction  %d motor speed %d %d %d %d\n", direction, motor1, motor2, motor3, motor4);
  Motor_Move(motor1, motor2, motor3, motor4);
  delay(200);
  Motor_Move(0, 0, 0, 0);
}

/**
 * @brief Connects the ESP32 to the configured Wi-Fi network in station mode.
 *
 * Waits up to 10 seconds for a connection. If the connection fails, logs the
 * failure and halts execution.
 */
void WiFi_Setup_STA(void)
{
  Serial.println("\nConfiguring WiFi in STA (Router Connection) Mode...");
  WiFi.disconnect(true);
  WiFi.mode(WIFI_STA);
  WiFi.begin("NETGEAR37-2", "grandcurtain880");

  // Serial.printf("Attempting to connect to router: %s\n", ssid_Router);
  int timeout = 20;
  while (WiFi.status() != WL_CONNECTED && timeout > 0)
  {
    Serial.print(".");
    delay(500);
    timeout--;
  }

  if (WiFi.status() == WL_CONNECTED)
  {
    Serial.println("\n--- WiFi STA Connected ---");
    Serial.print("Connected successfully to router!");
    Serial.print("Connect your App to this IP Address: ");
    Serial.println(WiFi.localIP());
    Serial.println("Command TCP server listening on port 4000");
  }
  else
  {
    Serial.println("\n!!! FAILED to connect to router. !!!");
    Serial.println("Please check your ssid_Router and password_Router settings.");
    Serial.println("Halting execution.");
    while (true)
      ;
  }
}

/**
 * @brief Reads the next unread distance row from the database endpoint.
 *
 * The endpoint returns at most one row after last_read_id. The cursor advances
 * only after a valid row has been received and validated.
 *
 * @param distances Readings in centimeters, indexed by READ_LEFT, READ_CENTER,
 *                  and READ_RIGHT.
 * @param last_read_id ID of the last successfully read row.
 * @return true if one valid row is returned; false if no row is available or
 *         the request or response is invalid.
 */
bool getMysqlDistances(std::array<float, 3> &distances, uint64_t &last_read_id)
{
  if (WiFi.status() != WL_CONNECTED)
  {
    Serial.println("MySQL distance GET skipped: WiFi is disconnected");
    return false;
  }

  char after_id[21];
  snprintf(after_id, sizeof(after_id), "%llu",
           static_cast<unsigned long long>(last_read_id));
  Serial.printf("requesting row after id %s\n", after_id);
  const String endpoint = String("http://192.168.1.9/latest_distance.php?after_id=") + after_id;

  if (!http.begin(endpoint))
  {
    Serial.println("MySQL distance GET failed to initialize HTTP client");
    return false;
  }

  const int httpResponseCode = http.GET();
  if (httpResponseCode == 204)
  {
    Serial.printf("No unread MySQL distance row after id %s\n", after_id);
    http.end();
    return false;
  }

  if (httpResponseCode != HTTP_CODE_OK)
  {
    Serial.printf("MySQL distance GET failed with HTTP code: %d\n", httpResponseCode);
    if (httpResponseCode > 0)
    {
      Serial.printf("MySQL distance GET response: %s\n", http.getString().c_str());
    }
    http.end();
    return false;
  }

  JsonDocument document;
  const String payload = http.getString();
  http.end();

  const DeserializationError error = deserializeJson(document, payload);
  if (error)
  {
    Serial.printf("MySQL distance JSON parse failed: %s\n", error.c_str());
    return false;
  }

  if (!document["id"].is<uint64_t>() ||
      !document["left"].is<float>() ||
      !document["center"].is<float>() ||
      !document["right"].is<float>())
  {
    Serial.println("MySQL distance JSON is missing ID or distance fields");
    return false;
  }

  const uint64_t row_id = document["id"].as<uint64_t>();
  if (row_id <= last_read_id)
  {
    Serial.printf("MySQL distance row ID %llu did not advance past cursor %llu\n",
                  static_cast<unsigned long long>(row_id),
                  static_cast<unsigned long long>(last_read_id));
    return false;
  }

  distances[READ_LEFT] = document["left"].as<float>();
  distances[READ_CENTER] = document["center"].as<float>();
  distances[READ_RIGHT] = document["right"].as<float>();

  if (distances[READ_LEFT] < 0 || distances[READ_LEFT] > 300 ||
      distances[READ_CENTER] < 0 || distances[READ_CENTER] > 300 ||
      distances[READ_RIGHT] < 0 || distances[READ_RIGHT] > 300)
  {
    Serial.println("MySQL distance values are out of range");
    return false;
  }

  Serial.printf("MySQL distances: left %.2f center %.2f right %.2f\n",
                distances[READ_LEFT],
                distances[READ_CENTER],
                distances[READ_RIGHT]);
  last_read_id = row_id;
  return true;
}

bool postDistanceReadings(const std::array<float, 3> &distances,
                          std::string extra, int stats)
{
  if (WiFi.status() != WL_CONNECTED)
  {
    Serial.println("Distance POST skipped: WiFi is disconnected");
    return false;
  }

  if (DISTANCE_API_KEY[0] == '\0')
  {
    Serial.println("Distance POST skipped: DISTANCE_API_KEY is not configured");
    return false;
  }

  JsonDocument payloadDocument;
  payloadDocument["apikey"] = DISTANCE_API_KEY;
  payloadDocument["left"] = String(distances[READ_LEFT], 2).toFloat();
  payloadDocument["center"] = String(distances[READ_CENTER], 2).toFloat();
  payloadDocument["right"] = String(distances[READ_RIGHT], 2).toFloat();
  payloadDocument["extra"] = extra.c_str();
  payloadDocument["stats"] = String(stats);
  String payload;
  serializeJson(payloadDocument, payload);

  const char *url = "http://192.168.1.9/distance_api.php";
  if (!http.begin(url))
  {
    Serial.println("Distance POST failed to initialize HTTP client");
    return false;
  }

  http.addHeader("Content-Type", "application/json");
  const int httpResponseCode = http.POST(payload);
  if (httpResponseCode < 200 || httpResponseCode >= 300)
  {
    Serial.printf("Distance POST failed with HTTP code: %d\n", httpResponseCode);
    if (httpResponseCode > 0)
      Serial.println(http.getString());
    http.end();
    return false;
  }
  // Serial.printf("Distance POST succeeded: %s\n", http.getString().c_str());
  http.end();
  return true;
}

/**
 * @brief Performs an HTTP GET request.
 *
 * @param url Null-terminated URL to request.
 * @return The response body for HTTP 200; otherwise an empty string. Failures
 *         are logged and do not restart the ESP32.
 */
String performHttpGet(const char *url)
{
  if (!http.begin(url))
  {
    Serial.printf("HTTP GET failed to initialize for %s\n", url);
    return "";
  }

  const int httpResponseCode = http.GET();
  if (httpResponseCode != HTTP_CODE_OK)
  {
    Serial.printf("HTTP GET failed %s with code: %d\n", url, httpResponseCode);
    if (httpResponseCode > 0)
      Serial.printf("HTTP GET response: %s\n", http.getString().c_str());
    http.end();
    return "";
  }

  const String payload = http.getString();
#define DEBUG_PHP
#ifdef DEBUG_PHP
  Serial.printf("url: %s Payload: %s\n", url, payload.c_str());
#endif
  http.end();
  return payload;
}
/**
 * @brief Applies the obstacle-avoidance motor command for a distance sample.
 *
 * @param distance Distances in centimeters, ordered left, center, right.
 */
void applyDistanceSteering(const std::array<float, 3> &distance)
{
  Serial.printf("applyDst l:%f c:%f r%f \n", distance[0], distance[1], distance[2]);
  get_distance_new(1);
  if (distance[1] > OBSTACLE_DISTANCE) // There is no obstacle within 40cm of the front of the car
  {
    if (distance[0] >= distance[2] && distance[2] < OBSTACLE_DISTANCE_LOW) // There is an obstacle on the right
    {
      Motor_Move(-1000, -1000, 2000, 2000);
      //   msg = "1:obstacle on the right";
    }
    else if (distance[0] < distance[2] && distance[0] < OBSTACLE_DISTANCE_LOW) // There is an obstacle on the left
    {
      Motor_Move(2000, 2000, -1000, -1000);
      //  msg = "1:obstacle on the left";
    }
    else // There are no obstacles around
    {
      moveIfAutonomous(2000, 2000, 2000, 2000);
      // Motor_Move(1000, 1000, 1000, 1000);
      // msg = "1:clear";
    }
    // postDistanceReadings(std::array<float, 3>{{distance[0], distance[1], distance[2]}}, msg);

    delay(20);
  }

  else if (distance[1] < OBSTACLE_DISTANCE) // There is an obstacle ahead
  {
    Motor_Move(0, 0, 0, 0); // Stop the car to judge the situation
    get_distance_new(2);
    if (distance[1] < OBSTACLE_DISTANCE_LOW) // The car got too close to the obstacle
    {
      requestBuzzerAlert(1, 1);
      Motor_Move(-1000, -1000, -1000, -1000);
      //  msg = "2:too close to the obstacle";
    }
    else if (distance[0] < distance[2]) // There is also an obstacle on the left
    {
      Motor_Move(2000, 2000, -2000, -2000);
      //  msg = "2:obstacle on the left";
    }
    else if (distance[0] > distance[2]) // There is also an obstacle on the right
    {
      Motor_Move(-2000, -2000, 2000, 2000);
      //  msg = "2:obstacle on the right";
    }
    // postDistanceReadings(std::array<float, 3>{{distance[0], distance[1], distance[2]}}, msg);
    delay(200);
  }
}
/**
 * @brief Renders a startup/status screen on the OLED display.
 *
 * Clears the SSD1306 buffer, prints basic device identity text, and shows the
 * current local Wi-Fi IP address before pushing the frame to the display.
 */
void flashSSD(const std::array<float, 3> &distance)
{
  display.clearDisplay();
  display.setTextSize(2);
  display.setTextColor(WHITE);
  display.setCursor(0, 0);
  display.println(distance[0]);
  display.println(distance[1]);
  display.println(distance[2]);
  display.display();
}
bool checkSSD()
{
  byte error;
  int nDevices = 0;
  Wire.begin();
  Wire.beginTransmission(SSD_ADDR);
  error = Wire.endTransmission();
  if (error == 0)
  {                                                     /*if I2C device found*/
    if (!display.begin(SSD1306_SWITCHCAPVCC, SSD_ADDR)) // Address 0x3D for 128x64
      Serial.println(F("SSD1306 allocation failed"));
    else
    {
      nDevices = 1;
      Serial.printf("I2C OLED device found for addr = 0x%x\n", SSD_ADDR); /*print this line if I2C device found*/
    }
  }
  else
    Serial.println("no I2C device found "); /*print this line if I2C device found*/

  return nDevices;
}

/**
 * @brief Polls MySQL distances and applies the corresponding steering command.
 *
 * Each poll consumes the next database row after the last successfully read
 * ID. A missing row or failed read stops the motors.
 */
void runMysqlDistanceSteering()
{
  static uint32_t last_mysql_poll_ms = 0;
  static uint64_t last_read_id = 0;

  if (millis() - last_mysql_poll_ms < MYSQL_DISTANCE_POLL_MS)
    return;

  last_mysql_poll_ms = millis();

  std::array<float, 3> mysql_distance = {};
  if (!getMysqlDistances(mysql_distance, last_read_id))
  {
    turn_signal_direction.store(TURN_SIGNAL_NONE);
    moveIfAutonomous(0, 0, 0, 0);
    return;
  }

  applyDistanceSteering(mysql_distance);
}

/**
 * @brief Runs one iteration of autonomous obstacle avoidance.
 *
 * Skips autonomous actions during IR override. Otherwise, scans and posts
 * distance readings, then drives forward, reverses, or turns according to the
 * measured clearances.
 */

/**
 * @brief Executes a signaled autonomous turn and optionally queues an alert.
 */
void performAutonomousTurn(int signal_direction,
                           int m1_speed,
                           int m2_speed,
                           int m3_speed,
                           int m4_speed,
                           int alert_beat,
                           bool manual_override)
{
  if (manual_override)
  {
    if (xMutex_IR == nullptr ||
        xSemaphoreTake(xMutex_IR, pdMS_TO_TICKS(1000)) != pdTRUE)
    {
      Serial.println("Manual turn timed out waiting for IR mutex");
      return;
    }

    turn_signal_direction.store(signal_direction);
    Motor_Move(m1_speed, m2_speed, m3_speed, m4_speed);
    delay(TURN_90_MS);
    Motor_Move(0, 0, 0, 0);
    xSemaphoreGive(xMutex_IR);
  }
  else
  {
    turn_signal_direction.store(signal_direction);
    if (!moveIfAutonomous(m1_speed, m2_speed, m3_speed, m4_speed))
    {
      turn_signal_direction.store(TURN_SIGNAL_NONE);
      return;
    }

    delay(TURN_90_MS);
    moveIfAutonomous(0, 0, 0, 0);
  }

  turn_signal_direction.store(TURN_SIGNAL_NONE);

  if (alert_beat > 0)
    requestBuzzerAlert(alert_beat, 1);
}

void photosensitive(void)
{
  if (get_Photosensitive() < (photosensitive_init_value - photosensitive_sensitivity))
  {
    Serial.printf("right\n");
    // wheel(2,100);
    Motor_Move(-2000, -2000, 2000, 2000);
    delay(1000);
    Motor_Move(0, 0, 0, 0);
  }
  // There is a light source on the right side of the car
  else if (get_Photosensitive() > (photosensitive_init_value + photosensitive_sensitivity))
  {
    //    wheel(1,100);
    Serial.printf("left\n");
    Motor_Move(2000, 2000, -2000, -2000);
    delay(1000);
    Motor_Move(0, 0, 0, 0);
  }
  // The light is in the middle of the car
  else
  {
    Serial.printf("middle\n");
    Motor_Move(0, 0, 0, 0);
  }
}
bool readDistancefromMySQL(std::array<float, 3> &mysql_distance)
{
  static uint64_t last_read_id = 0;
  if (!getMysqlDistances(mysql_distance, last_read_id))
  {
    turn_signal_direction.store(TURN_SIGNAL_NONE);
    moveIfAutonomous(0, 0, 0, 0);
    return false;
  }
  return true;
}

void ClientConnected()
{
  server_Cmd.begin();
  WiFiClient client = server_Cmd.accept();
  bool videoFlag = false;

  if (client)
  {
    Serial.printf("Command client connected from: %s\n", client.remoteIP().toString().c_str());
    while (client.connected())
    {
      if (client.available())
      {
        String command = client.readStringUntil('\n');
        command.trim();
        //  if (!(command.startsWith("CMD_POWER")))
        //  {
        Serial.print("Received Command: ");
        Serial.println(command);
        //   }

        if (command.startsWith("CMD_VIDEO"))
        {
          int separatorIndex = command.indexOf('#');
          if (separatorIndex > 0)
          {
            String param = command.substring(separatorIndex + 1);
            videoFlag = (param.toInt() == 1);
            if (videoFlag)
              Serial.println("Video stream STARTED.");
            else
              Serial.println("Video stream STOPPED.");
          }
        }
      }
      delay(10);
    }
    client.stop();
    Serial.println("Command client disconnected.");
    videoFlag = false;
  }
}
// Initialize camera
bool cameraSetup(void)
{
  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 10000000;
  config.frame_size = FRAMESIZE_HQVGA;
  config.pixel_format = PIXFORMAT_JPEG; // for streaming
  config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
  config.fb_location = CAMERA_FB_IN_PSRAM;
  config.jpeg_quality = 12;
  config.fb_count = 1;

  // camera init
  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK)
  {
    if (err == ESP_ERR_NOT_SUPPORTED)
    {
      config.pixel_format = PIXFORMAT_RGB565;
      err = esp_camera_init(&config);
    }
    if (err != ESP_OK)
    {
      Serial.printf("Camera init failed with error 0x%x\n", err);
      return false;
    }
  }

  sensor_t *s = esp_camera_sensor_get();
  if (s == nullptr)
  {
    Serial.println("Camera initialized but sensor could not be accessed");
    return false;
  }
  // drop down frame size for higher initial frame rate
  uint16_t pid = s->id.PID;
  if (pid == OV2640_PID)
  {
    s->set_hmirror(s, 1);
    s->set_vflip(s, 1);
  }
  else if (pid == OV3660_PID)
  {
    s->set_hmirror(s, 1);
    s->set_vflip(s, 0);
  }
  else if (pid == GC2145_PID)
  {
    s->set_hmirror(s, 0);
    delay(500);
    s->set_vflip(s, 1);
  }
  else if (pid == GC0308_PID)
  {
    s->set_hmirror(s, 0);
    delay(500);
    s->set_vflip(s, 1);
  }
  else
  {
    s->set_hmirror(s, 1);
    s->set_vflip(s, 1);
  }
  s->set_brightness(s, 1); // Slightly increase brightness
  s->set_saturation(s, 0); // Reduce saturation
  s->set_ae_level(s, -3);  // Set exposure compensation level

  Serial.println("Camera initialization complete!");
  return true;
}
void Request_Emergency_Stop(void)
{
  ir_override_active.store(true);
  if (motorEmergencyStopLatched.exchange(true, std::memory_order_relaxed))
    return;

  if (emergency_stop_task_handle != nullptr)
    xTaskNotifyGive(emergency_stop_task_handle);
}

bool Restore_After_Emergency_Stop(void)
{
  ir_override_active.store(true);

  if (xMutex_IR == nullptr ||
      xSemaphoreTake(xMutex_IR, portMAX_DELAY) != pdTRUE)
  {
    Serial.println("Emergency stop restore could not acquire IR mutex");
    return false;
  }

  Motor_Move(0, 0, 0, 0);
  motorEmergencyStopLatched.store(false, std::memory_order_relaxed);
  turn_signal_direction.store(TURN_SIGNAL_NONE);
  replay_from_start_requested.store(true);
  ir_override_active.store(false);
  xSemaphoreGive(xMutex_IR);
  Serial.println("Emergency stop released; autonomous mode resumed");
  return true;
}
void taskEmergencyStop(void *pvParameters)
{
  (void)pvParameters;
  for (;;)
  {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    Motor_Move(0, 0, 0, 0);
    Serial.println("Emergency stop latched; IR remains active. Send the resume command to release.");
  }
}