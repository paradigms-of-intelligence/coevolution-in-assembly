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
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

#include "core/tasks.h"
#include "core/types.h"
#include "sim/lineage_tracker.h"
#include "sim/simulation.h"
#include "utils/cli_parser.h"
#include "utils/csv_writer.h"
#include "utils/provenance.h"

namespace coevolution {
namespace experiments {

// The two curriculum sequences, as task ids.
//   simple  = <n, n^2, n^3, n^3+n, n^3+n^2+n, n^3+n^2+n+3>
//   optimal = <2n, n^2+n, 2n^2+n, n^3+n^2+n, n^3+n^2+n+3>
const std::vector<int> kSimpleCurriculum = {0, 18, 28, 29, 30, 31};
const std::vector<int> kOptimalCurriculum = {7, 21, 26, 30, 31};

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

struct Arm {
  std::string name;           // cnp | simple | optimal
  std::vector<int> sequence;  // empty => niche is task (the CNP arm)
};

// Runs the curriculum comparison (Fig 5B) and the lineage-diversity sweep
// (Fig 5C/5D).
//
// Fig 5B contrasts the full cross-niche system against the two curricula. Under
// a curriculum every niche is evaluated on the same active task, which advances
// once any program solves it over the full domain.
//
// Fig 5C/5D compare emergent self-replication against the hard-wired control
// across a sweep of mutation rates. Ancestor histograms are snapshotted when a
// niche first crosses its solve threshold, and written as raw counts; the
// normalisation and the entropy are computed when plotting.
void RunFig5Experiments(int epochs, uint64_t base_seed, int num_threads,
                        int replicates, const std::string& output_dir,
                        utils::Provenance& provenance) {
  std::cout << "=====================================================\n"
            << "Starting Figure 5 Experiments (Curriculum & Lineage)\n"
            << "Epochs: " << epochs << ", Base Seed: " << base_seed
            << ", Replicates: " << replicates << ", Threads: " << num_threads
            << "\n"
            << "Output Dir: " << output_dir << "\n"
            << "=====================================================\n";

  // One row per (run, arm, task). For the CNP arm the task is the niche's own
  // task and solving means the niche crossed the 10% threshold. For a
  // curriculum arm the task is an entry of the sequence and solving means the
  // run advanced past it (for the final entry: some program solved it over the
  // full domain, the same criterion that advancement uses).
  std::string tasks_path = output_dir + "/fig5_curriculum_tasks.csv";
  utils::CsvWriter tasks_writer(
      tasks_path, {"run_id", "seed", "arm", "curriculum_pos", "task_id",
                   "solved", "solve_epoch"});

  std::string counts_path = output_dir + "/fig5_ancestry_counts.csv";
  utils::CsvWriter counts_writer(
      counts_path, {"run_id", "seed", "arm", "mutation_rate", "target_niche",
                    "ancestor_niche", "count"});

  std::string mask_path = output_dir + "/fig5_ancestry_mask.csv";
  utils::CsvWriter mask_writer(
      mask_path, {"run_id", "seed", "arm", "mutation_rate", "target_niche",
                  "solved", "solve_epoch"});

  // ---- Fig 5B: per-task success under each arm.
  std::vector<Arm> arms = {{"cnp", {}},
                           {"simple", kSimpleCurriculum},
                           {"optimal", kOptimalCurriculum}};

  for (const auto& arm : arms) {
    std::printf("\n>>> Fig 5B arm: %s <<<\n", arm.name.c_str());
    for (int rep = 0; rep < replicates; ++rep) {
      uint64_t run_seed = base_seed + static_cast<uint64_t>(rep) * 10007ULL;

      SimulationConfig config;
      config.num_epochs = epochs;
      config.seed = run_seed;
      config.num_threads = num_threads;
      config.pollination_rate = 0.05f;
      config.curriculum_sequence = arm.sequence;
      config.solve_eval_frequency = 100;

      Simulation sim(config);

      if (arm.sequence.empty()) {
        // CNP arm: per-niche first crossing of the solve threshold.
        std::vector<int> solve_epoch(kNumNiches, -1);
        for (int epoch = 0; epoch < epochs; ++epoch) {
          EpochMetrics m = sim.StepEpoch(epoch);
          for (int niche = 0; niche < kNumNiches; ++niche) {
            if (niche < static_cast<int>(m.niche_solved.size()) &&
                m.niche_solved[niche] && solve_epoch[niche] == -1) {
              solve_epoch[niche] = epoch;
            }
          }
        }
        for (int niche = 0; niche < kNumNiches; ++niche) {
          tasks_writer.WriteRow(rep, run_seed, arm.name, -1, niche,
                                solve_epoch[niche] != -1 ? 1 : 0,
                                solve_epoch[niche]);
        }
      } else {
        // Curriculum arm: the epoch each sequence entry was passed. The
        // simulation advances its global index when the active task is solved
        // over the full domain, so passing entry k is observed as the index
        // moving beyond k. The final entry has no advancement to observe, so
        // it is checked against the solver count of the most recent solve
        // evaluation, which by then refers to the final task.
        std::vector<int> pass_epoch(arm.sequence.size(), -1);
        size_t prev_index = 0;
        for (int epoch = 0; epoch < epochs; ++epoch) {
          sim.StepEpoch(epoch);
          size_t index = sim.curriculum_index();
          for (size_t k = prev_index; k < index; ++k) {
            pass_epoch[k] = epoch;
          }
          bool evaluated_this_epoch =
              (epoch % config.solve_eval_frequency == 0) ||
              (epoch == epochs - 1);
          if (prev_index == arm.sequence.size() - 1 && evaluated_this_epoch &&
              pass_epoch.back() == -1 && sim.last_eval_solver_count() > 0) {
            pass_epoch.back() = epoch;
          }
          prev_index = index;
        }
        for (size_t k = 0; k < arm.sequence.size(); ++k) {
          tasks_writer.WriteRow(rep, run_seed, arm.name, static_cast<int>(k),
                                arm.sequence[k], pass_epoch[k] != -1 ? 1 : 0,
                                pass_epoch[k]);
        }
      }
      std::printf("  %-8s rep %2d/%d done\n", arm.name.c_str(), rep + 1,
                  replicates);
    }
  }

  // ---- Fig 5C/5D: emergent vs hard-wired across the mutation-rate sweep.
  const std::vector<float> mutation_rates = {1.0f / 128.0f, 1.0f / 64.0f,
                                             1.0f / 32.0f, 1.0f / 16.0f};
  for (bool hardwired : {false, true}) {
    const std::string arm_name = hardwired ? "hardwired" : "emergent";
    for (float mu : mutation_rates) {
      std::printf("\n>>> Fig 5C/5D arm: %s | mu = %.5f <<<\n", arm_name.c_str(),
                  mu);
      for (int rep = 0; rep < replicates; ++rep) {
        uint64_t run_seed = base_seed + static_cast<uint64_t>(rep) * 10007ULL;

        SimulationConfig config;
        config.num_epochs = epochs;
        config.seed = run_seed;
        config.num_threads = num_threads;
        config.pollination_rate = 0.05f;
        config.mutation_rate = mu;
        config.hardwired_copy = hardwired;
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

        for (int niche = 0; niche < kNumNiches; ++niche) {
          bool solved = (solve_epoch[niche] != -1);
          mask_writer.WriteRow(rep, run_seed, arm_name, mu, niche,
                               solved ? 1 : 0, solve_epoch[niche]);
          if (!solved) continue;
          for (int ancestor = 0; ancestor < kNumNiches; ++ancestor) {
            counts_writer.WriteRow(rep, run_seed, arm_name, mu, niche, ancestor,
                                   snapshot[static_cast<size_t>(niche)]
                                           [static_cast<size_t>(ancestor)]);
          }
        }
        std::printf("  %-9s mu=%.5f rep %2d/%d done\n", arm_name.c_str(), mu,
                    rep + 1, replicates);
      }
    }
  }

  provenance.Set("measurement", std::string("curriculum_and_lineage"));
  provenance.Set("max_epochs", static_cast<long long>(epochs));
  provenance.Set("n_replicates", static_cast<long long>(replicates));
  provenance.Set("seed_start", static_cast<long long>(base_seed));
  provenance.WriteFor(tasks_path);
  provenance.WriteFor(counts_path);
  provenance.WriteFor(mask_path);

  std::cout << "\nFigure 5 experiments complete.\n  " << tasks_path << "\n  "
            << counts_path << "\n  " << mask_path << "\n";
}

}  // namespace experiments
}  // namespace coevolution

