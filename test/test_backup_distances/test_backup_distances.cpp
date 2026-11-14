#include <unity.h>

#include "backup_test_distances.h"

void test_backup_distances_use_left_center_right_order()
{
  const auto distances = GetBackupDistanceValues();

  TEST_ASSERT_FLOAT_WITHIN(0.01f, 25.0f, distances[READ_LEFT]);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 20.0f, distances[READ_CENTER]);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 15.0f, distances[READ_RIGHT]);
}

int main()
{
  UNITY_BEGIN();
  RUN_TEST(test_backup_distances_use_left_center_right_order);
  return UNITY_END();
}
