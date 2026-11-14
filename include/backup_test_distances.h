#ifndef BACKUP_TEST_DISTANCES_H
#define BACKUP_TEST_DISTANCES_H

#include <array>

#ifndef READ_LEFT
#define READ_LEFT 0
#define READ_CENTER 1
#define READ_RIGHT 2
#endif

constexpr std::array<float, 3> GetBackupDistanceValues()
{
  return {25.0f, 20.0f, 15.0f};
}

#endif
