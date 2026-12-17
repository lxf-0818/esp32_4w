#ifndef _FREENOVE_4WD_CAR_H
#define _FREENOVE_4WD_CAR_H

#include <Arduino.h>
#include <atomic>
#include <PCA9685.h>
#define PCA9685_SERVO_SDA 13 // Define SDA pins
#define PCA9685_SERVO_SCL 14 // Define SCL pins

#ifndef PCA9685_ADDRESS
#define PCA9685_ADDRESS 0x5F
#endif

#define MOTOR_1_DIRECTION 1 // If the direction is reversed, change 1 to -1
#define MOTOR_2_DIRECTION 1 // If the direction is reversed, change 1 to -1
#define MOTOR_3_DIRECTION 1 // If the direction is reversed, change 1 to -1 replaced 2/11/2026 changed to 1
#define MOTOR_4_DIRECTION 1 // If the direction is reversed, change 1 to -1  replaced 12/15
// lxf
#ifndef DISABLE_MOTORS
#define DISABLE_MOTORS 0
#endif

#ifndef DISABLE_SERVOS
#define DISABLE_SERVOS 0
#endif
#define START_SERVO_SCAN 100
#define OBSTACLE_DISTANCE 100
#define OBSTACLE_DISTANCE_LOW 40
#define READ_LEFT 0
#define READ_CENTER 1
#define READ_RIGHT 2

void PCA9685_Close_Com_Address(void); // Close the PCA9685 public address

/////////////////////PCA9685 drive area//////////////////////////////////////
void PCA9685_Setup(void);                                                // servo initialization
void Servo_1_Angle(float angle);                                         // Set the rotation parameters of servo 1, and the parameters are 0-180 degrees
void Servo_2_Angle(float angle);                                         // Set the rotation parameters of servo 2, and the parameters are 0-180 degrees
void Servo_Sweep(int servo_id, int angle_start, int angle_end);          // Servo sweep function;
void Motor_Move(int m1_speed, int m2_speed, int m3_speed, int m4_speed); // A function to control the car motor
extern std::atomic<bool> motorEmergencyStopLatched;
extern std::atomic<bool> sonarPingFailureFlashRequested;
void Request_Emergency_Stop(void);                                  // Trigger the latched motor stop from software
bool Restore_After_Emergency_Stop(void);                            // Clear the stop latch and resume autonomous control
void Motor_Turn_Left(int speed, unsigned long duration_ms);         // Pivot left; tune duration_ms for a 180-degree turn
void Motor_Turn_Around_Right(int speed, unsigned long duration_ms); // Pivot left; tune duration_ms for a 180-degree turn

//////////////////////Buzzer drive area////////////////////////////////////
void Buzzer_Setup(void);                 // Buzzer initialization
void Buzzer_Alert(int beat, int rebeat); // Buzzer alarm function

////////////////////Battery drive area/////////////////////////////////////
int Get_Battery_Voltage_ADC(void);               // Gets the battery ADC value
float Get_Battery_Voltage(void);                 // Get the battery voltage value
void Set_Battery_Coefficient(float coefficient); // Set the partial pressure coefficient

////////////////////Photosensitive drive area//////////////////////////////
void Photosensitive_Setup(void); // Photosensitive initialization
int get_Photosensitive(void);    // Gets the photosensitive resistance value

/////////////////////Ultrasonic drive area/////////////////////////////////
void Ultrasonic_Setup(void); // Ultrasonic initialization
// float Get_Sonar(void);       // Obtain ultrasonic distance data
struct SonarReading
{
  float distance;
  uint8_t attempts;       // Number of ultrasonic measurements made.
  uint8_t attemptsFailed; // Number of ultrasonic measurements failed.
};
SonarReading get_Sonar(int position);

#endif
