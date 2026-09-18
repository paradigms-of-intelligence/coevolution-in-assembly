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

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "core/execution.h"
#include "core/tasks.h"
#include "core/types.h"
#include "sim/grid.h"
#include "sim/lineage_tracker.h"
#include "sim/simulation.h"
#include "sim/thread_pool.h"
#include "utils/cli_parser.h"
#include "utils/csv_writer.h"
#include "utils/provenance.h"

namespace coevolution {
namespace experiments {

// Histogram of ancestor niche IDs across the programs of one niche.
std::array<int, kNumNiches> NicheAncestorHistogram(
    const LineageTracker& tracker, int niche) {
  std::array<int, kNumNiches> histogram{};
  for (int cell : Grid::GetNicheCellIndices(niche)) {
    int8_t label = tracker.GetAncestry(cell);
    if (label >= 0 && label < kNumNiches) {
      histogram[static_cast<size_t>(label)]++;
    }
  }
  return histogram;
}

// One experimental condition of Figure 4.
struct Condition {
  std::string name;  // "cnp" or "single_task"
  float pollination_rate;
  bool smooth_fitness;
  bool snapshot_ancestry;  // only the primary condition feeds Fig 5A
  bool single_task;        // whole grid evaluated on one fixed task
};

// Runs every Figure 4 condition, and takes the Figure 5A ancestry snapshots.
//
// The ancestor contribution matrix is defined at the moment a niche solves, not
// at the end of the run: Methods, "we defined a niche i as having successfully
// solved its assigned task at the earliest epoch t where the fraction ... was
// at least 10%. At this exact epoch, we recorded a snapshot of the ancestor
// niche IDs of all programs in niche i." Row i is therefore frozen when niche i
// first crosses, and different rows are frozen at different epochs. Reading the
// matrix at the end instead would measure lineage traffic long after the event
// the figure is about.
//
// Raw counts are written, never a normalised matrix. The row normalisation,
// the average across runs conditioned on the niche having solved, and the
// row-wise min-max are all applied when plotting, because min-max is
// non-linear: normalising per run and then averaging is a different matrix.
void RunFig4Experiments(int epochs, uint64_t base_seed, int num_threads,
                        int replicates, int single_task_id,
                        const std::string& output_dir,
                        utils::Provenance& provenance) {
  std::cout << "=====================================================\n"
            << "Starting Figure 4 Experiments (Pollination & Genealogy)\n"
            << "Epochs: " << epochs << ", Base Seed: " << base_seed
            << ", Replicates: " << replicates << ", Threads: " << num_threads
            << "\n"
            << "Single-task control task id: " << single_task_id << "\n"
            << "Output Dir: " << output_dir << "\n"
            << "=====================================================\n";

  std::vector<Condition> conditions;
  // Fig 4A: the pollination sweep under the standard coarse fitness.
  for (float pi : {0.0f, 0.01f, 0.02f, 0.05f, 0.1f, 0.2f, 0.5f}) {
    conditions.push_back(
        {"cnp", pi, false, std::abs(pi - 0.05f) < 1e-4f, false});
  }
  // Fig 4B: the same rate under a smoothed fitness, and the single-task
  // control under both fitness landscapes. In the single-task control the
  // whole grid is evaluated on one fixed task, so a run can solve at most
  // that task; the paper repeats this per task, and here one task is run
  // per invocation, chosen with --single_task_id.
  conditions.push_back({"cnp", 0.05f, true, false, false});
  conditions.push_back({"single_task", 0.0f, false, false, true});
  conditions.push_back({"single_task", 0.0f, true, false, true});

  std::string solved_path = output_dir + "/fig4_tasks_solved.csv";
  utils::CsvWriter solved_writer(
      solved_path,
      {"run_id", "seed", "condition", "pollination_rate", "smooth_fitness",
       "single_task_id", "max_epochs", "tasks_solved"});

  std::string counts_path = output_dir + "/fig5_ancestry_counts.csv";
  utils::CsvWriter counts_writer(
      counts_path, {"run_id", "seed", "arm", "mutation_rate", "target_niche",
                    "ancestor_niche", "count"});

  std::string mask_path = output_dir + "/fig5_ancestry_mask.csv";
  utils::CsvWriter mask_writer(
      mask_path, {"run_id", "seed", "arm", "mutation_rate", "target_niche",
                  "solved", "solve_epoch"});

  for (const auto& cond : conditions) {
    std::printf("\n>>> %s | pi = %.3f | smooth = %s <<<\n", cond.name.c_str(),
                cond.pollination_rate, cond.smooth_fitness ? "true" : "false");

    for (int rep = 0; rep < replicates; ++rep) {
      // Seeded by replicate alone so every condition sees the same grids and
      // the comparison across conditions is paired.
      uint64_t run_seed = base_seed + static_cast<uint64_t>(rep) * 10007ULL;

      SimulationConfig config;
      config.num_epochs = epochs;
      config.seed = run_seed;
      config.num_threads = num_threads;
      config.pollination_rate = cond.pollination_rate;
      config.smooth_fitness = cond.smooth_fitness;
      if (cond.single_task) {
        // A one-element curriculum evaluates every niche on the same fixed
        // task and never advances.
        config.curriculum_sequence = {single_task_id};
      }
      // Genealogy runs re-evaluate at 100 rather than the general 1000: the
      // snapshot is taken at the epoch a niche first crosses the threshold, so
      // the cadence bounds how precisely that epoch can be located.
      config.solve_eval_frequency = 100;

      Simulation sim(config);

      std::vector<int> solve_epoch(kNumNiches, -1);
      std::vector<std::array<int, kNumNiches>> snapshot(kNumNiches);

      for (int epoch = 0; epoch < epochs; ++epoch) {
        EpochMetrics m = sim.StepEpoch(epoch);
        for (int niche = 0; niche < kNumNiches; ++niche) {
          if (solve_epoch[niche] == -1 &&
              niche < static_cast<int>(m.niche_solved.size()) &&
              m.niche_solved[niche]) {
            solve_epoch[niche] = epoch;
            snapshot[static_cast<size_t>(niche)] =
                NicheAncestorHistogram(sim.lineage_tracker(), niche);
          }
        }
      }

      int tasks_solved = 0;
      if (cond.single_task) {
        // Every niche runs the same task, so niches crossing the threshold
        // all solve that one task: the run solves either one task or none.
        for (int niche = 0; niche < kNumNiches; ++niche) {
          if (solve_epoch[niche] != -1) {
            tasks_solved = 1;
            break;
          }
        }
      } else {
        for (int niche = 0; niche < kNumNiches; ++niche) {
          if (solve_epoch[niche] != -1) tasks_solved++;
        }
      }
      solved_writer.WriteRow(rep, run_seed, cond.name, cond.pollination_rate,
                             cond.smooth_fitness ? 1 : 0,
                             cond.single_task ? single_task_id : -1, epochs,
                             tasks_solved);

      if (cond.snapshot_ancestry) {
        for (int niche = 0; niche < kNumNiches; ++niche) {
          bool solved = (solve_epoch[niche] != -1);
          mask_writer.WriteRow(rep, run_seed, "emergent", config.mutation_rate,
                               niche, solved ? 1 : 0, solve_epoch[niche]);
          if (!solved) continue;
          for (int ancestor = 0; ancestor < kNumNiches; ++ancestor) {
            counts_writer.WriteRow(rep, run_seed, "emergent",
                                   config.mutation_rate, niche, ancestor,
                                   snapshot[static_cast<size_t>(niche)]
                                           [static_cast<size_t>(ancestor)]);
          }
        }
      }

      std::printf("  rep %2d/%d | tasks solved: %2d / %d\n", rep + 1,
                  replicates, tasks_solved, kNumNiches);
    }
  }

  provenance.Set("measurement", std::string("pollination_and_genealogy"));
  provenance.Set("max_epochs", static_cast<long long>(epochs));
  provenance.Set("n_replicates", static_cast<long long>(replicates));
  provenance.Set("seed_start", static_cast<long long>(base_seed));
  provenance.WriteFor(solved_path);
  provenance.WriteFor(counts_path);
  provenance.WriteFor(mask_path);

  std::cout << "\nFigure 4 experiments complete.\n  " << solved_path << "\n  "
            << counts_path << "\n  " << mask_path << "\n";
}

}  // namespace experiments
}  // namespace coevolution

