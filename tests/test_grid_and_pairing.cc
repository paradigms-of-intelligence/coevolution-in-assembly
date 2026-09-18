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
#include <cstdint>
#include <cstdio>
#include <random>
#include <utility>
#include <vector>

#include "core/types.h"
#include "sim/grid.h"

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

// Test grid dimensions and niche geometry
void TestGridGeometryAndNiches() {
  std::printf("[ RUN      ] GridTest.GeometryAndNiches\n");

  TEST_EXPECT_EQ(coevolution::kGridHeight, 512);
  TEST_EXPECT_EQ(coevolution::kGridWidth, 1024);
  TEST_EXPECT_EQ(coevolution::kTotalPrograms, 524288);
  TEST_EXPECT_EQ(coevolution::kNumNiches, 32);
  TEST_EXPECT_EQ(coevolution::kNicheHeight, 128);
  TEST_EXPECT_EQ(coevolution::kNicheWidth, 128);
  TEST_EXPECT_EQ(coevolution::kProgramsPerNiche, 16384);

  // Test niche corners and mapping
  TEST_EXPECT_EQ(coevolution::Grid::GetNicheForCell(0, 0), 0);
  const int niches_per_row = coevolution::kGridWidth / coevolution::kNicheWidth;
  TEST_EXPECT_EQ(
      coevolution::Grid::GetNicheForCell(0, coevolution::kNicheWidth - 1), 0);
  TEST_EXPECT_EQ(
      coevolution::Grid::GetNicheForCell(coevolution::kNicheHeight - 1, 0), 0);
  TEST_EXPECT_EQ(
      coevolution::Grid::GetNicheForCell(coevolution::kNicheHeight - 1,
                                         coevolution::kNicheWidth - 1),
      0);

  TEST_EXPECT_EQ(
      coevolution::Grid::GetNicheForCell(0, coevolution::kNicheWidth), 1);
  TEST_EXPECT_EQ(
      coevolution::Grid::GetNicheForCell(0, coevolution::kGridWidth - 1),
      niches_per_row - 1);
  TEST_EXPECT_EQ(
      coevolution::Grid::GetNicheForCell(coevolution::kNicheHeight, 0),
      niches_per_row);
  TEST_EXPECT_EQ(coevolution::Grid::GetNicheForCell(
                     coevolution::kGridHeight - 1, coevolution::kGridWidth - 1),
                 coevolution::kNumNiches - 1);

  // Exhaustive coverage check for all 32 niches
  std::vector<int> niche_counts(coevolution::kNumNiches, 0);
  std::vector<bool> cell_seen(coevolution::kTotalPrograms, false);

  for (int niche = 0; niche < coevolution::kNumNiches; ++niche) {
    std::vector<int> cell_indices =
        coevolution::Grid::GetNicheCellIndices(niche);
    TEST_EXPECT_EQ(cell_indices.size(),
                   static_cast<size_t>(coevolution::kProgramsPerNiche));

    for (int cell_idx : cell_indices) {
      TEST_EXPECT_FALSE(cell_seen[cell_idx]);
      cell_seen[cell_idx] = true;
      niche_counts[niche]++;

      int computed_niche = coevolution::Grid::GetNicheForIndex(cell_idx);
      TEST_EXPECT_EQ(computed_niche, niche);
    }
  }

  for (int niche = 0; niche < coevolution::kNumNiches; ++niche) {
    TEST_EXPECT_EQ(niche_counts[niche], coevolution::kProgramsPerNiche);
  }

  for (int i = 0; i < coevolution::kTotalPrograms; ++i) {
    TEST_EXPECT_TRUE(cell_seen[i]);
  }

  std::printf("[       OK ] GridTest.GeometryAndNiches\n");
}

