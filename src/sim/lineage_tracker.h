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

#ifndef COEVOLUTION_SIM_LINEAGE_TRACKER_H_
#define COEVOLUTION_SIM_LINEAGE_TRACKER_H_

#include <array>
#include <cstdint>
#include <vector>

#include "core/types.h"

namespace coevolution {

// Tracks genealogical descent and niche ancestry across 524,288 programs.
class LineageTracker {
 public:
  // Constructs lineage tracker and initializes ancestry labels based on niche
  // geometry.
  LineageTracker();

  // Resets ancestry labels to initial niche IDs (0..31).
  void Reset();

  // Records replacement of resident P2 by replicating invader P1, with no
  // conditions applied. Prefer RecordInteraction, which encodes the rules the
  // ancestor-contribution matrix is defined by; this remains the raw primitive.
  void RecordReplacement(int p1_idx, int p2_idx);

  // Records an interaction that overwrote P2, applying the ancestry rules.
  //
  // Within a niche, the program written back in place of P2 inherits P1's
  // ancestor niche ID, and only a validated P1 propagates it. Across niches
  // (cross-niche pollination) P2's replacement instead records P1's *current*
  // niche index rather than P1's ancestor ID, and only when P1 both passed
  // validation this epoch and sits in a niche already marked as having solved
  // its task -- so the label tracks the most recent solved niche that supplied
  // material through a demonstrably working donor. Any other case leaves P2's
  // label untouched.
  void RecordInteraction(int p1_idx, int p2_idx, bool p1_validated,
                         bool p1_niche_solved);

  // Sets ancestry label for a specific cell.
  void SetAncestry(int cell_idx, int8_t label);

  // Gets ancestry label for a specific cell.
  int8_t GetAncestry(int cell_idx) const;

  // Direct access to ancestry label array.
  const std::vector<int8_t>& ancestry_labels() const {
    return ancestry_labels_;
  }
  std::vector<int8_t>& ancestry_labels() { return ancestry_labels_; }

  // Computes raw count matrix: A[i][j] = count of cells in niche i with
  // ancestry label j.
  std::array<std::array<int, kNumNiches>, kNumNiches> ComputeRawAncestorCounts()
      const;

  // Computes normalized contribution matrix: W[i][j] = proportion of programs
  // in niche i from niche j.
  std::array<std::array<float, kNumNiches>, kNumNiches>
  ComputeAncestorContributionMatrix() const;

  // Computes row-wise min-max normalized ancestor contribution matrix.
  std::array<std::array<float, kNumNiches>, kNumNiches>
  ComputeMinMaxNormalizedMatrix() const;

 private:
  // 524,288 ancestry niche labels (0..31).
  std::vector<int8_t> ancestry_labels_;
};

}  // namespace coevolution

#endif  // COEVOLUTION_SIM_LINEAGE_TRACKER_H_
