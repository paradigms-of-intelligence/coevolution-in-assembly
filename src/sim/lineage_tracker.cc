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

#include "sim/lineage_tracker.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

#include "core/types.h"
#include "sim/grid.h"

namespace coevolution {

LineageTracker::LineageTracker() { Reset(); }

void LineageTracker::Reset() {
  ancestry_labels_.resize(kTotalPrograms);
  for (int i = 0; i < kTotalPrograms; ++i) {
    ancestry_labels_[i] = static_cast<int8_t>(Grid::GetNicheForIndex(i));
  }
}

void LineageTracker::RecordReplacement(int p1_idx, int p2_idx) {
  ancestry_labels_[p2_idx] = ancestry_labels_[p1_idx];
}

void LineageTracker::RecordInteraction(int p1_idx, int p2_idx,
                                       bool p1_validated,
                                       bool p1_niche_solved) {
  if (!p1_validated) {
    return;
  }

  const int p1_niche = Grid::GetNicheForIndex(p1_idx);
  const int p2_niche = Grid::GetNicheForIndex(p2_idx);

  if (p1_niche == p2_niche) {
    ancestry_labels_[p2_idx] = ancestry_labels_[p1_idx];
    return;
  }

  // Cross-niche. Decided by comparing niches rather than by whether the
  // pollination swap fired, because a swap can land the partner back in the
  // donor's own niche, which is an ordinary within-niche interaction.
  if (p1_niche_solved) {
    ancestry_labels_[p2_idx] = static_cast<int8_t>(p1_niche);
  }
}

void LineageTracker::SetAncestry(int cell_idx, int8_t label) {
  ancestry_labels_[cell_idx] = label;
}

int8_t LineageTracker::GetAncestry(int cell_idx) const {
  return ancestry_labels_[cell_idx];
}

std::array<std::array<int, kNumNiches>, kNumNiches>
LineageTracker::ComputeRawAncestorCounts() const {
  std::array<std::array<int, kNumNiches>, kNumNiches> counts{};
  for (int i = 0; i < kNumNiches; ++i) {
    for (int j = 0; j < kNumNiches; ++j) {
      counts[i][j] = 0;
    }
  }

  for (int niche = 0; niche < kNumNiches; ++niche) {
    std::vector<int> indices = Grid::GetNicheCellIndices(niche);
    for (int idx : indices) {
      int8_t label = ancestry_labels_[idx];
      if (label >= 0 && label < kNumNiches) {
        counts[niche][label]++;
      }
    }
  }
  return counts;
}

std::array<std::array<float, kNumNiches>, kNumNiches>
LineageTracker::ComputeAncestorContributionMatrix() const {
  std::array<std::array<float, kNumNiches>, kNumNiches> matrix{};
  auto raw_counts = ComputeRawAncestorCounts();

  for (int i = 0; i < kNumNiches; ++i) {
    for (int j = 0; j < kNumNiches; ++j) {
      matrix[i][j] = static_cast<float>(raw_counts[i][j]) /
                     static_cast<float>(kProgramsPerNiche);
    }
  }
  return matrix;
}

std::array<std::array<float, kNumNiches>, kNumNiches>
LineageTracker::ComputeMinMaxNormalizedMatrix() const {
  std::array<std::array<float, kNumNiches>, kNumNiches> norm_matrix{};
  auto matrix = ComputeAncestorContributionMatrix();

  for (int i = 0; i < kNumNiches; ++i) {
    float min_val = matrix[i][0];
    float max_val = matrix[i][0];
    for (int j = 1; j < kNumNiches; ++j) {
      min_val = std::min(min_val, matrix[i][j]);
      max_val = std::max(max_val, matrix[i][j]);
    }
    float range = max_val - min_val;
    for (int j = 0; j < kNumNiches; ++j) {
      norm_matrix[i][j] =
          (range > 1e-6f) ? ((matrix[i][j] - min_val) / range) : 0.0f;
    }
  }
  return norm_matrix;
}

}  // namespace coevolution
