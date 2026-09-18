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
#include <cstring>
#include <functional>
#include <iostream>
#include <numeric>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "core/execution.h"
#include "core/types.h"
#include "sim/simulation.h"
#include "sim/thread_pool.h"
#include "utils/cli_parser.h"
#include "utils/csv_writer.h"
#include "utils/provenance.h"

namespace coevolution {
namespace experiments {

// Canonical genome templates
struct CanonicalGenome {
  std::string name;
  std::array<uint8_t, kTapeLength> bytes;
};

// The three canonical replicators the robustness comparison seeds from, per
// Methods "Replicator robustness to mutations". The LDIR tape's trailing 28
// bytes are filled per trial with fresh random bytes rather than stored here:
// LDIR copies all 32 bytes verbatim, so that region rides along untouched, and
// fixing it to zeros would understate how much arbitrary content survives.
std::vector<CanonicalGenome> GetCanonicalGenomes() {
  std::vector<CanonicalGenome> genomes;

  CanonicalGenome ldir;
  ldir.name = "LDIR";
  ldir.bytes.fill(0);
  const uint8_t ldir_bytes[4] = {0x1E, 0x20, 0xED, 0xB0};
  std::memcpy(ldir.bytes.data(), ldir_bytes, sizeof(ldir_bytes));
  genomes.push_back(ldir);

  CanonicalGenome ldd_loop;
  ldd_loop.name = "LDD";
  ldd_loop.bytes.fill(0);
  const uint8_t ldd_bytes[11] = {0x2E, 0x1F, 0x1E, 0x3F, 0x0E, 0x20,
                                 0xED, 0xA8, 0x28, 0xFC, 0x76};
  std::memcpy(ldd_loop.bytes.data(), ldd_bytes, sizeof(ldd_bytes));
  genomes.push_back(ldd_loop);

  CanonicalGenome lp;
  lp.name = "LoadPush";
  for (int i = 0; i < 16; ++i) {
    lp.bytes[2 * i] = 0x01;
    lp.bytes[2 * i + 1] = 0xC5;
  }
  genomes.push_back(lp);

  return genomes;
}

// Number of trailing bytes of the LDIR seed filled with fresh random content.
constexpr int kLdirRandomFillStart = 4;

// Runs population dynamics simulation (Figures 2D, 2E).
//
// Emits one row per (run, epoch, replicator variant). Family totals are the sum
// over variants and are derived when plotting rather than stored, so the
// paper's definition stays visible and auditable; the same reason the counts
// are written raw rather than as fractions of the population.
void RunDynamicsMode(int epochs, uint64_t seed, int num_threads, int replicates,
                     const std::string& output_dir,
                     utils::Provenance& provenance) {
  std::cout << "=====================================================\n"
            << "Starting Spontaneous Replication Dynamics Experiment\n"
            << "Epochs: " << epochs << ", Seed: " << seed
            << ", Replicates: " << replicates << ", Threads: " << num_threads
            << "\n"
            << "Arms: {tasks, no tasks} x {LDIR allowed, LDIR blocked}\n"
            << "Output: " << output_dir << "/fig2_dynamics.csv\n"
            << "=====================================================\n";

  std::string csv_path = output_dir + "/fig2_dynamics.csv";
  utils::CsvWriter writer(
      csv_path, {"run_id", "seed", "tasks_enabled", "ldir_blocked", "epoch",
                 "variant", "count", "total_programs", "tasks_solved"});

  const char* kVariantNames[8] = {"ldir",  "lddr",  "ldi",   "ldd",
                                  "lp_bc", "lp_de", "lp_hl", "lp_hl2"};

  // Both figures are comparisons, so every arm is produced together: 2D
  // contrasts tasks against no tasks, and 2E repeats that with the LDIR-family
  // instructions masked. Running them in one invocation keeps them in one file
  // under a single seed series, rather than in separate files that would
  // overwrite each other or silently pair runs that never shared a seed.
  for (bool disable_ldir : {false, true}) {
    for (bool tasks_enabled : {true, false}) {
      for (int run = 0; run < replicates; ++run) {
        uint64_t run_seed = seed + static_cast<uint64_t>(run);

        SimulationConfig config;
        config.num_epochs = epochs;
        config.seed = run_seed;
        config.num_threads = num_threads;
        config.disable_ldir = disable_ldir;
        config.tasks_enabled = tasks_enabled;
        config.output_dir = output_dir;

        Simulation sim(config);

        for (int epoch = 0; epoch < epochs; ++epoch) {
          EpochMetrics m = sim.StepEpoch(epoch);
          const auto& c = m.replicator_counts;
          const int values[8] = {c.count_ldir,  c.count_lddr,  c.count_ldi,
                                 c.count_ldd,   c.count_lp_bc, c.count_lp_de,
                                 c.count_lp_hl, c.count_lp_hl2};

          for (int v = 0; v < 8; ++v) {
            writer.WriteRow(run, run_seed, tasks_enabled ? 1 : 0,
                            disable_ldir ? 1 : 0, epoch, kVariantNames[v],
                            values[v], c.total_programs, m.solved_niches_count);
          }

          if (epoch % 100 == 0 || epoch == epochs - 1) {
            std::printf(
                "[ldir_blocked=%d tasks=%d] Run %2d | Epoch %5d / %5d | "
                "Replicators: %6d | Solved: %2d\n",
                disable_ldir ? 1 : 0, tasks_enabled ? 1 : 0, run, epoch, epochs,
                c.total_replicators, m.solved_niches_count);
          }
        }
      }
    }
  }

  provenance.Set("measurement", std::string("dynamics"));
  provenance.Set("max_epochs", static_cast<long long>(epochs));
  provenance.Set("n_replicates", static_cast<long long>(replicates));
  provenance.Set("seed_start", static_cast<long long>(seed));
  provenance.Set("arms", std::string("tasks x ldir_blocked, all four"));
  provenance.WriteFor(csv_path);

  std::cout << "Dynamics experiment completed. Output saved to: " << csv_path
            << "\n";
}

// Runs mutational robustness analysis (Figure 2F).
//
// Per Methods "Replicator robustness to mutations": a trial is n successive
// mutate-then-replicate cycles. Each cycle mutates one uniformly chosen byte of
// the current genome, places it in the first half of a 2l-byte tape with the
// second half zeroed, executes under the interaction register initialisation,
// and carries the first half of the result forward. The trial succeeds when, on
// the final cycle, the second half is byte-for-byte identical to the
// post-execution first half. The mutation position is drawn afresh each cycle,
// so the same byte can be hit twice and a replacement can coincide with the
// original.
void RunRobustnessMode(int trials, uint64_t seed, int num_threads,
                       const std::string& output_dir,
                       utils::Provenance& provenance) {
  std::cout << "=====================================================\n"
            << "Starting Replicator Mutational Robustness Experiment\n"
            << "Trials per condition: " << trials << ", Seed: " << seed
            << ", Threads: " << num_threads << "\n"
            << "Output: " << output_dir << "/fig2_robustness.csv\n"
            << "=====================================================\n";

  size_t threads = (num_threads > 0) ? static_cast<size_t>(num_threads)
                                     : std::thread::hardware_concurrency();
  if (threads == 0) threads = 1;
  ThreadPool pool(threads);

  auto genomes = GetCanonicalGenomes();
  const std::vector<int> mutation_levels = {1, 4, 8};

  std::string csv_path = output_dir + "/fig2_robustness.csv";
  utils::CsvWriter writer(csv_path, {"replicator_type", "num_mutations",
                                     "trial_id", "seed", "intact_replication"});

  for (const auto& g : genomes) {
    for (int k_mut : mutation_levels) {
      // One slot per trial, so the result does not depend on how the trials
      // were distributed over workers.
      std::vector<uint8_t> intact(static_cast<size_t>(trials), 0);

      pool.ParallelFor(
          0, trials,
          [&g, &intact, k_mut, seed](int start, int end, int /*thread_id*/) {
            std::array<uint8_t, kTapeLength> genome;
            uint8_t partner[kTapeLength];

            for (int t = start; t < end; ++t) {
              // Seeded by trial index alone: reproducible regardless of thread
              // count or how chunks happen to be scheduled.
              std::mt19937_64 rng(
                  seed ^
                  (static_cast<uint64_t>(k_mut) * 0x9e3779b97f4a7c15ULL) ^
                  (static_cast<uint64_t>(t) * 0x517cc1b727220a95ULL) ^
                  std::hash<std::string>{}(g.name));
              std::uniform_int_distribution<int> byte_val(0, 255);
              std::uniform_int_distribution<int> byte_pos(0, kTapeLength - 1);

              genome = g.bytes;
              if (g.name == "LDIR") {
                for (int b = kLdirRandomFillStart; b < kTapeLength; ++b) {
                  genome[b] = static_cast<uint8_t>(byte_val(rng));
                }
              }

              bool replicated = false;
              for (int cycle = 0; cycle < k_mut; ++cycle) {
                genome[byte_pos(rng)] = static_cast<uint8_t>(byte_val(rng));
                std::memset(partner, 0, sizeof(partner));
                ExecuteInteraction(genome.data(), partner, kMaxSteps,
                                   /*disable_ldir=*/false,
                                   /*hardwired_copy=*/false);
                // ExecuteInteraction writes both halves back, so genome now
                // holds the post-execution first half, which is what carries
                // into the next cycle and what the partner is compared to.
                replicated =
                    (std::memcmp(genome.data(), partner, kTapeLength) == 0);
              }
              intact[static_cast<size_t>(t)] = replicated ? 1 : 0;
            }
          },
          256);

      int retained = 0;
      for (int t = 0; t < trials; ++t) {
        writer.WriteRow(g.name, k_mut, t, seed,
                        static_cast<int>(intact[static_cast<size_t>(t)]));
        retained += intact[static_cast<size_t>(t)];
      }

      std::printf("Genome: %-10s | Mut: %d | Intact: %5d / %5d (%6.2f%%)\n",
                  g.name.c_str(), k_mut, retained, trials,
                  100.0 * retained / std::max(1, trials));
    }
  }

  provenance.Set("measurement", std::string("robustness"));
  provenance.Set("trials_per_condition", static_cast<long long>(trials));
  provenance.Set("seed_start", static_cast<long long>(seed));
  provenance.WriteFor(csv_path);

  std::cout << "\nRobustness experiment completed. Output saved to: "
            << csv_path << "\n";
}

}  // namespace experiments
}  // namespace coevolution