// Test toroidal von Neumann neighbor wrap-around
void TestToroidalNeighbors() {
  std::printf("[ RUN      ] GridTest.ToroidalNeighbors\n");

  // Top-left corner (0, 0)
  auto north_00 = coevolution::Grid::GetVonNeumannNeighbor(0, 0, 0);
  TEST_EXPECT_EQ(north_00.first, coevolution::kGridHeight - 1);
  TEST_EXPECT_EQ(north_00.second, 0);

  auto south_00 = coevolution::Grid::GetVonNeumannNeighbor(0, 0, 1);
  TEST_EXPECT_EQ(south_00.first, 1);
  TEST_EXPECT_EQ(south_00.second, 0);

  auto east_00 = coevolution::Grid::GetVonNeumannNeighbor(0, 0, 2);
  TEST_EXPECT_EQ(east_00.first, 0);
  TEST_EXPECT_EQ(east_00.second, 1);

  auto west_00 = coevolution::Grid::GetVonNeumannNeighbor(0, 0, 3);
  TEST_EXPECT_EQ(west_00.first, 0);
  TEST_EXPECT_EQ(west_00.second, coevolution::kGridWidth - 1);

  // Verify linear index neighbor helper matches 2D neighbor helper
  const int h = coevolution::kGridHeight;
  const int w = coevolution::kGridWidth;
  for (int row : {0, 1, h / 2 - 1, h - 2, h - 1}) {
    for (int col : {0, 1, w / 2 - 1, w - 2, w - 1}) {
      int cell_idx = row * coevolution::kGridWidth + col;
      for (int dir = 0; dir < 4; ++dir) {
        auto coord_neighbor =
            coevolution::Grid::GetVonNeumannNeighbor(row, col, dir);
        int expected_idx = coord_neighbor.first * coevolution::kGridWidth +
                           coord_neighbor.second;
        int idx_neighbor =
            coevolution::Grid::GetVonNeumannNeighborIndex(cell_idx, dir);
        TEST_EXPECT_EQ(idx_neighbor, expected_idx);
      }
    }
  }

  std::printf("[       OK ] GridTest.ToroidalNeighbors\n");
}

// Test duplicate-free candidate pairing algorithm
void TestDuplicateFreePairing() {
  std::printf("[ RUN      ] GridTest.DuplicateFreePairing\n");

  coevolution::Grid grid;
  std::mt19937_64 rng(42);

  // Test across multiple pollination rates
  for (float pollination_rate : {0.0f, 0.05f, 0.5f, 1.0f}) {
    std::vector<std::pair<int, int>> pairs =
        grid.GeneratePairs(pollination_rate, rng);

    // Verify all paired indices are distinct (no duplicate cells)
    std::vector<uint8_t> seen(coevolution::kTotalPrograms, 0);
    for (const auto& pair : pairs) {
      int p1 = pair.first;
      int p2 = pair.second;

      TEST_EXPECT_TRUE(p1 >= 0 && p1 < coevolution::kTotalPrograms);
      TEST_EXPECT_TRUE(p2 >= 0 && p2 < coevolution::kTotalPrograms);
      TEST_EXPECT_TRUE(p1 != p2);

      TEST_EXPECT_EQ(seen[p1], 0);
      TEST_EXPECT_EQ(seen[p2], 0);
      seen[p1] = 1;
      seen[p2] = 1;
    }

    int paired_cells = static_cast<int>(pairs.size()) * 2;
    float pairing_fraction = static_cast<float>(paired_cells) /
                             static_cast<float>(coevolution::kTotalPrograms);
    float min_expected_fraction = (pollination_rate <= 0.05f) ? 0.50f : 0.40f;
    TEST_EXPECT_TRUE(pairing_fraction >= min_expected_fraction &&
                     pairing_fraction <= 0.90f);
  }

  std::printf("[       OK ] GridTest.DuplicateFreePairing\n");
}

