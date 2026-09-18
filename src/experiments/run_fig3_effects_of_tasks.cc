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
#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstring>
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
#include "sim/simulation.h"
#include "sim/thread_pool.h"
#include "utils/cli_parser.h"
#include "utils/csv_writer.h"
#include "utils/provenance.h"

namespace coevolution {
namespace experiments {

// One pass over the final grid producing both Figure 3 measurements.
//
// Fig 3A (Methods, "For the average execution length"): every program in the
// final grid gets one validation run with register D set to a single input x
// drawn uniformly from {0..15} independently per program, the partner half
// zeroed, and a budget of B instructions. The step count is recorded, and
// equals B when the program never halts; averaging over the grid gives one
// value per run.
//
// Fig 3B (Methods, "For the halting behavior"): attention is restricted to the
// programs whose validation run above returned the correct output. Each is then
// executed in two environments differing only in D -- the same x for the
// validation environment, zero for the interaction one -- and assigned to
// exactly one of four categories by where it halted. The categories are emitted
// as counts; percentages are derived when plotting.
//
// Both measurements are non-destructive: each execution starts from a fresh
// copy, so measuring the grid does not perturb it.
struct FinalGridStats {
  double sum_validation_steps = 0.0;
  long long n_programs = 0;
  long long n_filtered = 0;
  long long n_both = 0;
  long long n_validation_only = 0;
  long long n_interaction_only = 0;
  long long n_neither = 0;
};

FinalGridStats MeasureFinalGrid(const Grid& grid, ThreadPool& pool,
                                uint64_t run_seed) {
  constexpr int kGrain = 4096;
  int num_chunks = (kTotalPrograms + kGrain - 1) / kGrain;
  std::vector<FinalGridStats> chunk_stats(static_cast<size_t>(num_chunks));

  pool.ParallelFor(
      0, kTotalPrograms,
      [&grid, &chunk_stats, run_seed](int start, int end, int /*thread_id*/) {
        auto& stats = chunk_stats[static_cast<size_t>(start / kGrain)];
        // Seeded by chunk index so the sampled inputs do not depend on how the
        // work was scheduled.
        std::mt19937_64 rng(
            run_seed ^
            (static_cast<uint64_t>(start / kGrain) * 0x9e3779b97f4a7c15ULL) ^
            0xF163ULL);
        std::uniform_int_distribution<int> input_dist(0, 15);
        uint8_t tape_copy[kTapeLength];

        for (int idx = start; idx < end; ++idx) {
          const uint8_t* tape = grid.GetTape(idx);
          const uint8_t x = static_cast<uint8_t>(input_dist(rng));
          const int niche = Grid::GetNicheForIndex(idx);

          std::memcpy(tape_copy, tape, kTapeLength);
          ExecutionResult validation = ExecuteValidation(
              tape_copy, x, kMaxSteps, /*persist_writes=*/false);

          stats.sum_validation_steps += validation.steps_executed;
          stats.n_programs++;

          if (validation.output_e != EvaluateTask(niche, x)) {
            continue;  // Fig 3B considers only the programs correct on this x.
          }
          stats.n_filtered++;

          // Interaction environment: identical except that D is zero.
          std::memcpy(tape_copy, tape, kTapeLength);
          ExecutionResult interaction = ExecuteValidation(
              tape_copy, /*input_x=*/0, kMaxSteps, /*persist_writes=*/false);

          if (validation.halted && interaction.halted) {
            stats.n_both++;
          } else if (validation.halted) {
            stats.n_validation_only++;
          } else if (interaction.halted) {
            stats.n_interaction_only++;
          } else {
            stats.n_neither++;
          }
        }
      },
      kGrain);

  // Reduced in chunk order so the total does not depend on worker count.
  FinalGridStats total;
  for (const auto& c : chunk_stats) {
    total.sum_validation_steps += c.sum_validation_steps;
    total.n_programs += c.n_programs;
    total.n_filtered += c.n_filtered;
    total.n_both += c.n_both;
    total.n_validation_only += c.n_validation_only;
    total.n_interaction_only += c.n_interaction_only;
    total.n_neither += c.n_neither;
  }
  return total;
}

// Runs the metabolic penalty sweep (Figures 3A, 3B).
void RunFig3Experiments(bool penalty_sweep, int epochs, uint64_t base_seed,
                        int num_threads, int replicates,
                        const std::string& output_dir,
                        utils::Provenance& provenance) {
  std::cout << "=====================================================\n"
            << "Starting Figure 3 Experiments (Effects of Tasks)\n"
            << "Penalty Sweep: " << (penalty_sweep ? "true" : "false") << "\n"
            << "Epochs per run: " << epochs << ", Base Seed: " << base_seed
            << ", Replicates: " << replicates << ", Threads: " << num_threads
            << "\n"
            << "Output Dir: " << output_dir << "\n"
            << "=====================================================\n";

  size_t threads = (num_threads > 0) ? static_cast<size_t>(num_threads)
                                     : std::thread::hardware_concurrency();
  if (threads == 0) threads = 1;
  ThreadPool pool(threads);

  // The eight coefficients the paper sweeps over.
  std::vector<float> penalty_values;
  if (penalty_sweep) {
    penalty_values = {0.0f, 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f};
  } else {
    penalty_values = {kDefaultPenaltyCoeff};
  }

  std::string grid_csv_path = output_dir + "/fig3_final_grid.csv";
  utils::CsvWriter grid_writer(grid_csv_path,
                               {"run_id", "seed", "penalty_coeff", "max_epochs",
                                "mean_validation_steps", "n_programs"});

  std::string halting_csv_path = output_dir + "/fig3_halting.csv";
  utils::CsvWriter halting_writer(
      halting_csv_path,
      {"run_id", "seed", "penalty_coeff", "n_filtered", "n_both",
       "n_validation_only", "n_interaction_only", "n_neither"});

  for (float c_pen : penalty_values) {
    std::printf("\n>>> Evaluating Metabolic Penalty C = %.2f <<<\n", c_pen);

    for (int rep = 0; rep < replicates; ++rep) {
      // Seed depends only on the replicate index, so every penalty coefficient
      // sees the same set of initial grids and random streams. Folding c_pen in
      // here would confound the penalty effect with the RNG stream and destroy
      // the pairing across C that the sweep's rank statistics rely on.
      uint64_t run_seed = base_seed + static_cast<uint64_t>(rep) * 10007ULL;

      SimulationConfig config;
      config.penalty_coeff = c_pen;
      config.num_epochs = epochs;
      config.seed = run_seed;
      config.num_threads = static_cast<int>(threads);

      Simulation sim(config);
      for (int epoch = 0; epoch < epochs; ++epoch) {
        sim.StepEpoch(epoch);
      }

      FinalGridStats stats = MeasureFinalGrid(sim.grid(), pool, run_seed);
      double mean_steps = (stats.n_programs > 0)
                              ? stats.sum_validation_steps /
                                    static_cast<double>(stats.n_programs)
                              : 0.0;

      grid_writer.WriteRow(rep, run_seed, c_pen, epochs, mean_steps,
                           stats.n_programs);
      halting_writer.WriteRow(rep, run_seed, c_pen, stats.n_filtered,
                              stats.n_both, stats.n_validation_only,
                              stats.n_interaction_only, stats.n_neither);

      std::printf(
          "C: %.1f | Rep %d/%d | mean validation steps: %6.1f | "
          "correct on x: %lld | halt both/val/int/neither: "
          "%lld/%lld/%lld/%lld\n",
          c_pen, rep + 1, replicates, mean_steps, stats.n_filtered,
          stats.n_both, stats.n_validation_only, stats.n_interaction_only,
          stats.n_neither);
    }
  }

  provenance.Set("measurement", std::string("penalty_sweep"));
  provenance.Set("max_epochs", static_cast<long long>(epochs));
  provenance.Set("n_replicates", static_cast<long long>(replicates));
  provenance.Set("seed_start", static_cast<long long>(base_seed));
  provenance.WriteFor(grid_csv_path);
  provenance.WriteFor(halting_csv_path);

  std::cout << "\nFigure 3 experiments complete.\n  " << grid_csv_path << "\n  "
            << halting_csv_path << "\n";
}

}  // namespace experiments
}  // namespace coevolution

