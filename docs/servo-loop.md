# Servo Sweep Loop Documentation

This project uses a non-blocking servo control loop in [main.cpp](../src/main.cpp) to move both servos smoothly between 0° and 180°.

## How the loop works

The `loop()` function does not use `delay()`. Instead, it compares `millis()` with `last_servo_step_ms` and updates the servo target only when `SERVO_STEP_MS` has elapsed.

At each update:

1. The angle is incremented or decremented by `SERVO_STEP_DEG` depending on `servo_direction`.
2. If the angle reaches `SERVO_MAX_ANGLE`, direction changes to `-1`.
3. If the angle reaches `SERVO_MIN_ANGLE`, direction changes to `+1`.
4. The resulting angle is sent to both `Servo_1_Angle(...)` and `Servo_2_Angle(...)`.

This produces a continuous "ping-pong" sweep across the full configured range.

## Tuning parameters

All tuning values are declared as `constexpr`:

- `SERVO_MIN_ANGLE` and `SERVO_MAX_ANGLE`: movement limits.
- `SERVO_STEP_DEG`: angle increment per update.
- `SERVO_STEP_MS`: time between updates.

To make movement smoother, reduce `SERVO_STEP_DEG` and/or increase update rate (lower `SERVO_STEP_MS` carefully).  
To make movement faster, increase `SERVO_STEP_DEG` and/or decrease `SERVO_STEP_MS`.

## Why this is more stable than delay-based motion

Using non-blocking timing avoids long pauses in `loop()`, which improves runtime consistency when other tasks (like the LED FreeRTOS task) are active.

