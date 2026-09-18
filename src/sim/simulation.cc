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

#include "sim/simulation.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "core/execution.h"
#include "core/replicator_detector.h"
#include "core/tasks.h"
#include "core/types.h"
#include "sim/grid.h"
#include "sim/lineage_tracker.h"
#include "sim/thread_pool.h"

namespace coevolution {

Simulation::Simulation(const SimulationConfig& config)
    : config_(config), master_rng_(config.seed) {
  Initialize();
}

void Simulation::Initialize() {
  size_t num_threads = (config_.num_threads > 0)
                           ? static_cast<size_t>(config_.num_threads)
                           : std::thread::hardware_concurrency();
  if (num_threads == 0) {
    num_threads = 1;
  }
  thread_pool_ = std::make_unique<ThreadPool>(num_threads);

  master_rng_.seed(config_.seed);
  grid_.InitializeRandom(master_rng_);
  lineage_tracker_.Reset();
  solved_niches_.assign(kNumNiches, false);
  curriculum_index_ = 0;
  history_.clear();
}

void Simulation::EvaluateNicheSolvingStatus(EpochMetrics& metrics) {
  metrics.niche_solved.assign(kNumNiches, false);
  metrics.niche_solve_rate.assign(kNumNiches, 0.0f);

  struct ThreadCounts {
    int counts[kNumNiches] = {0};
  };
  std::vector<ThreadCounts> thread_counts(thread_pool_->NumThreads());

  thread_pool_->ParallelFor(
      0, kTotalPrograms,
      [this, &thread_counts](int start, int end, int thread_id) {
        auto& tc = thread_counts[thread_id];
        for (int i = start; i < end; ++i) {
          int niche = Grid::GetNicheForIndex(i);
          if (CheckFullDomainSolved(grid_.GetTape(i), ActiveTaskId(niche),
                                    kMaxSteps, 16, config_.disable_ldir)) {
            tc.counts[niche]++;
          }
        }
      },
      4096);

  int total_solved = 0;
  int total_solvers = 0;
  for (int niche = 0; niche < kNumNiches; ++niche) {
    int niche_count = 0;
    for (const auto& tc : thread_counts) {
      niche_count += tc.counts[niche];
    }
    total_solvers += niche_count;
    float rate =
        static_cast<float>(niche_count) / static_cast<float>(kProgramsPerNiche);
    metrics.niche_solve_rate[niche] = rate;
    if (rate >= 0.10f) {
      solved_niches_[niche] = true;
    }
    // niche_solved always reports the sticky ever-solved state, on evaluation
    // epochs and in between, so the field means the same thing on every row.
    // The instantaneous rate is niche_solve_rate.
    metrics.niche_solved[niche] = solved_niches_[niche];
    if (solved_niches_[niche]) {
      total_solved++;
    }
  }

  metrics.solved_niches_count = total_solved;
  last_eval_solver_count_ = total_solvers;

  // The active curriculum task advances once any program anywhere solves it
  // over the complete input domain. This is checked on the solve-evaluation
  // cadence, which is the batch granularity the Methods describe.
  if (!config_.curriculum_sequence.empty() &&
      curriculum_index_ + 1 < config_.curriculum_sequence.size()) {
    if (total_solvers > 0) {
      curriculum_index_++;
      // Solve status refers to the previous task, so it is cleared rather than
      // carried across the boundary.
      std::fill(solved_niches_.begin(), solved_niches_.end(), false);
    }
  }
}

EpochMetrics Simulation::StepEpoch(int epoch) {
  auto start_time = std::chrono::high_resolution_clock::now();

  // Apply point mutations in parallel across the population with deterministic
  // chunk seeding.
  thread_pool_->ParallelFor(
      0, kTotalPrograms,
      [this, epoch](int start, int end, int /*thread_id*/) {
        uint64_t chunk_idx = static_cast<uint64_t>(start / 4096);
        uint64_t mut_seed =
            config_.seed ^
            (static_cast<uint64_t>(epoch) * 0x9e3779b97f4a7c15ULL) ^
            (chunk_idx * 0x517cc1b727220a95ULL) ^ 0x12345ULL;
        std::mt19937_64 rng(mut_seed);
        std::bernoulli_distribution mutate_dist(config_.mutation_rate);
        std::uniform_int_distribution<int> byte_pos_dist(0, kTapeLength - 1);
        std::uniform_int_distribution<int> byte_val_dist(0, 255);

        for (int i = start; i < end; ++i) {
          if (mutate_dist(rng)) {
            uint8_t* tape = grid_.GetTape(i);
            tape[byte_pos_dist(rng)] = static_cast<uint8_t>(byte_val_dist(rng));
          }
        }
      },
      4096);

  // Generate candidate pairs on master thread with deterministic epoch seed.
  master_rng_.seed(config_.seed + static_cast<uint64_t>(epoch) * 100003ULL +
                   1ULL);
  std::vector<std::pair<int, int>> pairs =
      grid_.GeneratePairs(config_.pollination_rate, master_rng_);

  struct ThreadStats {
    double sum_steps = 0.0;
    int count_steps = 0;
    int interactions = 0;
    int replications = 0;
  };
  // Accumulate per chunk rather than per thread. Chunk boundaries are fixed by
  // the grain below, so reducing these in index order gives the same
  // floating-point sum regardless of how many workers ran or the order in which
  // they happened to finish.
  constexpr int kPairGrain = 1024;
  int num_pair_chunks =
      (static_cast<int>(pairs.size()) + kPairGrain - 1) / kPairGrain;
  std::vector<ThreadStats> thread_stats(std::max(1, num_pair_chunks));

  // Execute validation and interaction in parallel over pairs with
  // deterministic chunk seeding.
  thread_pool_->ParallelFor(
      0, static_cast<int>(pairs.size()),
      [this, &pairs, &thread_stats, epoch](int start, int end,
                                           int /*thread_id*/) {
        uint64_t chunk_idx = static_cast<uint64_t>(start / kPairGrain);
        uint64_t pair_seed =
            config_.seed ^
            (static_cast<uint64_t>(epoch) * 0xbf58476d1ce4e5b9ULL) ^
            (chunk_idx * 0x94d049bb133111ebULL) ^ 0xABCDEULL;
        std::mt19937_64 rng(pair_seed);
        auto& stats = thread_stats[static_cast<size_t>(chunk_idx)];

        for (int i = start; i < end; ++i) {
          int p1_idx = pairs[i].first;
          int p2_idx = pairs[i].second;
          int p1_niche = Grid::GetNicheForIndex(p1_idx);

          const int eval_task_id = ActiveTaskId(p1_niche);
          // Sample 3 distinct validation inputs without replacement from 0..15.
          uint8_t input_candidates[16] = {0, 1, 2,  3,  4,  5,  6,  7,
                                          8, 9, 10, 11, 12, 13, 14, 15};
          for (int d = 0; d < 3; ++d) {
            std::uniform_int_distribution<int> pick(d, 15);
            int choice = pick(rng);
            std::swap(input_candidates[d], input_candidates[choice]);
          }
          std::vector<uint8_t> sampled_inputs = {
              input_candidates[0], input_candidates[1], input_candidates[2]};

          uint8_t* p1_tape = grid_.GetTape(p1_idx);
          uint8_t* p2_tape = grid_.GetTape(p2_idx);

          ValidationResult val;
          if (config_.tasks_enabled) {
            val = EvaluateValidationDraws(
                p1_tape, eval_task_id, sampled_inputs, config_.penalty_coeff,
                /*persist_writes=*/!config_.hardwired_copy,
                config_.smooth_fitness, config_.disable_ldir);

            // Curriculum scaffolding: a program that fails the active task but
            // still solves the one before it interacts at p_prev rather than
            // dropping to the baseline, so capability acquired at the previous
            // step is not simply lost. The metabolic penalty applies here too.
            // The first entry has no predecessor and so has no such tier.
            if (!val.passed && !config_.curriculum_sequence.empty() &&
                curriculum_index_ > 0) {
              int prev_task =
                  config_.curriculum_sequence[curriculum_index_ - 1];
              ValidationResult prev = EvaluateValidationDraws(
                  p1_tape, prev_task, sampled_inputs, config_.penalty_coeff,
                  /*persist_writes=*/!config_.hardwired_copy,
                  config_.smooth_fitness, config_.disable_ldir);
              if (prev.passed) {
                val = prev;
                val.interaction_prob = std::max(
                    0.0f,
                    std::min(1.0f, config_.prev_task_prob -
                                       config_.penalty_coeff *
                                           (prev.avg_steps /
                                            static_cast<float>(kMaxSteps))));
              }
            }

            stats.sum_steps += val.avg_steps;
            stats.count_steps++;
          } else {
            // Without tasks there is no validation and no execution-length
            // penalty, and every program proceeds to interaction. `passed`
            // stays false because no validation happened: lineage is defined in
            // terms of validated donors, and the no-task arm does not report
            // it.
            val.passed = false;
            val.interaction_prob = 1.0f;
          }

          std::uniform_real_distribution<float> prob_dist(0.0f, 1.0f);
          if (prob_dist(rng) < val.interaction_prob) {
            stats.interactions++;
            uint8_t p2_before[kTapeLength];
            if (!config_.hardwired_copy) {
              std::memcpy(p2_before, p2_tape, kTapeLength);
            }

            ExecuteInteraction(p1_tape, p2_tape, kMaxSteps,
                               config_.disable_ldir, config_.hardwired_copy);

            bool p2_modified = false;
            if (config_.hardwired_copy) {
              p2_modified = true;
            } else {
              p2_modified = (std::memcmp(p2_before, p2_tape, kTapeLength) != 0);
            }

            if (p2_modified) {
              stats.replications++;
            }

            // Recorded per interaction rather than per byte change: after an
            // interaction both programs are written back regardless of
            // whether their contents changed, and a donor copying itself onto
            // an already-identical partner (the usual state of a swept niche)
            // must still count. solved_niches_ is only written in the serial
            // tail of the epoch, and pairs are duplicate-free, so this
            // parallel read/label-write is race-free.
            lineage_tracker_.RecordInteraction(
                p1_idx, p2_idx, val.passed,
                solved_niches_[static_cast<size_t>(p1_niche)]);
          }
        }
      },
      kPairGrain);

  double total_steps = 0.0;
  int total_step_counts = 0;
  int total_interactions = 0;
  int total_replications = 0;
  for (const auto& s : thread_stats) {
    total_steps += s.sum_steps;
    total_step_counts += s.count_steps;
    total_interactions += s.interactions;
    total_replications += s.replications;
  }

  EpochMetrics metrics;
  metrics.epoch = epoch;
  metrics.total_pairs = static_cast<int>(pairs.size());
  metrics.total_interactions = total_interactions;
  metrics.total_replications = total_replications;
  metrics.mean_execution_steps =
      (total_step_counts > 0)
          ? static_cast<float>(total_steps / total_step_counts)
          : 0.0f;

  // The full-domain solve check runs on its own cadence, independent of how
  // often a driver writes CSV rows, so that the solved-niche state and anything
  // derived from it are a property of the simulation rather than of the
  // caller's logging choice. Always evaluate on the final epoch so a run's end
  // state is exact.
  bool should_evaluate_solves = (config_.solve_eval_frequency > 0 &&
                                 epoch % config_.solve_eval_frequency == 0) ||
                                (epoch == config_.num_epochs - 1);
  if (should_evaluate_solves) {
    EvaluateNicheSolvingStatus(metrics);
  } else {
    metrics.niche_solved = solved_niches_;
    int count = 0;
    for (bool s : solved_niches_) {
      if (s) count++;
    }
    metrics.solved_niches_count = count;
  }

  // Cheap relative to the solve check, and needed on every logged row, so these
  // are computed unconditionally. Previously they rode along with the solve
  // check, which left them zeroed on every epoch that did not evaluate.
  metrics.replicator_counts =
      CountPopulationReplicators(grid_.data(), kTotalPrograms, kTapeLength);
  metrics.ancestry_matrix =
      lineage_tracker_.ComputeAncestorContributionMatrix();

  auto end_time = std::chrono::high_resolution_clock::now();
  metrics.epoch_duration_ms =
      std::chrono::duration<double, std::milli>(end_time - start_time).count();

  return metrics;
}

const std::vector<EpochMetrics>& Simulation::Run() {
  history_.clear();
  history_.reserve(config_.num_epochs);

  for (int epoch = 0; epoch < config_.num_epochs; ++epoch) {
    EpochMetrics m = StepEpoch(epoch);
    history_.push_back(m);
  }

  if (config_.export_csv && !config_.output_dir.empty()) {
    ExportCsvLogs(config_.output_dir);
  }

  return history_;
}

void Simulation::ExportCsvLogs(const std::string& directory) const {
  std::filesystem::create_directories(directory);

  std::string metrics_path = directory + "/metrics.csv";
  std::ofstream out_metrics(metrics_path);
  if (out_metrics.is_open()) {
    out_metrics << "epoch,solved_niches,mean_steps,total_pairs,interactions,"
                << "replications,ldir_count,lddr_count,ldi_count,ldd_count,"
                << "lp_bc_count,lp_de_count,lp_hl_count,lp_hl2_count,"
                << "total_replicators,duration_ms\n";

    for (const auto& m : history_) {
      out_metrics << m.epoch << "," << m.solved_niches_count << ","
                  << m.mean_execution_steps << "," << m.total_pairs << ","
                  << m.total_interactions << "," << m.total_replications << ","
                  << m.replicator_counts.count_ldir << ","
                  << m.replicator_counts.count_lddr << ","
                  << m.replicator_counts.count_ldi << ","
                  << m.replicator_counts.count_ldd << ","
                  << m.replicator_counts.count_lp_bc << ","
                  << m.replicator_counts.count_lp_de << ","
                  << m.replicator_counts.count_lp_hl << ","
                  << m.replicator_counts.count_lp_hl2 << ","
                  << m.replicator_counts.total_replicators << ","
                  << m.epoch_duration_ms << "\n";
    }
  }

  if (!history_.empty()) {
    const auto& last_m = history_.back();
    std::string ancestry_path = directory + "/ancestry_matrix.csv";
    std::ofstream out_ancestry(ancestry_path);
    if (out_ancestry.is_open()) {
      for (int i = 0; i < kNumNiches; ++i) {
        for (int j = 0; j < kNumNiches; ++j) {
          out_ancestry << last_m.ancestry_matrix[i][j]
                       << (j == kNumNiches - 1 ? "" : ",");
        }
        out_ancestry << "\n";
      }
    }

    std::string niche_path = directory + "/niche_status.csv";
    std::ofstream out_niche(niche_path);
    if (out_niche.is_open()) {
      out_niche << "niche_id,solved,solve_rate\n";
      for (int i = 0; i < kNumNiches; ++i) {
        float rate = (i < static_cast<int>(last_m.niche_solve_rate.size()))
                         ? last_m.niche_solve_rate[i]
                         : 0.0f;
        bool solved = (i < static_cast<int>(last_m.niche_solved.size()))
                          ? last_m.niche_solved[i]
                          : false;
        out_niche << i << "," << (solved ? 1 : 0) << "," << rate << "\n";
      }
    }
  }
}

}  // namespace coevolution
