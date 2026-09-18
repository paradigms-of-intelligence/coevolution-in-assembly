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

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "core/types.h"
#include "sim/simulation.h"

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

#define TEST_EXPECT_EQ(a, b)                                                  \
  do {                                                                        \
    auto val_a = (a);                                                         \
    auto val_b = (b);                                                         \
    if (val_a != val_b) {                                                     \
      std::fprintf(stderr, "%s:%d: Failure: %s == %s (%lld != %lld)\n",       \
                   __FILE__, __LINE__, #a, #b, static_cast<long long>(val_a), \
                   static_cast<long long>(val_b));                            \
      g_test_failures++;                                                      \
    }                                                                         \
  } while (0)

// Test simulation deterministic seed reproducibility
void TestDeterministicSeedReproducibility() {
  std::printf("[ RUN      ] SimulationTest.DeterministicSeedReproducibility\n");

  coevolution::SimulationConfig cfg1;
  cfg1.num_epochs = 10;
  cfg1.seed = 12345;
  cfg1.log_frequency = 5;
  cfg1.num_threads = 4;

  coevolution::Simulation sim1(cfg1);
  const auto& history1 = sim1.Run();

  coevolution::SimulationConfig cfg2;
  cfg2.num_epochs = 10;
  cfg2.seed = 12345;
  cfg2.log_frequency = 5;
  cfg2.num_threads = 4;

  coevolution::Simulation sim2(cfg2);
  const auto& history2 = sim2.Run();

  TEST_EXPECT_EQ(history1.size(), history2.size());
  for (size_t i = 0; i < history1.size(); ++i) {
    TEST_EXPECT_EQ(history1[i].total_pairs, history2[i].total_pairs);
    TEST_EXPECT_EQ(history1[i].total_interactions,
                   history2[i].total_interactions);
    TEST_EXPECT_EQ(history1[i].total_replications,
                   history2[i].total_replications);
    TEST_EXPECT_EQ(history1[i].solved_niches_count,
                   history2[i].solved_niches_count);
  }

  std::printf("[       OK ] SimulationTest.DeterministicSeedReproducibility\n");
}

// Test multi-threaded integration benchmark and throughput
void TestMultiThreadedBenchmark() {
  std::printf("[ RUN      ] SimulationTest.MultiThreadedBenchmark\n");

  coevolution::SimulationConfig config;
  config.num_epochs = 20;
  config.seed = 999;
  config.log_frequency = 20;
  config.num_threads = 0;  // Auto-detect concurrency

  coevolution::Simulation sim(config);

  auto start_time = std::chrono::high_resolution_clock::now();
  const auto& history = sim.Run();
  auto end_time = std::chrono::high_resolution_clock::now();

  double elapsed_seconds =
      std::chrono::duration<double>(end_time - start_time).count();
  double epochs_per_sec =
      static_cast<double>(config.num_epochs) / elapsed_seconds;

  std::printf(
      "  Executed %d epochs across 524,288 programs in %.3f seconds (%.2f "
      "epochs/sec)\n",
      config.num_epochs, elapsed_seconds, epochs_per_sec);

  TEST_EXPECT_EQ(history.size(), static_cast<size_t>(config.num_epochs));
  TEST_EXPECT_TRUE(epochs_per_sec > 0.0);

  // Validate metric bounds and non-trivial activity
  for (const auto& m : history) {
    TEST_EXPECT_TRUE(m.total_pairs >= 130000 && m.total_pairs <= 165000);
    TEST_EXPECT_TRUE(m.total_interactions > 0);
    TEST_EXPECT_TRUE(m.mean_execution_steps >= 0.0f &&
                     m.mean_execution_steps <= 512.0f);
  }

  std::printf("[       OK ] SimulationTest.MultiThreadedBenchmark\n");
}