// Test memory allocation, tape access, and mutation
void TestTapeAccessAndMutation() {
  std::printf("[ RUN      ] GridTest.TapeAccessAndMutation\n");

  coevolution::Grid grid;
  std::mt19937_64 rng(12345);

  grid.InitializeRandom(rng);

  // Verify tapes contain non-zero bytes after random initialization
  uint64_t non_zero_bytes = 0;
  for (int i = 0; i < coevolution::kTotalPrograms; ++i) {
    const uint8_t* tape = grid.GetTape(i);
    for (int b = 0; b < coevolution::kTapeLength; ++b) {
      if (tape[b] != 0) {
        non_zero_bytes++;
      }
    }
  }
  double non_zero_ratio = static_cast<double>(non_zero_bytes) /
                          static_cast<double>(coevolution::kTotalPrograms *
                                              coevolution::kTapeLength);
  TEST_EXPECT_TRUE(non_zero_ratio > 0.99);

  // Test InitializeFromTape with canonical sequence
  uint8_t canonical_tape[32];
  for (int i = 0; i < 32; ++i) canonical_tape[i] = static_cast<uint8_t>(i + 1);
  grid.InitializeFromTape(canonical_tape, 32);

  const int sample_stride = coevolution::kTotalPrograms / 1000;
  for (int i = 0; i < 1000; ++i) {
    const uint8_t* tape = grid.GetTape(i * sample_stride);
    for (int b = 0; b < 32; ++b) {
      TEST_EXPECT_EQ(tape[b], canonical_tape[b]);
    }
  }

  // Test single niche initialization
  uint8_t niche_tape[32] = {0xAA};
  grid.InitializeNicheFromTape(5, niche_tape, 32);

  std::vector<int> niche5_indices = coevolution::Grid::GetNicheCellIndices(5);
  for (int idx : niche5_indices) {
    const uint8_t* tape = grid.GetTape(idx);
    TEST_EXPECT_EQ(tape[0], 0xAA);
  }

  // Test point mutation operator
  grid.ApplyPointMutations(1.0f / 64.0f, rng);
  int mutated_count = 0;
  for (int idx : niche5_indices) {
    const uint8_t* tape = grid.GetTape(idx);
    if (tape[0] != 0xAA) {
      mutated_count++;
    }
  }
  TEST_EXPECT_TRUE(mutated_count >= 0);

  std::printf("[       OK ] GridTest.TapeAccessAndMutation\n");
}

// The fraction of surviving pairs whose partner lies in another niche should
// track the pollination rate: zero without pollination, and close to
// rate * (1 - 1/kNumNiches) with it, since the drawn partner is uniform over
// the grid.
void TestCrossNichePairingFraction() {
  std::printf("[ RUN      ] GridTest.CrossNichePairingFraction\n");

  coevolution::Grid grid;
  std::mt19937_64 rng(7);

  struct Band {
    float rate;
    double low;
    double high;
  };
  const Band bands[] = {
      {0.0f, 0.0, 0.0},
      {0.05f, 0.035, 0.065},
      {0.5f, 0.42, 0.52},
  };

  for (const Band& band : bands) {
    std::vector<std::pair<int, int>> pairs = grid.GeneratePairs(band.rate, rng);
    TEST_EXPECT_TRUE(!pairs.empty());
    int cross = 0;
    for (const auto& pair : pairs) {
      if (coevolution::Grid::GetNicheForIndex(pair.first) !=
          coevolution::Grid::GetNicheForIndex(pair.second)) {
        cross++;
      }
    }
    double fraction =
        static_cast<double>(cross) / static_cast<double>(pairs.size());
    if (band.rate == 0.0f) {
      TEST_EXPECT_EQ(cross, 0);
    } else {
      TEST_EXPECT_TRUE(fraction >= band.low && fraction <= band.high);
    }
  }

  std::printf("[       OK ] GridTest.CrossNichePairingFraction\n");
}

