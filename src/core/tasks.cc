// Copyright 2026 Google LLC
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "core/tasks.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace coevolution {

uint8_t EvaluateTask(int task_id, uint8_t input) {
  // Unsigned so that the high-degree tasks below wrap modulo 2^32 rather than
  // overflowing a signed int, which is undefined behaviour: x^6 exceeds INT_MAX
  // for x >= 128. Every result is identical, since the tasks are defined mod
  // 2^8.
  uint32_t x = input;
  switch (task_id) {
    // Linear 0-17
    case 0:
      return static_cast<uint8_t>(x & 0xFF);
    case 1:
      return static_cast<uint8_t>((x + 1) & 0xFF);
    case 2:
      return static_cast<uint8_t>((x + 2) & 0xFF);
    case 3:
      return static_cast<uint8_t>((x + 3) & 0xFF);
    case 4:
      return static_cast<uint8_t>((x - 1) & 0xFF);
    case 5:
      return static_cast<uint8_t>((x - 2) & 0xFF);
    case 6:
      return static_cast<uint8_t>((-x) & 0xFF);
    case 7:
      return static_cast<uint8_t>((2 * x) & 0xFF);
    case 8:
      return static_cast<uint8_t>((3 * x) & 0xFF);
    case 9:
      return static_cast<uint8_t>((4 * x) & 0xFF);
    case 10:
      return static_cast<uint8_t>((2 * x + 1) & 0xFF);
    case 11:
      return static_cast<uint8_t>((-2 * x + 3) & 0xFF);
    case 12:
      return static_cast<uint8_t>((3 * x + 1) & 0xFF);
    case 13:
      return static_cast<uint8_t>((3 * x + 7) & 0xFF);
    case 14:
      return static_cast<uint8_t>((5 * x + 2) & 0xFF);
    case 15:
      return static_cast<uint8_t>((7 * x + 3) & 0xFF);
    case 16:
      return static_cast<uint8_t>((5 * x - 2) & 0xFF);
    case 17:
      return static_cast<uint8_t>((11 * x + 7) & 0xFF);

    // Quadratic 18-27
    case 18:
      return static_cast<uint8_t>((x * x) & 0xFF);
    case 19:
      return static_cast<uint8_t>((-x * x + 1) & 0xFF);
    case 20:
      return static_cast<uint8_t>((x * x + 2) & 0xFF);
    case 21:
      return static_cast<uint8_t>((x * x + x) & 0xFF);
    case 22:
      return static_cast<uint8_t>((x * x + 2 * x) & 0xFF);
    case 23:
      return static_cast<uint8_t>((x * x + x + 1) & 0xFF);
    case 24:
      return static_cast<uint8_t>((x * x + 3 * x + 2) & 0xFF);
    case 25:
      return static_cast<uint8_t>((x * x - x) & 0xFF);
    case 26:
      return static_cast<uint8_t>((2 * x * x + x) & 0xFF);
    case 27:
      return static_cast<uint8_t>((-x * x + 2 * x + 1) & 0xFF);

    // Cubic 28-31
    case 28:
      return static_cast<uint8_t>((x * x * x) & 0xFF);
    case 29:
      return static_cast<uint8_t>((x * x * x + x) & 0xFF);
    case 30:
      return static_cast<uint8_t>((x * x * x + x * x + x) & 0xFF);
    case 31:
      return static_cast<uint8_t>((x * x * x + x * x + x + 3) & 0xFF);

    // Quartic 64-67
    case 64:
      return static_cast<uint8_t>((x * x * x * x) & 0xFF);
    case 65:
      return static_cast<uint8_t>((x * x * x * x + x) & 0xFF);
    case 66:
      return static_cast<uint8_t>((x * x * x * x + x * x + x) & 0xFF);
    case 67:
      return static_cast<uint8_t>((x * x * x * x + x * x + x + 3) & 0xFF);

    // Quintic 68-71
    case 68:
      return static_cast<uint8_t>((x * x * x * x * x) & 0xFF);
    case 69:
      return static_cast<uint8_t>((x * x * x * x * x + x) & 0xFF);
    case 70:
      return static_cast<uint8_t>((x * x * x * x * x + x * x + x) & 0xFF);
    case 71:
      return static_cast<uint8_t>((x * x * x * x * x + x * x + x + 3) & 0xFF);

    // Sextic 72-75
    case 72:
      return static_cast<uint8_t>((x * x * x * x * x * x) & 0xFF);
    case 73:
      return static_cast<uint8_t>((x * x * x * x * x * x + x) & 0xFF);
    case 74:
      return static_cast<uint8_t>((x * x * x * x * x * x + x * x + x) & 0xFF);
    case 75:
      return static_cast<uint8_t>((x * x * x * x * x * x + x * x + x + 3) &
                                  0xFF);

    default:
      return 0;
  }
}

