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

#include "sim/grid.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <numeric>
#include <random>
#include <utility>
#include <vector>

#include "core/types.h"

namespace coevolution {

namespace {

void MaskDuplicatesAndPairsCpu(uint32_t* arr, int size, uint32_t mask_val,
                               std::vector<bool>& seen_values) {
  std::fill(seen_values.begin(), seen_values.begin() + size, false);
  for (int i = 0; i < size; ++i) {
    if (arr[i] >= static_cast<uint32_t>(size)) continue;
    if (!seen_values[arr[i]]) {
      seen_values[arr[i]] = true;
    } else {
      arr[i] = mask_val;
    }
  }
  for (int i = 0; i < size; i += 2) {
    if (arr[i] == mask_val || arr[i + 1] == mask_val) {
      arr[i] = mask_val;
      arr[i + 1] = mask_val;
    }
  }
}

}  // namespace

Grid::Grid() {
  tapes_.resize(kTotalPrograms * kTapeLength, 0);

  const int half_size = kTotalPrograms / 2;
  positions_full_.resize(kTotalPrograms);
  my_positions_.resize(half_size);
  my_dirs_.resize(half_size);
  partners_.resize(half_size);
  my_final_shuffle_.resize(kTotalPrograms);
  seen_values_.resize(kTotalPrograms);
}

void Grid::InitializeRandom(std::mt19937_64& rng) {
  uint64_t* ptr64 = reinterpret_cast<uint64_t*>(tapes_.data());
  size_t num_words = tapes_.size() / sizeof(uint64_t);
  for (size_t i = 0; i < num_words; ++i) {
    ptr64[i] = rng();
  }
}

void Grid::InitializeFromTape(const uint8_t* tape, size_t tape_len) {
  size_t copy_len = std::min(tape_len, static_cast<size_t>(kTapeLength));
  for (int i = 0; i < kTotalPrograms; ++i) {
    uint8_t* dst = GetTape(i);
    std::memcpy(dst, tape, copy_len);
    if (copy_len < static_cast<size_t>(kTapeLength)) {
      std::memset(dst + copy_len, 0, kTapeLength - copy_len);
    }
  }
}

void Grid::InitializeNicheFromTape(int niche_id, const uint8_t* tape,
                                   size_t tape_len) {
  std::vector<int> indices = GetNicheCellIndices(niche_id);
  size_t copy_len = std::min(tape_len, static_cast<size_t>(kTapeLength));
  for (int cell_idx : indices) {
    uint8_t* dst = GetTape(cell_idx);
    std::memcpy(dst, tape, copy_len);
    if (copy_len < static_cast<size_t>(kTapeLength)) {
      std::memset(dst + copy_len, 0, kTapeLength - copy_len);
    }
  }
}

uint8_t* Grid::GetTape(int cell_idx) { return &tapes_[cell_idx * kTapeLength]; }

const uint8_t* Grid::GetTape(int cell_idx) const {
  return &tapes_[cell_idx * kTapeLength];
}

uint8_t* Grid::GetTape(int row, int col) {
  return &tapes_[(row * kGridWidth + col) * kTapeLength];
}

const uint8_t* Grid::GetTape(int row, int col) const {
  return &tapes_[(row * kGridWidth + col) * kTapeLength];
}

int Grid::GetNicheForCell(int row, int col) {
  int niche_r = row / kNicheHeight;
  int niche_c = col / kNicheWidth;
  return (niche_r * (kGridWidth / kNicheWidth)) + niche_c;
}

int Grid::GetNicheForIndex(int cell_idx) {
  int row = cell_idx / kGridWidth;
  int col = cell_idx % kGridWidth;
  return GetNicheForCell(row, col);
}

std::vector<int> Grid::GetNicheCellIndices(int niche_id) {
  int niches_per_row = kGridWidth / kNicheWidth;
  int niche_r = niche_id / niches_per_row;
  int niche_c = niche_id % niches_per_row;
  int r_start = niche_r * kNicheHeight;
  int c_start = niche_c * kNicheWidth;

  std::vector<int> indices;
  indices.reserve(kProgramsPerNiche);
  for (int r = r_start; r < r_start + kNicheHeight; ++r) {
    int row_offset = r * kGridWidth;
    for (int c = c_start; c < c_start + kNicheWidth; ++c) {
      indices.push_back(row_offset + c);
    }
  }
  return indices;
}

std::pair<int, int> Grid::GetVonNeumannNeighbor(int row, int col,
                                                int direction) {
  switch (direction) {
    case 0:
      // North
      return {(row - 1 + kGridHeight) % kGridHeight, col};
    case 1:
      // South
      return {(row + 1) % kGridHeight, col};
    case 2:
      // East
      return {row, (col + 1) % kGridWidth};
    case 3:
      // West
      return {row, (col - 1 + kGridWidth) % kGridWidth};
    default:
      return {row, col};
  }
}

int Grid::GetVonNeumannNeighborIndex(int cell_idx, int direction) {
  int row = cell_idx / kGridWidth;
  int col = cell_idx % kGridWidth;
  switch (direction) {
    case 0: {
      // North
      int nr = (row - 1 + kGridHeight) & (kGridHeight - 1);
      return (nr * kGridWidth) + col;
    }
    case 1: {
      // South
      int nr = (row + 1) & (kGridHeight - 1);
      return (nr * kGridWidth) + col;
    }
    case 2: {
      // East
      int nc = (col + 1) & (kGridWidth - 1);
      return (row * kGridWidth) + nc;
    }
    case 3: {
      // West
      int nc = (col - 1 + kGridWidth) & (kGridWidth - 1);
      return (row * kGridWidth) + nc;
    }
    default:
      return cell_idx;
  }
}

int Grid::GetLocalVonNeumannNeighbor(int cell_idx, int direction) {
  int row = cell_idx / kGridWidth;
  int col = cell_idx % kGridWidth;
  int subgrid_row = row / kNicheHeight;
  int subgrid_col = col / kNicheWidth;
  int local_row = row % kNicheHeight;
  int local_col = col % kNicheWidth;
  switch (direction) {
    case 0:
      // North
      local_row = (local_row + kNicheHeight - 1) % kNicheHeight;
      break;
    case 1:
      // South
      local_row = (local_row + 1) % kNicheHeight;
      break;
    case 2:
      // West
      local_col = (local_col + kNicheWidth - 1) % kNicheWidth;
      break;
    case 3:
      // East
      local_col = (local_col + 1) % kNicheWidth;
      break;
  }
  row = subgrid_row * kNicheHeight + local_row;
  col = subgrid_col * kNicheWidth + local_col;
  return row * kGridWidth + col;
}

void Grid::MutateCell(int cell_idx, std::mt19937_64& rng) {
  std::uniform_int_distribution<int> byte_pos_dist(0, kTapeLength - 1);
  std::uniform_int_distribution<int> byte_val_dist(0, 255);
  uint8_t* tape = GetTape(cell_idx);
  tape[byte_pos_dist(rng)] = static_cast<uint8_t>(byte_val_dist(rng));
}

void Grid::ApplyPointMutations(float mutation_rate, std::mt19937_64& rng) {
  std::bernoulli_distribution mutate_dist(mutation_rate);
  std::uniform_int_distribution<int> byte_pos_dist(0, kTapeLength - 1);
  std::uniform_int_distribution<int> byte_val_dist(0, 255);

  for (int i = 0; i < kTotalPrograms; ++i) {
    if (mutate_dist(rng)) {
      tapes_[i * kTapeLength + byte_pos_dist(rng)] =
          static_cast<uint8_t>(byte_val_dist(rng));
    }
  }
}

std::vector<std::pair<int, int>> Grid::GeneratePairs(float pollination_rate,
                                                     std::mt19937_64& rng) {
  const int chunk_n = kTotalPrograms;
  const int half_size = chunk_n / 2;

  std::uniform_int_distribution<int> distrib4(0, 3);

  // Initialize and partial Fisher-Yates shuffle for primary positions
  std::iota(positions_full_.begin(), positions_full_.end(), 0);
  for (int j = 0; j < half_size; ++j) {
    std::uniform_int_distribution<int> distrib_pos(j, chunk_n - 1);
    int swap_idx = distrib_pos(rng);
    std::swap(positions_full_[j], positions_full_[swap_idx]);
    my_positions_[j] = positions_full_[j];
    my_dirs_[j] = distrib4(rng);
  }

  // Local shift to obtain toroidal niche partner
  for (int j = 0; j < half_size; ++j) {
    partners_[j] = GetLocalVonNeumannNeighbor(my_positions_[j], my_dirs_[j]);
  }

  // Cross-niche pollination: with probability `pollination_rate` a pair's
  // partner is drawn uniformly from the whole grid (excluding the primary
  // itself) instead of from the local neighborhood. Collisions with other
  // pairs are handled by the duplicate masking below.
  if (pollination_rate > 0.0f) {
    std::bernoulli_distribution cnp_dist(pollination_rate);
    std::uniform_int_distribution<int> distrib_cell(0, chunk_n - 1);
    for (int j = 0; j < half_size; ++j) {
      if (!cnp_dist(rng)) continue;
      uint32_t partner = static_cast<uint32_t>(distrib_cell(rng));
      while (partner == my_positions_[j]) {
        partner = static_cast<uint32_t>(distrib_cell(rng));
      }
      partners_[j] = partner;
    }
  }

  // Assemble candidate pairs
  for (int j = 0; j < half_size; ++j) {
    my_final_shuffle_[2 * j] = my_positions_[j];
    my_final_shuffle_[2 * j + 1] = partners_[j];
  }

  // Mask duplicates and conflict pairs
  MaskDuplicatesAndPairsCpu(my_final_shuffle_.data(), chunk_n,
                            static_cast<uint32_t>(chunk_n), seen_values_);

  // Extract valid duplicate-free pairs
  std::vector<std::pair<int, int>> pairs;
  pairs.reserve(half_size);
  for (int j = 0; j < half_size; ++j) {
    uint32_t p1 = my_final_shuffle_[2 * j];
    uint32_t p2 = my_final_shuffle_[2 * j + 1];
    if (p1 < static_cast<uint32_t>(chunk_n) &&
        p2 < static_cast<uint32_t>(chunk_n)) {
      pairs.emplace_back(static_cast<int>(p1), static_cast<int>(p2));
    }
  }

  return pairs;
}

}  // namespace coevolution