int main(int argc, char* argv[]) {
  coevolution::utils::CliParser cli(argc, argv);

  if (cli.HandleOptions(
          "Run Figure 4 and the Figure 5A genealogy snapshots",
          {{"--epochs", "Number of simulation epochs per run", "10000"},
           {"--seed", "Base random number generator seed", "42"},
           {"--threads",
            "Number of worker threads (0 = auto-detect hardware concurrency)",
            "0"},
           {"--replicates",
            "Independent runs per condition, each with its own seed", "1"},
           {"--single_task_id",
            "Task evaluated by the whole grid in the single-task control",
            "21"},
           {"--grid", "Grid size as HxW; the 32 niches scale with it",
            "512x1024"},
           {"--preset",
            "Label recorded in the provenance sidecar and the figure filename",
            "quick"},
           {"--output_dir", "Target output directory for CSV logs",
            "results/fig4"}})) {
    return 0;
  }

  int epochs = cli.Get<int>("epochs", 10000);
  uint64_t seed = cli.Get<uint64_t>("seed", 42ULL);
  int threads = cli.Get<int>("threads", 0);
  int replicates = cli.Get<int>("replicates", 1);
  int single_task_id = cli.Get<int>("single_task_id", 21);
  std::string grid_spec = cli.Get<std::string>("grid", "512x1024");
  int grid_h = 0, grid_w = 0;
  if (!coevolution::utils::CliParser::ParseSize(grid_spec, &grid_h, &grid_w) ||
      !coevolution::ConfigureGrid(grid_h, grid_w)) {
    std::cerr << "error: --grid must be HxW with power-of-two dimensions"
              << " (e.g. 512x1024 or 256x128), got \"" << grid_spec << "\"\n";
    return 2;
  }
  std::string preset = cli.Get<std::string>("preset", "quick");
  std::string output_dir = cli.Get<std::string>("output_dir", "results/fig4");

  coevolution::utils::CliParser::RequireNonNegative("epochs", epochs);
  coevolution::utils::CliParser::RequireNonNegative("threads", threads);
  coevolution::utils::CliParser::RequirePositive("replicates", replicates);
  if (coevolution::GetTaskMetadata(single_task_id) == nullptr) {
    std::cerr << "error: --single_task_id " << single_task_id
              << " is not a registered task\n";
    return 2;
  }

  coevolution::utils::Provenance provenance("run_fig4_genealogy_heatmaps", argc,
                                            argv);
  provenance.Set("grid", grid_spec);
  provenance.Set("preset", preset);
  provenance.Set("threads", static_cast<long long>(threads));
  provenance.Set("n_niches", static_cast<long long>(coevolution::kNumNiches));
  provenance.Set("solve_eval_frequency", 100LL);
  provenance.Set("single_task_id", static_cast<long long>(single_task_id));

  // Every condition runs in one invocation, sharing one seed-paired file.
  coevolution::experiments::RunFig4Experiments(epochs, seed, threads,
                                               replicates, single_task_id,
                                               output_dir, provenance);
  return 0;
}