int main(int argc, char* argv[]) {
  coevolution::utils::CliParser cli(argc, argv);

  if (cli.HandleOptions(
          "Run Figure 2 Spontaneous Replication Experiments (Figures 2D, 2E, "
          "2F)",
          {{"--mode",
            "Execution mode: 'dynamics' (Fig 2D/2E) or 'robustness' (Fig 2F)",
            "dynamics"},
           {"--epochs", "Number of simulation epochs for dynamics mode",
            "5000"},
           {"--seed", "Random number generator seed", "42"},
           {"--threads",
            "Number of worker threads (0 = auto-detect hardware concurrency)",
            "0"},
           {"--replicates", "Independent runs, each with its own seed", "1"},
           {"--trials",
            "Mutation-and-replication trials per condition for robustness mode",
            "100"},
           {"--grid", "Grid size as HxW; the 32 niches scale with it",
            "512x1024"},
           {"--preset",
            "Label recorded in the provenance sidecar and the figure filename",
            "quick"},
           {"--output_dir", "Target output directory for CSV logs",
            "results/fig2"}})) {
    return 0;
  }

  std::string mode = cli.Get<std::string>("mode", "dynamics");
  int epochs = cli.Get<int>("epochs", 5000);
  uint64_t seed = cli.Get<uint64_t>("seed", 42ULL);
  int threads = cli.Get<int>("threads", 0);
  int replicates = cli.Get<int>("replicates", 1);
  int trials = cli.Get<int>("trials", 100);
  coevolution::utils::CliParser::RequireNonNegative("epochs", epochs);
  coevolution::utils::CliParser::RequireNonNegative("threads", threads);
  coevolution::utils::CliParser::RequirePositive("replicates", replicates);
  coevolution::utils::CliParser::RequirePositive("trials", trials);
  std::string grid_spec = cli.Get<std::string>("grid", "512x1024");
  int grid_h = 0, grid_w = 0;
  if (!coevolution::utils::CliParser::ParseSize(grid_spec, &grid_h, &grid_w) ||
      !coevolution::ConfigureGrid(grid_h, grid_w)) {
    std::cerr << "error: --grid must be HxW with power-of-two dimensions"
              << " (e.g. 512x1024 or 256x128), got \"" << grid_spec << "\"\n";
    return 2;
  }
  std::string preset = cli.Get<std::string>("preset", "quick");
  std::string output_dir = cli.Get<std::string>("output_dir", "results/fig2");

  coevolution::utils::Provenance provenance("run_fig2_spontaneous_replication",
                                            argc, argv);
  provenance.Set("grid", grid_spec);
  provenance.Set("preset", preset);
  provenance.Set("threads", static_cast<long long>(threads));
  provenance.Set("grid_rows", static_cast<long long>(coevolution::kGridHeight));
  provenance.Set("grid_cols", static_cast<long long>(coevolution::kGridWidth));
  provenance.Set("n_niches", static_cast<long long>(coevolution::kNumNiches));
  provenance.Set("instruction_budget",
                 static_cast<long long>(coevolution::kMaxSteps));

  if (mode == "dynamics") {
    coevolution::experiments::RunDynamicsMode(epochs, seed, threads, replicates,
                                              output_dir, provenance);
  } else if (mode == "robustness") {
    coevolution::experiments::RunRobustnessMode(trials, seed, threads,
                                                output_dir, provenance);
  } else {
    std::cerr << "Unknown mode: " << mode
              << ". Expected 'dynamics' or 'robustness'.\n";
    return 1;
  }

  return 0;
}
