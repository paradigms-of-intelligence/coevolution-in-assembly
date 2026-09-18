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
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "core/types.h"
#include "sim/grid.h"
#include "sim/lineage_tracker.h"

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

#define TEST_EXPECT_NEAR(a, b, tol)                                          \
  do {                                                                       \
    double diff = std::abs(static_cast<double>(a) - static_cast<double>(b)); \
    if (diff > (tol)) {                                                      \
      std::fprintf(                                                          \
          stderr, "%s:%d: Failure: Expected %s ~= %s (diff %f > tol %f)\n",  \
          __FILE__, __LINE__, #a, #b, diff, static_cast<double>(tol));       \
      g_test_failures++;                                                     \
    }                                                                        \
  } while (0)

// Test initial ancestry labels and identity contribution matrix at epoch 0
void TestLineageInitialization() {
  std::printf("[ RUN      ] LineageTest.Initialization\n");

  coevolution::LineageTracker tracker;

  // Verify all 524,288 programs start with their geometric niche ID
  for (int niche = 0; niche < coevolution::kNumNiches; ++niche) {
    std::vector<int> cell_indices =
        coevolution::Grid::GetNicheCellIndices(niche);
    for (int cell_idx : cell_indices) {
      TEST_EXPECT_EQ(tracker.GetAncestry(cell_idx), niche);
    }
  }

  // Raw counts at initialization should be perfectly diagonal
  auto raw_counts = tracker.ComputeRawAncestorCounts();
  for (int i = 0; i < coevolution::kNumNiches; ++i) {
    for (int j = 0; j < coevolution::kNumNiches; ++j) {
      if (i == j) {
        TEST_EXPECT_EQ(raw_counts[i][j], coevolution::kProgramsPerNiche);
      } else {
        TEST_EXPECT_EQ(raw_counts[i][j], 0);
      }
    }
  }

  // Normalized ancestor contribution matrix should be identity matrix
  auto matrix = tracker.ComputeAncestorContributionMatrix();
  for (int i = 0; i < coevolution::kNumNiches; ++i) {
    float row_sum = 0.0f;
    for (int j = 0; j < coevolution::kNumNiches; ++j) {
      row_sum += matrix[i][j];
      if (i == j) {
        TEST_EXPECT_NEAR(matrix[i][j], 1.0f, 1e-6);
      } else {
        TEST_EXPECT_NEAR(matrix[i][j], 0.0f, 1e-6);
      }
    }
    TEST_EXPECT_NEAR(row_sum, 1.0f, 1e-5);
  }

  std::printf("[       OK ] LineageTest.Initialization\n");
}

// Test lineage label replacement and migration dynamics
void TestLineageReplacementAndMatrix() {
  std::printf("[ RUN      ] LineageTest.ReplacementAndMatrix\n");

  coevolution::LineageTracker tracker;

  // Simulate cross-niche pollination: 4,096 programs in niche 1 replaced by
  // lineage from niche 0
  std::vector<int> niche0_cells = coevolution::Grid::GetNicheCellIndices(0);
  std::vector<int> niche1_cells = coevolution::Grid::GetNicheCellIndices(1);

  int replace_count = 4096;  // 25% of niche 1
  for (int i = 0; i < replace_count; ++i) {
    tracker.RecordReplacement(niche0_cells[i], niche1_cells[i]);
  }

  // Check updated labels in niche 1
  for (int i = 0; i < replace_count; ++i) {
    TEST_EXPECT_EQ(tracker.GetAncestry(niche1_cells[i]), 0);
  }
  for (int i = replace_count; i < coevolution::kProgramsPerNiche; ++i) {
    TEST_EXPECT_EQ(tracker.GetAncestry(niche1_cells[i]), 1);
  }

  // Check ancestor contribution matrix
  auto matrix = tracker.ComputeAncestorContributionMatrix();

  // Niche 0 should still be 100% niche 0
  TEST_EXPECT_NEAR(matrix[0][0], 1.0f, 1e-6);

  // Niche 1 should now be 25% niche 0 and 75% niche 1
  TEST_EXPECT_NEAR(matrix[1][0], 0.25f, 1e-6);
  TEST_EXPECT_NEAR(matrix[1][1], 0.75f, 1e-6);

  // Verify all rows sum to 1.0f
  for (int i = 0; i < coevolution::kNumNiches; ++i) {
    float row_sum = 0.0f;
    for (int j = 0; j < coevolution::kNumNiches; ++j) {
      row_sum += matrix[i][j];
    }
    TEST_EXPECT_NEAR(row_sum, 1.0f, 1e-5);
  }

  // Check min-max normalized matrix
  auto norm_matrix = tracker.ComputeMinMaxNormalizedMatrix();
  TEST_EXPECT_TRUE(norm_matrix[1][0] >= 0.0f && norm_matrix[1][0] <= 1.0f);
  TEST_EXPECT_TRUE(norm_matrix[1][1] >= 0.0f && norm_matrix[1][1] <= 1.0f);

  std::printf("[       OK ] LineageTest.ReplacementAndMatrix\n");
}

// The ancestor-contribution matrix is defined by the conditions below, so each
// branch of RecordInteraction is asserted separately. Index 0 and index 1 are
// both in niche 0; index 128 is in niche 1.
void TestRecordInteractionRules() {
  std::printf("[ RUN      ] LineageTest.RecordInteractionRules\n");
  int initial_failures = g_test_failures;

  const int kInNiche0A = 0;
  const int kInNiche0B = 1;
  const int kInNiche1 = 128;
  TEST_EXPECT_EQ(coevolution::Grid::GetNicheForIndex(kInNiche0A), 0);
  TEST_EXPECT_EQ(coevolution::Grid::GetNicheForIndex(kInNiche0B), 0);
  TEST_EXPECT_EQ(coevolution::Grid::GetNicheForIndex(kInNiche1), 1);

  // Within a niche, a validated donor propagates its ancestor label.
  {
    coevolution::LineageTracker t;
    t.SetAncestry(kInNiche0A, 7);
    t.RecordInteraction(kInNiche0A, kInNiche0B, /*p1_validated=*/true,
                        /*p1_niche_solved=*/false);
    TEST_EXPECT_EQ(static_cast<int>(t.GetAncestry(kInNiche0B)), 7);
  }

  // Within a niche the donor's ancestor label wins even when the niche is
  // already solved. Without this case an implementation that tested
  // p1_niche_solved before comparing niches -- and so wrote the niche index
  // here instead of the ancestor label -- would pass every other test.
  {
    coevolution::LineageTracker t;
    t.SetAncestry(kInNiche0A, 7);
    t.RecordInteraction(kInNiche0A, kInNiche0B, /*p1_validated=*/true,
                        /*p1_niche_solved=*/true);
    TEST_EXPECT_EQ(static_cast<int>(t.GetAncestry(kInNiche0B)), 7);
  }

  // An unvalidated donor propagates nothing, even within its own niche. The
  // recipient is seeded with a label that matches neither the donor's label
  // nor the donor's niche index, so "untouched" is distinguishable from both.
  {
    coevolution::LineageTracker t;
    t.SetAncestry(kInNiche0A, 7);
    t.SetAncestry(kInNiche0B, 13);
    t.RecordInteraction(kInNiche0A, kInNiche0B, /*p1_validated=*/false,
                        /*p1_niche_solved=*/true);
    TEST_EXPECT_EQ(static_cast<int>(t.GetAncestry(kInNiche0B)), 13);
  }

  // The donor's own label is never rewritten.
  {
    coevolution::LineageTracker t;
    t.SetAncestry(kInNiche0A, 7);
    t.RecordInteraction(kInNiche0A, kInNiche1, /*p1_validated=*/true,
                        /*p1_niche_solved=*/true);
    TEST_EXPECT_EQ(static_cast<int>(t.GetAncestry(kInNiche0A)), 7);
  }

  // Cross-niche from a solved niche records the donor's CURRENT niche index,
  // not the donor's ancestor label.
  {
    coevolution::LineageTracker t;
    t.SetAncestry(kInNiche0A, 7);
    t.RecordInteraction(kInNiche0A, kInNiche1, /*p1_validated=*/true,
                        /*p1_niche_solved=*/true);
    TEST_EXPECT_EQ(static_cast<int>(t.GetAncestry(kInNiche1)), 0);
  }

  // Cross-niche from an unsolved niche leaves the recipient untouched.
  {
    coevolution::LineageTracker t;
    t.SetAncestry(kInNiche0A, 7);
    t.RecordInteraction(kInNiche0A, kInNiche1, /*p1_validated=*/true,
                        /*p1_niche_solved=*/false);
    TEST_EXPECT_EQ(static_cast<int>(t.GetAncestry(kInNiche1)), 1);
  }

  if (g_test_failures == initial_failures) {
    std::printf("[       OK ] LineageTest.RecordInteractionRules\n");
  } else {
    std::printf("[  FAILED  ] LineageTest.RecordInteractionRules\n");
  }
}

}  // namespace

int main() {
  std::printf("[==========] Running lineage tracker unit tests.\n");

  TestLineageInitialization();
  TestLineageReplacementAndMatrix();
  TestRecordInteractionRules();

  if (g_test_failures == 0) {
    std::printf(
        "[  PASSED  ] All lineage tracker tests passed successfully.\n");
    return 0;
  } else {
    std::fprintf(stderr, "[  FAILED  ] %d test failure(s) detected.\n",
                 g_test_failures);
    return 1;
  }
}