// Test CSV file export functionality
void TestCsvExport() {
  std::printf("[ RUN      ] SimulationTest.CsvExport\n");

  const char* test_tmpdir = std::getenv("TEST_TMPDIR");
  std::string base_dir = (test_tmpdir && test_tmpdir[0] != '\0')
                             ? std::string(test_tmpdir)
                             : std::filesystem::temp_directory_path().string();

  std::string temp_dir =
      base_dir + "/coevolution_test_export_" +
      std::to_string(
          std::chrono::system_clock::now().time_since_epoch().count());

  coevolution::SimulationConfig config;
  config.num_epochs = 5;
  config.seed = 42;
  config.log_frequency = 5;
  config.output_dir = temp_dir;
  config.export_csv = true;
  config.num_threads = 2;

  coevolution::Simulation sim(config);
  sim.Run();

  std::string metrics_file = temp_dir + "/metrics.csv";
  std::string ancestry_file = temp_dir + "/ancestry_matrix.csv";
  std::string niche_file = temp_dir + "/niche_status.csv";

  TEST_EXPECT_TRUE(std::filesystem::exists(metrics_file));
  TEST_EXPECT_TRUE(std::filesystem::exists(ancestry_file));
  TEST_EXPECT_TRUE(std::filesystem::exists(niche_file));

  std::ifstream in_metrics(metrics_file);
  std::string line;
  int line_count = 0;
  while (std::getline(in_metrics, line)) {
    if (!line.empty()) line_count++;
  }
  TEST_EXPECT_EQ(line_count, 6);  // Header + 5 epochs

  std::ifstream in_ancestry(ancestry_file);
  int matrix_lines = 0;
  while (std::getline(in_ancestry, line)) {
    if (!line.empty()) matrix_lines++;
  }
  TEST_EXPECT_EQ(matrix_lines, 32);

  std::filesystem::remove_all(temp_dir);
  std::printf("[       OK ] SimulationTest.CsvExport\n");
}

// FNV-1a hash over every tape in the grid.
uint64_t HashGrid(const coevolution::Simulation& sim) {
  const uint8_t* data = sim.grid().data();
  const long long total = static_cast<long long>(coevolution::kTotalPrograms) *
                          coevolution::kTapeLength;
  uint64_t hash = 1469598103934665603ULL;
  for (long long i = 0; i < total; ++i) {
    hash ^= data[i];
    hash *= 1099511628211ULL;
  }
  return hash;
}

// The same seed must produce a bit-identical grid whatever the worker count:
// RNG streams are seeded per chunk and reductions run in chunk order, so the
// schedule cannot leak into the result. Run at a reduced grid size to keep the
// three runs cheap.
void TestThreadCountInvariance() {
  std::printf("[ RUN      ] SimulationTest.ThreadCountInvariance\n");

  TEST_EXPECT_TRUE(coevolution::ConfigureGrid(64, 64));

  const int thread_counts[] = {1, 2, 4};
  uint64_t hashes[3] = {0, 0, 0};
  long long interactions[3] = {0, 0, 0};

  for (int i = 0; i < 3; ++i) {
    coevolution::SimulationConfig config;
    config.num_epochs = 6;
    config.seed = 777;
    config.log_frequency = 6;
    config.num_threads = thread_counts[i];

    coevolution::Simulation sim(config);
    const auto& history = sim.Run();
    hashes[i] = HashGrid(sim);
    for (const auto& m : history) {
      interactions[i] += m.total_interactions;
    }
  }

  TEST_EXPECT_EQ(hashes[1], hashes[0]);
  TEST_EXPECT_EQ(hashes[2], hashes[0]);
  TEST_EXPECT_EQ(interactions[1], interactions[0]);
  TEST_EXPECT_EQ(interactions[2], interactions[0]);

  TEST_EXPECT_TRUE(coevolution::ConfigureGrid(512, 1024));
  std::printf("[       OK ] SimulationTest.ThreadCountInvariance\n");
}

