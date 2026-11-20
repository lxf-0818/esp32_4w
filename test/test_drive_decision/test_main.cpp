#include <unity.h>
#include <array>
#include <drive_decision.h>

void test_clear_path_actions()
{
  TEST_ASSERT_EQUAL(static_cast<int>(drive::ClearPathAction::avoid_right),
                    static_cast<int>(drive::decide_clear_path({{30, 50, 10}}, 40, 20)));
  TEST_ASSERT_EQUAL(static_cast<int>(drive::ClearPathAction::avoid_left),
                    static_cast<int>(drive::decide_clear_path({{10, 50, 30}}, 40, 20)));
  TEST_ASSERT_EQUAL(static_cast<int>(drive::ClearPathAction::forward),
                    static_cast<int>(drive::decide_clear_path({{20, 50, 20}}, 40, 20)));
  TEST_ASSERT_EQUAL(static_cast<int>(drive::ClearPathAction::obstacle_ahead),
                    static_cast<int>(drive::decide_clear_path({{50, 40, 50}}, 40, 20)));
}

void test_obstacle_actions()
{
  TEST_ASSERT_EQUAL(static_cast<int>(drive::ObstacleAction::reverse),
                    static_cast<int>(drive::decide_obstacle({{50, 19, 60}}, 20)));
  TEST_ASSERT_EQUAL(static_cast<int>(drive::ObstacleAction::obstacle_left),
                    static_cast<int>(drive::decide_obstacle({{30, 20, 60}}, 20)));
  TEST_ASSERT_EQUAL(static_cast<int>(drive::ObstacleAction::obstacle_left),
                    static_cast<int>(drive::decide_obstacle({{30, 25, 60}}, 20)));
  TEST_ASSERT_EQUAL(static_cast<int>(drive::ObstacleAction::obstacle_right),
                    static_cast<int>(drive::decide_obstacle({{60, 25, 30}}, 20)));
  TEST_ASSERT_EQUAL(static_cast<int>(drive::ObstacleAction::hold),
                    static_cast<int>(drive::decide_obstacle({{40, 25, 40}}, 20)));
}

int main()
{
  UNITY_BEGIN();
  RUN_TEST(test_clear_path_actions);
  RUN_TEST(test_obstacle_actions);
  return UNITY_END();
}