int CircularDistance(uint8_t a, uint8_t b) {
  int diff = std::abs(static_cast<int>(a) - static_cast<int>(b));
  return std::min(diff, 256 - diff);
}

static const std::vector<TaskMetadata>& BuildTasksList() {
  static const std::vector<TaskMetadata> kAllTasks = {
      // Linear 0-17
      {0, "identity", "n", 1},
      {1, "add_1", "n+1", 1},
      {2, "add_2", "n+2", 1},
      {3, "add_3", "n+3", 1},
      {4, "sub_1", "n-1", 1},
      {5, "sub_2", "n-2", 1},
      {6, "negate", "-n", 1},
      {7, "scale_2", "2n", 1},
      {8, "scale_3", "3n", 1},
      {9, "scale_4", "4n", 1},
      {10, "scale_2_add_1", "2n+1", 1},
      {11, "neg_scale_2_add_3", "-2n+3", 1},
      {12, "scale_3_add_1", "3n+1", 1},
      {13, "scale_3_add_7", "3n+7", 1},
      {14, "scale_5_add_2", "5n+2", 1},
      {15, "scale_7_add_3", "7n+3", 1},
      {16, "scale_5_sub_2", "5n-2", 1},
      {17, "scale_11_add_7", "11n+7", 1},

      // Quadratic 18-27
      {18, "square", "n^2", 2},
      {19, "neg_square_add_1", "-n^2+1", 2},
      {20, "square_add_2", "n^2+2", 2},
      {21, "square_add_n", "n^2+n", 2},
      {22, "square_add_2n", "n^2+2n", 2},
      {23, "square_add_n_add_1", "n^2+n+1", 2},
      {24, "square_add_3n_add_2", "n^2+3n+2", 2},
      {25, "square_sub_n", "n^2-n", 2},
      {26, "scale_2_square_add_n", "2n^2+n", 2},
      {27, "neg_square_add_2n_add_1", "-n^2+2n+1", 2},

      // Cubic 28-31
      {28, "cube", "n^3", 3},
      {29, "cube_add_n", "n^3+n", 3},
      {30, "cube_add_n2_add_n", "n^3+n^2+n", 3},
      {31, "cube_add_n2_add_n_add_3", "n^3+n^2+n+3", 3},

      // Quartic 64-67
      {64, "quartic", "n^4", 4},
      {65, "quartic_add_n", "n^4+n", 4},
      {66, "quartic_add_n2_add_n", "n^4+n^2+n", 4},
      {67, "quartic_add_n2_add_n_add_3", "n^4+n^2+n+3", 4},

      // Quintic 68-71
      {68, "quintic", "n^5", 5},
      {69, "quintic_add_n", "n^5+n", 5},
      {70, "quintic_add_n2_add_n", "n^5+n^2+n", 5},
      {71, "quintic_add_n2_add_n_add_3", "n^5+n^2+n+3", 5},

      // Sextic 72-75
      {72, "sextic", "n^6", 6},
      {73, "sextic_add_n", "n^6+n", 6},
      {74, "sextic_add_n2_add_n", "n^6+n^2+n", 6},
      {75, "sextic_add_n2_add_n_add_3", "n^6+n^2+n+3", 6},
  };
  return kAllTasks;
}

const TaskMetadata* GetTaskMetadata(int task_id) {
  static const auto* kTaskMap = []() {
    auto* map = new std::unordered_map<int, const TaskMetadata*>();
    for (const auto& task : BuildTasksList()) {
      (*map)[task.task_id] = &task;
    }
    return map;
  }();
  auto it = kTaskMap->find(task_id);
  if (it != kTaskMap->end()) {
    return it->second;
  }
  return nullptr;
}

const std::vector<TaskMetadata>& GetAllStandardTasks() {
  static const auto* kStandardTasks = []() {
    auto* vec = new std::vector<TaskMetadata>();
    for (const auto& task : BuildTasksList()) {
      if (task.task_id >= 0 && task.task_id < 32) {
        vec->push_back(task);
      }
    }
    return vec;
  }();
  return *kStandardTasks;
}

const std::vector<TaskMetadata>& GetAllRegisteredTasks() {
  return BuildTasksList();
}

}  // namespace coevolution