// Curriculum mechanics: the active task advances once any program solves it
// over the full domain, the solved-niche state resets at the boundary, a
// program that fails the active task but passes the previous one interacts at
// the p_prev tier, and a one-element sequence never advances.
//
// The grid is filled with the two-byte identity program [LD E,D; NOPs], which
// solves task 0 (f(n) = n) on every input, never writes to memory, and so
// survives interactions unchanged.
void TestCurriculumMechanics() {
  std::printf("[ RUN      ] SimulationTest.CurriculumMechanics\n");

  TEST_EXPECT_TRUE(coevolution::ConfigureGrid(64, 64));
  const uint8_t identity_tape[coevolution::kTapeLength] = {0x5A};

  auto make_config = [](std::vector<int> sequence) {
    coevolution::SimulationConfig config;
    config.num_epochs = 2;
    config.seed = 4242;
    config.num_threads = 2;
    config.curriculum_sequence = std::move(sequence);
    config.solve_eval_frequency = 1;
    config.mutation_rate = 0.0f;
    config.penalty_coeff = 0.0f;
    return config;
  };

  // Task 0 is solved everywhere, so the first evaluation advances the active
  // task from 0 to 7 (2n); with every pair validated, nearly every selected
  // pair interacts in epoch 0.
  coevolution::Simulation sim(make_config({0, 7}));
  sim.grid().InitializeFromTape(identity_tape, coevolution::kTapeLength);
  coevolution::EpochMetrics m0 = sim.StepEpoch(0);
  TEST_EXPECT_EQ(sim.curriculum_index(), 1u);
  TEST_EXPECT_TRUE(sim.last_eval_solver_count() > 0);
  for (int niche = 0; niche < coevolution::kNumNiches; ++niche) {
    TEST_EXPECT_EQ(sim.ActiveTaskId(niche), 7);
  }
  for (bool solved : sim.solved_niches()) {
    TEST_EXPECT_FALSE(solved);
  }
  TEST_EXPECT_TRUE(m0.total_pairs > 0);
  double frac0 = static_cast<double>(m0.total_interactions) /
                 static_cast<double>(m0.total_pairs);
  TEST_EXPECT_TRUE(frac0 > 0.95);

  // In epoch 1 the identity program fails 2n but still passes the previous
  // task, so pairs interact at p_prev = 0.65 rather than the 0.3 baseline.
  coevolution::EpochMetrics m1 = sim.StepEpoch(1);
  double frac1 = static_cast<double>(m1.total_interactions) /
                 static_cast<double>(m1.total_pairs);
  TEST_EXPECT_TRUE(frac1 > 0.58 && frac1 < 0.72);

  // Control: with an unsolvable first task there is no advancement and no
  // previous-task tier, so pairs interact at the 0.3 baseline.
  coevolution::Simulation control(make_config({26, 7}));
  control.grid().InitializeFromTape(identity_tape, coevolution::kTapeLength);
  coevolution::EpochMetrics c0 = control.StepEpoch(0);
  TEST_EXPECT_EQ(control.curriculum_index(), 0u);
  double control_frac = static_cast<double>(c0.total_interactions) /
                        static_cast<double>(c0.total_pairs);
  TEST_EXPECT_TRUE(control_frac > 0.24 && control_frac < 0.36);

  // A one-element sequence is the single-task setup: solved or not, there is
  // nothing to advance to.
  coevolution::Simulation single(make_config({0}));
  single.grid().InitializeFromTape(identity_tape, coevolution::kTapeLength);
  single.StepEpoch(0);
  TEST_EXPECT_EQ(single.curriculum_index(), 0u);
  TEST_EXPECT_TRUE(single.last_eval_solver_count() > 0);
  for (int niche = 0; niche < coevolution::kNumNiches; ++niche) {
    TEST_EXPECT_EQ(single.ActiveTaskId(niche), 0);
  }

  TEST_EXPECT_TRUE(coevolution::ConfigureGrid(512, 1024));
  std::printf("[       OK ] SimulationTest.CurriculumMechanics\n");
}

}  // namespace

int main() {
  std::printf("[==========] Running simulation short run integration tests.\n");

  TestDeterministicSeedReproducibility();
  TestMultiThreadedBenchmark();
  TestCsvExport();
  TestThreadCountInvariance();
  TestCurriculumMechanics();

  if (g_test_failures > 0) {
    std::fprintf(stderr, "[  FAILED  ] %d test failure(s) detected.\n",
                 g_test_failures);
    return 1;
  }

  std::printf(
      "[  PASSED  ] All simulation short run tests passed successfully.\n");
  return 0;
}
