#ifndef DRIVE_DECISION_H
#define DRIVE_DECISION_H

#include <array>

namespace drive
{
  enum class ClearPathAction
  {
    obstacle_ahead,
    avoid_right,
    avoid_left,
    forward
  };

  enum class ObstacleAction
  {
    reverse,
    obstacle_left,
    obstacle_right,
    hold
  };

  inline ClearPathAction decide_clear_path(const std::array<float, 3> &distance,
                                           float obstacle_distance,
                                           float obstacle_distance_low)
  {
    if (!(distance[1] > obstacle_distance))
      return ClearPathAction::obstacle_ahead;
    if (distance[2] < obstacle_distance_low)
      return ClearPathAction::avoid_right;
    if (distance[0] < obstacle_distance_low)
      return ClearPathAction::avoid_left;
    return ClearPathAction::forward;
  }

  inline ObstacleAction decide_obstacle(const std::array<float, 3> &distance,
                                        float obstacle_distance_low)
  {
    if (distance[1] < obstacle_distance_low)
      return ObstacleAction::reverse;
    if (distance[0] < distance[2])
      return ObstacleAction::obstacle_left;
    if (distance[0] > distance[2])
      return ObstacleAction::obstacle_right;
    return ObstacleAction::hold;
  }
}

#endif
