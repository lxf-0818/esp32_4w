# Servo and Sonar Scanning

The active `loop()` does not run a continuous ping-pong servo animation.
Autonomous distance collection uses `get_distance()` in
[`src/main.cpp`](../src/main.cpp), which positions the servo at fixed angles
and measures left, center, and right sonar distances.

## `get_distance()` scan

The function:

1. Points the sensor forward at 90 degrees and takes the minimum of three sonar
   readings.
2. Moves to the left position, waits 400 ms, and takes three readings.
3. Moves to the right position, waits 400 ms, and takes three readings.
4. Returns the servo to 90 degrees and returns values ordered as left, center,
   right.

`get_distance(1)` uses left/right angles of 150 and 30 degrees.
`get_distance(2)` uses 180 and 0 degrees. Servo updates go through
`setAutonomousServoAngles()`, which checks the IR override while holding
`xMutex_IR`.

## `get_distance_original()`

The active local obstacle branch and MySQL steering function also call
`get_distance_original()`. This routine takes one sonar reading at each of
three positions with 100 ms delays. It writes into the global `distance`
array. In `loop()`, the local decision array shadows that global, so this
additional scan does not replace the values used by the active decision branch.

`Servo_Sweep()` remains available as a separate measurement routine, but the
active `loop()` uses `get_distance()` for live sonar.
