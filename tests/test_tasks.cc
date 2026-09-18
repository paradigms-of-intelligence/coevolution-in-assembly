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

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#include "core/tasks.h"
#include "core/types.h"

namespace {

int g_test_failures = 0;

#define TEST_EXPECT_TRUE(cond)                                         \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::fprintf(stderr, "%s:%d: Failure: Expected %s to be true\n", \
                   __FILE__, __LINE__, #cond);                         \
      g_test_failures++;                                               \
    }                                                                  \
  } while (0)

#define TEST_EXPECT_FALSE(cond)                                         \
  do {                                                                  \
    if (cond) {                                                         \
      std::fprintf(stderr, "%s:%d: Failure: Expected %s to be false\n", \
                   __FILE__, __LINE__, #cond);                          \
      g_test_failures++;                                                \
    }                                                                   \
  } while (0)

#define TEST_EXPECT_EQ(a, b)                                                 \
  do {                                                                       \
    auto val_a = (a);                                                        \
    auto val_b = (b);                                                        \
    if (val_a != val_b) {                                                    \
      std::fprintf(stderr, "%s:%d: Failure: %s == %s\n", __FILE__, __LINE__, \
                   #a, #b);                                                  \
      g_test_failures++;                                                     \
    }                                                                        \
  } while (0)

// Independent ground-truth oracle. Every task is a polynomial over Z/256;
// each entry lists the coefficients {a0, a1, ..., a6} of
// f(n) = a0 + a1*n + a2*n^2 + ... + a6*n^6, transcribed by hand from the
// human-readable formula strings in the task metadata (the paper's task
// definitions), not from the C expressions in src/core/tasks.cc.
struct OracleEntry {
  int task_id;
  int coeffs[7];  // a0..a6
};

const OracleEntry kTaskOracle[] = {
    // Linear 0-17
    {0, {0, 1, 0, 0, 0, 0, 0}},    // n
    {1, {1, 1, 0, 0, 0, 0, 0}},    // n+1
    {2, {2, 1, 0, 0, 0, 0, 0}},    // n+2
    {3, {3, 1, 0, 0, 0, 0, 0}},    // n+3
    {4, {-1, 1, 0, 0, 0, 0, 0}},   // n-1
    {5, {-2, 1, 0, 0, 0, 0, 0}},   // n-2
    {6, {0, -1, 0, 0, 0, 0, 0}},   // -n
    {7, {0, 2, 0, 0, 0, 0, 0}},    // 2n
    {8, {0, 3, 0, 0, 0, 0, 0}},    // 3n
    {9, {0, 4, 0, 0, 0, 0, 0}},    // 4n
    {10, {1, 2, 0, 0, 0, 0, 0}},   // 2n+1
    {11, {3, -2, 0, 0, 0, 0, 0}},  // -2n+3
    {12, {1, 3, 0, 0, 0, 0, 0}},   // 3n+1
    {13, {7, 3, 0, 0, 0, 0, 0}},   // 3n+7
    {14, {2, 5, 0, 0, 0, 0, 0}},   // 5n+2
    {15, {3, 7, 0, 0, 0, 0, 0}},   // 7n+3
    {16, {-2, 5, 0, 0, 0, 0, 0}},  // 5n-2
    {17, {7, 11, 0, 0, 0, 0, 0}},  // 11n+7

    // Quadratic 18-27
    {18, {0, 0, 1, 0, 0, 0, 0}},   // n^2
    {19, {1, 0, -1, 0, 0, 0, 0}},  // -n^2+1
    {20, {2, 0, 1, 0, 0, 0, 0}},   // n^2+2
    {21, {0, 1, 1, 0, 0, 0, 0}},   // n^2+n
    {22, {0, 2, 1, 0, 0, 0, 0}},   // n^2+2n
    {23, {1, 1, 1, 0, 0, 0, 0}},   // n^2+n+1
    {24, {2, 3, 1, 0, 0, 0, 0}},   // n^2+3n+2
    {25, {0, -1, 1, 0, 0, 0, 0}},  // n^2-n
    {26, {0, 1, 2, 0, 0, 0, 0}},   // 2n^2+n
    {27, {1, 2, -1, 0, 0, 0, 0}},  // -n^2+2n+1

    // Cubic 28-31
    {28, {0, 0, 0, 1, 0, 0, 0}},  // n^3
    {29, {0, 1, 0, 1, 0, 0, 0}},  // n^3+n
    {30, {0, 1, 1, 1, 0, 0, 0}},  // n^3+n^2+n
    {31, {3, 1, 1, 1, 0, 0, 0}},  // n^3+n^2+n+3

    // Quartic 64-67
    {64, {0, 0, 0, 0, 1, 0, 0}},  // n^4
    {65, {0, 1, 0, 0, 1, 0, 0}},  // n^4+n
    {66, {0, 1, 1, 0, 1, 0, 0}},  // n^4+n^2+n
    {67, {3, 1, 1, 0, 1, 0, 0}},  // n^4+n^2+n+3

    // Quintic 68-71
    {68, {0, 0, 0, 0, 0, 1, 0}},  // n^5
    {69, {0, 1, 0, 0, 0, 1, 0}},  // n^5+n
    {70, {0, 1, 1, 0, 0, 1, 0}},  // n^5+n^2+n
    {71, {3, 1, 1, 0, 0, 1, 0}},  // n^5+n^2+n+3

    // Sextic 72-75
    {72, {0, 0, 0, 0, 0, 0, 1}},  // n^6
    {73, {0, 1, 0, 0, 0, 0, 1}},  // n^6+n
    {74, {0, 1, 1, 0, 0, 0, 1}},  // n^6+n^2+n
    {75, {3, 1, 1, 0, 0, 0, 1}},  // n^6+n^2+n+3
};

const OracleEntry* FindOracleEntry(int task_id) {
  for (const auto& entry : kTaskOracle) {
    if (entry.task_id == task_id) {
      return &entry;
    }
  }
  return nullptr;
}

// Horner's rule in uint32_t. Unsigned arithmetic wraps modulo 2^32, so
// negative coefficients and large powers stay well defined, and the result
// is exact modulo 256.
uint8_t EvaluateOracle(const OracleEntry& entry, uint8_t input) {
  uint32_t x = input;
  uint32_t acc = 0;
  for (int k = 6; k >= 0; --k) {
    acc = acc * x + static_cast<uint32_t>(entry.coeffs[k]);
  }
  return static_cast<uint8_t>(acc & 0xFF);
}

void TestExhaustive32TasksEvaluation() {
  std::printf("[ RUN      ] TasksTest.Exhaustive32TasksEvaluation\n");
  int initial_failures = g_test_failures;

  for (int task_id = 0; task_id < 32; ++task_id) {
    const OracleEntry* entry = FindOracleEntry(task_id);
    TEST_EXPECT_TRUE(entry != nullptr);
    if (!entry) continue;
    for (int input = 0; input < 256; ++input) {
      uint8_t in = static_cast<uint8_t>(input);
      uint8_t expected = EvaluateOracle(*entry, in);
      uint8_t actual = coevolution::EvaluateTask(task_id, in);
      TEST_EXPECT_EQ(actual, expected);
    }
  }

  if (g_test_failures == initial_failures) {
    std::printf("[       OK ] TasksTest.Exhaustive32TasksEvaluation\n");
  } else {
    std::printf("[  FAILED  ] TasksTest.Exhaustive32TasksEvaluation\n");
  }
}

void TestExhaustiveExtendedTasksEvaluation() {
  std::printf("[ RUN      ] TasksTest.ExhaustiveExtendedTasksEvaluation\n");
  int initial_failures = g_test_failures;

  for (int task_id = 64; task_id <= 75; ++task_id) {
    const OracleEntry* entry = FindOracleEntry(task_id);
    TEST_EXPECT_TRUE(entry != nullptr);
    if (!entry) continue;
    for (int input = 0; input < 256; ++input) {
      uint8_t in = static_cast<uint8_t>(input);
      uint8_t expected = EvaluateOracle(*entry, in);
      uint8_t actual = coevolution::EvaluateTask(task_id, in);
      TEST_EXPECT_EQ(actual, expected);
    }
  }

  if (g_test_failures == initial_failures) {
    std::printf("[       OK ] TasksTest.ExhaustiveExtendedTasksEvaluation\n");
  } else {
    std::printf("[  FAILED  ] TasksTest.ExhaustiveExtendedTasksEvaluation\n");
  }
}

void TestOracleCoversAllRegisteredTasks() {
  std::printf("[ RUN      ] TasksTest.OracleCoversAllRegisteredTasks\n");
  int initial_failures = g_test_failures;

  const auto& all_tasks = coevolution::GetAllRegisteredTasks();
  TEST_EXPECT_EQ(all_tasks.size(),
                 sizeof(kTaskOracle) / sizeof(kTaskOracle[0]));

  // Every registered task must have a non-empty formula string and a
  // matching oracle entry that the exhaustive sweep also checks.
  for (const auto& meta : all_tasks) {
    TEST_EXPECT_FALSE(meta.formula.empty());
    const OracleEntry* entry = FindOracleEntry(meta.task_id);
    if (entry == nullptr) {
      std::fprintf(stderr, "No oracle entry for task id %d (%s)\n",
                   meta.task_id, meta.name.c_str());
      g_test_failures++;
      continue;
    }
    for (int input = 0; input < 256; ++input) {
      uint8_t in = static_cast<uint8_t>(input);
      TEST_EXPECT_EQ(coevolution::EvaluateTask(meta.task_id, in),
                     EvaluateOracle(*entry, in));
    }
  }

  // Every oracle entry must correspond to a registered task.
  for (const auto& entry : kTaskOracle) {
    TEST_EXPECT_TRUE(coevolution::GetTaskMetadata(entry.task_id) != nullptr);
  }

  if (g_test_failures == initial_failures) {
    std::printf("[       OK ] TasksTest.OracleCoversAllRegisteredTasks\n");
  } else {
    std::printf("[  FAILED  ] TasksTest.OracleCoversAllRegisteredTasks\n");
  }
}

void TestCircularDistanceMetric() {
  std::printf("[ RUN      ] TasksTest.CircularDistanceMetric\n");
  int initial_failures = g_test_failures;

  // Identity: d(a, a) == 0
  for (int a = 0; a < 256; ++a) {
    TEST_EXPECT_EQ(coevolution::CircularDistance(static_cast<uint8_t>(a),
                                                 static_cast<uint8_t>(a)),
                   0);
  }

  // Symmetry and boundaries
  for (int a = 0; a < 256; ++a) {
    for (int b = 0; b < 256; ++b) {
      uint8_t u_a = static_cast<uint8_t>(a);
      uint8_t u_b = static_cast<uint8_t>(b);
      int d_ab = coevolution::CircularDistance(u_a, u_b);
      int d_ba = coevolution::CircularDistance(u_b, u_a);
      TEST_EXPECT_EQ(d_ab, d_ba);
      TEST_EXPECT_TRUE(d_ab >= 0 && d_ab <= 128);
    }
  }

  // Specific boundary values
  TEST_EXPECT_EQ(coevolution::CircularDistance(0, 255), 1);
  TEST_EXPECT_EQ(coevolution::CircularDistance(255, 0), 1);
  TEST_EXPECT_EQ(coevolution::CircularDistance(1, 254), 3);
  TEST_EXPECT_EQ(coevolution::CircularDistance(0, 128), 128);
  TEST_EXPECT_EQ(coevolution::CircularDistance(50, 178), 128);

  // Triangle inequality: d(a, c) <= d(a, b) + d(b, c)
  for (int a = 0; a < 256; a += 17) {
    for (int b = 0; b < 256; b += 19) {
      for (int c = 0; c < 256; c += 23) {
        uint8_t u_a = static_cast<uint8_t>(a);
        uint8_t u_b = static_cast<uint8_t>(b);
        uint8_t u_c = static_cast<uint8_t>(c);
        int d_ac = coevolution::CircularDistance(u_a, u_c);
        int d_ab = coevolution::CircularDistance(u_a, u_b);
        int d_bc = coevolution::CircularDistance(u_b, u_c);
        TEST_EXPECT_TRUE(d_ac <= d_ab + d_bc);
      }
    }
  }

  if (g_test_failures == initial_failures) {
    std::printf("[       OK ] TasksTest.CircularDistanceMetric\n");
  } else {
    std::printf("[  FAILED  ] TasksTest.CircularDistanceMetric\n");
  }
}

void TestTaskMetadataTable() {
  std::printf("[ RUN      ] TasksTest.TaskMetadataTable\n");
  int initial_failures = g_test_failures;

  const auto& standard_tasks = coevolution::GetAllStandardTasks();
  TEST_EXPECT_EQ(standard_tasks.size(), static_cast<size_t>(32));

  for (int i = 0; i < 32; ++i) {
    const auto* meta = coevolution::GetTaskMetadata(i);
    TEST_EXPECT_TRUE(meta != nullptr);
    if (meta) {
      TEST_EXPECT_EQ(meta->task_id, i);
      TEST_EXPECT_FALSE(meta->name.empty());
      TEST_EXPECT_FALSE(meta->formula.empty());
      if (i <= 17) {
        TEST_EXPECT_EQ(meta->degree, 1);
      } else if (i <= 27) {
        TEST_EXPECT_EQ(meta->degree, 2);
      } else {
        TEST_EXPECT_EQ(meta->degree, 3);
      }
    }
  }

  // Extended tasks metadata check
  const auto* meta_sextic = coevolution::GetTaskMetadata(74);
  TEST_EXPECT_TRUE(meta_sextic != nullptr);
  if (meta_sextic) {
    TEST_EXPECT_EQ(meta_sextic->degree, 6);
    TEST_EXPECT_EQ(meta_sextic->formula, std::string("n^6+n^2+n"));
  }

  // Invalid task metadata returns nullptr
  TEST_EXPECT_TRUE(coevolution::GetTaskMetadata(-1) == nullptr);
  TEST_EXPECT_TRUE(coevolution::GetTaskMetadata(999) == nullptr);

  if (g_test_failures == initial_failures) {
    std::printf("[       OK ] TasksTest.TaskMetadataTable\n");
  } else {
    std::printf("[  FAILED  ] TasksTest.TaskMetadataTable\n");
  }
}

}  // namespace

int main() {
  std::printf(
      "[==========] Running polynomial tasks and metrics unit tests.\n");

  TestExhaustive32TasksEvaluation();
  TestExhaustiveExtendedTasksEvaluation();
  TestOracleCoversAllRegisteredTasks();
  TestCircularDistanceMetric();
  TestTaskMetadataTable();

  if (g_test_failures == 0) {
    std::printf(
        "[  PASSED  ] All polynomial tasks tests passed successfully.\n");
    return 0;
  } else {
    std::fprintf(stderr, "[  FAILED  ] %d failure(s) detected.\n",
                 g_test_failures);
    return 1;
  }
}
