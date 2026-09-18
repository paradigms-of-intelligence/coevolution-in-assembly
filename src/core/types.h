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

#ifndef COEVOLUTION_CORE_TYPES_H_
#define COEVOLUTION_CORE_TYPES_H_

#include <cstddef>
#include <cstdint>

namespace coevolution {

// Tape and execution constants.
constexpr int kTapeLength = 32;
constexpr int kAddressSpace = 64;
constexpr int kMaxSteps = 512;
constexpr float kBaseInteractProb = 0.3f;
constexpr float kSuccInteractProb = 1.0f;
constexpr float kPrevInteractProb = 0.65f;
constexpr float kDefaultPenaltyCoeff = 0.3f;

// Spatial grid and niche constants. The defaults are the paper's
// configuration: a 512x1024 grid holding 32 niches arranged 4x8, each niche
// 128x128. The niche count and arrangement are fixed; the grid dimensions can
// be overridden at startup with ConfigureGrid (the --grid flag of the
// experiment binaries), which scales the niche size with the grid.
constexpr int kNumNiches = 32;
constexpr int kNicheRows = 4;
constexpr int kNicheCols = 8;
inline int kGridHeight = 512;
inline int kGridWidth = 1024;
inline int kTotalPrograms = 524288;
inline int kNicheHeight = 128;
inline int kNicheWidth = 128;
inline int kProgramsPerNiche = 16384;

// Overrides the grid dimensions before any simulation is constructed. Both
// dimensions must be powers of two (the toroidal wrap uses bit masks) and
// large enough for the 4x8 niche layout. Returns false, leaving the current
// values untouched, when the request is invalid.
inline bool ConfigureGrid(int height, int width) {
  auto is_pow2 = [](int v) { return v > 0 && (v & (v - 1)) == 0; };
  if (!is_pow2(height) || !is_pow2(width)) return false;
  if (height < 2 * kNicheRows || width < 2 * kNicheCols) return false;
  kGridHeight = height;
  kGridWidth = width;
  kTotalPrograms = height * width;
  kNicheHeight = height / kNicheRows;
  kNicheWidth = width / kNicheCols;
  kProgramsPerNiche = kNicheHeight * kNicheWidth;
  return true;
}

// Execution result from running a Z80 program.
struct ExecutionResult {
  int steps_executed = 0;
  bool halted = false;
  uint8_t output_e = 0;
};

// Validation evaluation summary for fitness and interaction gating.
struct ValidationResult {
  bool passed = false;
  float interaction_prob = kBaseInteractProb;
  float avg_steps = 0.0f;
  float avg_distance = 0.0f;
};

// Replicator family taxonomy.
enum class ReplicatorFamily {
  kNone = 0,
  kLdir,
  kLoadPush,
  kOther,
};

// Specific replicator instruction / pattern variants.
enum class ReplicatorVariant {
  kNone = 0,
  // LDIR family variants
  kLdir,  // [0xED, 0xB0]
  kLddr,  // [0xED, 0xB8]
  kLdi,   // [0xED, 0xA0]
  kLdd,   // [0xED, 0xA8]
  // Load-Push family variants
  kLoadPushBc,   // [0x01, 0xC5, 0x01, 0xC5]
  kLoadPushDe,   // [0x11, 0xD5, 0x11, 0xD5]
  kLoadPushHl,   // [0x21, 0xE5, 0x21, 0xE5]
  kLoadPushHl2,  // [0xE5, 0x2A, 0xE5, 0x2A]
};

// Detailed classification for a single 32-byte tape.
struct ReplicatorClassification {
  bool is_replicator = false;
  ReplicatorFamily primary_family = ReplicatorFamily::kNone;
  ReplicatorVariant primary_variant = ReplicatorVariant::kNone;

  // Individual pattern match flags
  bool has_ldir = false;
  bool has_lddr = false;
  bool has_ldi = false;
  bool has_ldd = false;
  bool has_lp_bc = false;
  bool has_lp_de = false;
  bool has_lp_hl = false;
  bool has_lp_hl2 = false;
};

// Aggregate counts of replicator variants across a population.
struct PopulationReplicatorCounts {
  int count_ldir = 0;
  int count_lddr = 0;
  int count_ldi = 0;
  int count_ldd = 0;
  int count_lp_bc = 0;
  int count_lp_de = 0;
  int count_lp_hl = 0;
  int count_lp_hl2 = 0;

  int total_ldir_family = 0;
  int total_load_push_family = 0;
  int total_replicators = 0;
  int total_programs = 0;
};

}  // namespace coevolution

#endif  // COEVOLUTION_CORE_TYPES_H_
