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

#ifndef COEVOLUTION_SIM_GRID_H_
#define COEVOLUTION_SIM_GRID_H_

#include <cstddef>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

#include "core/types.h"

namespace coevolution {

// Grid topology and tape management for 524,288 Z80 programs.
class Grid {
 public:
  // Constructs grid and allocates flat tape storage for 524,288 programs.
  Grid();

  // Initializes all cell tapes with uniformly random byte sequences.
  void InitializeRandom(std::mt19937_64& rng);

  // Replicates a single canonical tape across all cells in the grid.
  void InitializeFromTape(const uint8_t* tape, size_t tape_len = kTapeLength);

  // Replicates a canonical tape across all cells within a single niche.
  void InitializeNicheFromTape(int niche_id, const uint8_t* tape,
                               size_t tape_len = kTapeLength);

  // Pointer to a cell's 32-byte tape by linear index.
  uint8_t* GetTape(int cell_idx);
  const uint8_t* GetTape(int cell_idx) const;

  // Pointer to a cell's 32-byte tape by 2D row/col coordinates.
  uint8_t* GetTape(int row, int col);
  const uint8_t* GetTape(int row, int col) const;

  // Direct access to flat tape storage.
  uint8_t* data() { return tapes_.data(); }
  const uint8_t* data() const { return tapes_.data(); }
  std::vector<uint8_t>& tapes() { return tapes_; }
  const std::vector<uint8_t>& tapes() const { return tapes_; }

  // Computes the niche ID (0..31) for 2D cell coordinates.
  static int GetNicheForCell(int row, int col);

  // Computes the niche ID (0..31) for a linear cell index.
  static int GetNicheForIndex(int cell_idx);

  // Returns all linear cell indices belonging to a given niche ID.
  static std::vector<int> GetNicheCellIndices(int niche_id);

  // Toroidal von Neumann neighbor lookup (0: North, 1: South, 2: East, 3:
  // West).
  static std::pair<int, int> GetVonNeumannNeighbor(int row, int col,
                                                   int direction);

  // Toroidal von Neumann neighbor linear index within global grid.
  static int GetVonNeumannNeighborIndex(int cell_idx, int direction);

  // Local von Neumann neighbor linear index within subgrid/niche.
  static int GetLocalVonNeumannNeighbor(int cell_idx, int direction);

  // Mutates one random byte in a specified cell.
  void MutateCell(int cell_idx, std::mt19937_64& rng);

  // Applies per-program random point mutations across the population.
  void ApplyPointMutations(float mutation_rate, std::mt19937_64& rng);

  // Generates candidate duplicate-free interaction pairs matching the reference
  // kernel.
  std::vector<std::pair<int, int>> GeneratePairs(float pollination_rate,
                                                 std::mt19937_64& rng);

 private:
  // Flat tape memory for all programs (524,288 * 32 bytes = 16 MB).
  std::vector<uint8_t> tapes_;

  // Pre-allocated buffers for pair generation and duplicate masking.
  std::vector<uint32_t> positions_full_;
  std::vector<uint32_t> my_positions_;
  std::vector<int32_t> my_dirs_;
  std::vector<uint32_t> partners_;
  std::vector<uint32_t> my_final_shuffle_;
  std::vector<bool> seen_values_;
};

}  // namespace coevolution

#endif  // COEVOLUTION_SIM_GRID_H_