int main(int argc, char* argv[]) {
  coevolution::utils::CliParser cli(argc, argv);

  if (cli.HandleOptions(
          "Run Figure 3 Experiments (Effects of Tasks and Metabolic Penalties)",
          {{"--penalty_sweep",
            "Sweep metabolic penalty C in [0.0, 0.7] (Fig 3A)", "true"},
           {"--epochs", "Number of simulation epochs per replicate", "2000"},
           {"--seed", "Base random number generator seed", "42"},
           {"--threads",
            "Number of worker threads (0 = auto-detect hardware concurrency)",
            "0"},
           {"--replicates",
            "Number of independent replicates per parameter setting", "5"},
           {"--grid", "Grid size as HxW; the 32 niches scale with it",
            "512x1024"},
           {"--preset",
            "Label recorded in the provenance sidecar and the figure filename",
            "quick"},
           {"--output_dir", "Target output directory for CSV logs",
            "results/fig3"}})) {
    return 0;
  }

  bool penalty_sweep = cli.GetFlag("penalty_sweep", true);
  int epochs = cli.Get<int>("epochs", 2000);
  uint64_t seed = cli.Get<uint64_t>("seed", 42ULL);
  int threads = cli.Get<int>("threads", 0);
  int replicates = cli.Get<int>("replicates", 5);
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
  std::string output_dir = cli.Get<std::string>("output_dir", "results/fig3");

  coevolution::utils::Provenance provenance("run_fig3_effects_of_tasks", argc,
                                            argv);
  provenance.Set("grid", grid_spec);
  provenance.Set("preset", preset);
  provenance.Set("threads", static_cast<long long>(threads));
  provenance.Set("n_niches", static_cast<long long>(coevolution::kNumNiches));
  provenance.Set("instruction_budget",
                 static_cast<long long>(coevolution::kMaxSteps));

  coevolution::experiments::RunFig3Experiments(
      penalty_sweep, epochs, seed, threads, replicates, output_dir, provenance);

  return 0;
}
