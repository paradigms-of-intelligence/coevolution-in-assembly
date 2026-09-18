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

#ifndef COEVOLUTION_SIM_SIMULATION_H_
#define COEVOLUTION_SIM_SIMULATION_H_

#include <array>
#include <cstdint>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "core/types.h"
#include "sim/grid.h"
#include "sim/lineage_tracker.h"
#include "sim/thread_pool.h"

namespace coevolution {

// Simulation configuration parameters.
struct SimulationConfig {
  int num_epochs = 1000;
  uint64_t seed = 42;
  int num_threads = 0;  // 0 = auto-detect hardware concurrency
  float penalty_coeff = kDefaultPenaltyCoeff;
  float pollination_rate = 0.05f;
  bool disable_ldir = false;
  // When false the validation step is skipped entirely, including the metabolic
  // penalty, and every program proceeds to interaction. This is the "without
  // tasks" arm of the replicator-dynamics comparison, not a zeroed penalty.
  bool tasks_enabled = true;
  bool hardwired_copy = false;
  bool smooth_fitness = false;
  // When non-empty, every niche is evaluated on the same task at any epoch --
  // the entry this sequence is currently at -- rather than on its own task, and
  // the sequence advances once any program solves the active task over the full
  // input domain. Empty means the standard niche-is-task setup.
  std::vector<int> curriculum_sequence;
  float prev_task_prob = kPrevInteractProb;
  int log_frequency = 100;
  // Cadence of the full-domain solve check, which decides whether a niche
  // counts as solved. Deliberately separate from log_frequency: it is the one
  // expensive measurement in the epoch (every program against all 16 inputs,
  // ~4x the cost of the epoch itself), and it gates the sticky solved-niche
  // state that the ancestor-contribution matrix depends on. Tying it to the
  // CSV cadence would let a driver's logging choice change the science.
  // 1000 matches the paper's reporting interval.
  int solve_eval_frequency = 1000;
  std::string output_dir = "";
  bool export_csv = false;
  float mutation_rate = 1.0f / 64.0f;
};

// Comprehensive snapshot metrics for a single simulation epoch.
struct EpochMetrics {
  int epoch = 0;
  int solved_niches_count = 0;
  std::vector<bool> niche_solved;
  std::vector<float> niche_solve_rate;
  PopulationReplicatorCounts replicator_counts;
  std::array<std::array<float, kNumNiches>, kNumNiches> ancestry_matrix{};
  float mean_execution_steps = 0.0f;
  int total_pairs = 0;
  int total_interactions = 0;
  int total_replications = 0;
  double epoch_duration_ms = 0.0;
};

// End-to-end coevolution simulation engine across 32 spatial niches.
class Simulation {
 public:
  // Constructs simulation with given configuration.
  explicit Simulation(const SimulationConfig& config = SimulationConfig());

  // Initializes population tapes, lineages, and per-thread RNGs.
  void Initialize();

  // Executes a single simulation epoch and computes snapshot metrics.
  EpochMetrics StepEpoch(int epoch);

  // Runs full simulation loop for config.num_epochs and returns metrics
  // history.
  const std::vector<EpochMetrics>& Run();

  // Evaluates full 16-input domain solve status across all 32 niches.
  void EvaluateNicheSolvingStatus(EpochMetrics& metrics);

  // Index of the task every niche is currently evaluated on, which is the
  // niche's own task unless a curriculum sequence is active.
  int ActiveTaskId(int niche) const {
    if (config_.curriculum_sequence.empty()) return niche;
    return config_.curriculum_sequence[curriculum_index_];
  }
  size_t curriculum_index() const { return curriculum_index_; }

  // Number of programs that solved their active task over the full domain at
  // the most recent solve evaluation. Under a curriculum this is the count for
  // the globally active task, which is what the advancement rule tests.
  int last_eval_solver_count() const { return last_eval_solver_count_; }

  // Direct accessors to internal components.
  const Grid& grid() const { return grid_; }
  Grid& grid() { return grid_; }
  const LineageTracker& lineage_tracker() const { return lineage_tracker_; }
  LineageTracker& lineage_tracker() { return lineage_tracker_; }
  const SimulationConfig& config() const { return config_; }
  const std::vector<EpochMetrics>& history() const { return history_; }
  const std::vector<bool>& solved_niches() const { return solved_niches_; }

  // Exports metrics history to CSV files in the target directory.
  void ExportCsvLogs(const std::string& directory) const;

 private:
  SimulationConfig config_;
  Grid grid_;
  LineageTracker lineage_tracker_;
  std::unique_ptr<ThreadPool> thread_pool_;
  std::mt19937_64 master_rng_;
  std::vector<std::mt19937_64> thread_rngs_;
  std::vector<bool> solved_niches_;
  size_t curriculum_index_ = 0;
  int last_eval_solver_count_ = 0;
  std::vector<EpochMetrics> history_;
};

}  // namespace coevolution

#endif  // COEVOLUTION_SIM_SIMULATION_H_