int main(int argc, char* argv[]) {
  coevolution::utils::CliParser cli(argc, argv);

  if (cli.HandleOptions(
          "Run Figure 5 Experiments (Curriculum Progression and Lineage "
          "Diversity)",
          {{"--epochs", "Number of simulation epochs per run", "10000"},
           {"--seed", "Base random number generator seed", "42"},
           {"--threads",
            "Number of worker threads (0 = auto-detect hardware concurrency)",
            "0"},
           {"--replicates",
            "Independent runs per condition, each with its own seed", "1"},
           {"--grid", "Grid size as HxW; the 32 niches scale with it",
            "512x1024"},
           {"--preset",
            "Label recorded in the provenance sidecar and the figure filename",
            "quick"},
           {"--output_dir", "Target output directory for CSV logs",
            "results/fig5"}})) {
    return 0;
  }

  int epochs = cli.Get<int>("epochs", 10000);
  uint64_t seed = cli.Get<uint64_t>("seed", 42ULL);
  int threads = cli.Get<int>("threads", 0);
  int replicates = cli.Get<int>("replicates", 1);
  coevolution::utils::CliParser::RequireNonNegative("epochs", epochs);
  coevolution::utils::CliParser::RequireNonNegative("threads", threads);
  coevolution::utils::CliParser::RequirePositive("replicates", replicates);
  std::string grid_spec = cli.Get<std::string>("grid", "512x1024");
  int grid_h = 0, grid_w = 0;
  if (!coevolution::utils::CliParser::ParseSize(grid_spec, &grid_h, &grid_w) ||
      !coevolution::ConfigureGrid(grid_h, grid_w)) {
    std::cerr << "error: --grid must be HxW with power-of-two dimensions"
              << " (e.g. 512x1024 or 256x128), got \"" << grid_spec << "\"\n";
    return 2;
  }
  std::string preset = cli.Get<std::string>("preset", "quick");
  std::string output_dir = cli.Get<std::string>("output_dir", "results/fig5");

  coevolution::utils::Provenance provenance("run_fig5_curriculum", argc, argv);
  provenance.Set("grid", grid_spec);
  provenance.Set("preset", preset);
  provenance.Set("threads", static_cast<long long>(threads));
  provenance.Set("solve_eval_frequency", 100LL);

  coevolution::experiments::RunFig5Experiments(
      epochs, seed, threads, replicates, output_dir, provenance);
  return 0;
}