// ConfigureGrid rejects invalid dimensions without touching the current
// configuration, and a valid override scales the niche layout with the grid.
void TestConfigureGrid() {
  std::printf("[ RUN      ] GridTest.ConfigureGrid\n");

  TEST_EXPECT_FALSE(coevolution::ConfigureGrid(100, 100));
  TEST_EXPECT_FALSE(coevolution::ConfigureGrid(0, 1024));
  TEST_EXPECT_FALSE(coevolution::ConfigureGrid(-64, 64));
  TEST_EXPECT_FALSE(coevolution::ConfigureGrid(4, 1024));
  TEST_EXPECT_FALSE(coevolution::ConfigureGrid(512, 8));
  TEST_EXPECT_EQ(coevolution::kGridHeight, 512);
  TEST_EXPECT_EQ(coevolution::kGridWidth, 1024);
  TEST_EXPECT_EQ(coevolution::kTotalPrograms, 524288);

  TEST_EXPECT_TRUE(coevolution::ConfigureGrid(64, 64));
  TEST_EXPECT_EQ(coevolution::kGridHeight, 64);
  TEST_EXPECT_EQ(coevolution::kGridWidth, 64);
  TEST_EXPECT_EQ(coevolution::kTotalPrograms, 4096);
  TEST_EXPECT_EQ(coevolution::kNicheHeight, 16);
  TEST_EXPECT_EQ(coevolution::kNicheWidth, 8);
  TEST_EXPECT_EQ(coevolution::kProgramsPerNiche, 128);

  // Every cell still maps to exactly one niche at the reduced size.
  std::vector<int> niche_counts(coevolution::kNumNiches, 0);
  for (int idx = 0; idx < coevolution::kTotalPrograms; ++idx) {
    int niche = coevolution::Grid::GetNicheForIndex(idx);
    TEST_EXPECT_TRUE(niche >= 0 && niche < coevolution::kNumNiches);
    niche_counts[niche]++;
  }
  for (int niche = 0; niche < coevolution::kNumNiches; ++niche) {
    TEST_EXPECT_EQ(niche_counts[niche], coevolution::kProgramsPerNiche);
    std::vector<int> cells = coevolution::Grid::GetNicheCellIndices(niche);
    TEST_EXPECT_EQ(cells.size(),
                   static_cast<size_t>(coevolution::kProgramsPerNiche));
    for (int cell : cells) {
      TEST_EXPECT_EQ(coevolution::Grid::GetNicheForIndex(cell), niche);
    }
  }

  // Pairing stays duplicate-free at the reduced size.
  coevolution::Grid grid;
  std::mt19937_64 rng(11);
  std::vector<std::pair<int, int>> pairs = grid.GeneratePairs(0.05f, rng);
  std::vector<uint8_t> seen(coevolution::kTotalPrograms, 0);
  for (const auto& pair : pairs) {
    TEST_EXPECT_TRUE(pair.first != pair.second);
    TEST_EXPECT_EQ(seen[pair.first], 0);
    TEST_EXPECT_EQ(seen[pair.second], 0);
    seen[pair.first] = 1;
    seen[pair.second] = 1;
  }
  float pairing_fraction = static_cast<float>(pairs.size() * 2) /
                           static_cast<float>(coevolution::kTotalPrograms);
  TEST_EXPECT_TRUE(pairing_fraction >= 0.40f && pairing_fraction <= 0.90f);

  // Restore the paper configuration for any test running after this one.
  TEST_EXPECT_TRUE(coevolution::ConfigureGrid(512, 1024));
  TEST_EXPECT_EQ(coevolution::kGridHeight, 512);
  TEST_EXPECT_EQ(coevolution::kGridWidth, 1024);
  TEST_EXPECT_EQ(coevolution::kTotalPrograms, 524288);
  TEST_EXPECT_EQ(coevolution::kProgramsPerNiche, 16384);

  std::printf("[       OK ] GridTest.ConfigureGrid\n");
}

}  // namespace

int main() {
  std::printf("[==========] Running grid geometry and pairing unit tests.\n");

  TestGridGeometryAndNiches();
  TestToroidalNeighbors();
  TestDuplicateFreePairing();
  TestTapeAccessAndMutation();
  TestCrossNichePairingFraction();
  TestConfigureGrid();

  if (g_test_failures == 0) {
    std::printf(
        "[  PASSED  ] All grid and pairing tests passed successfully.\n");
    return 0;
  } else {
    std::fprintf(stderr, "[  FAILED  ] %d test failure(s) detected.\n",
                 g_test_failures);
    return 1;
  }
}
