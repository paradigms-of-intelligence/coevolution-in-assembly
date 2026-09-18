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

#include "core/replicator_detector.h"

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "core/types.h"

namespace coevolution {
namespace {

// Byte patterns for LDIR family
constexpr uint8_t kPatternLdir[] = {0xED, 0xB0};
constexpr uint8_t kPatternLddr[] = {0xED, 0xB8};
constexpr uint8_t kPatternLdi[] = {0xED, 0xA0};
constexpr uint8_t kPatternLdd[] = {0xED, 0xA8};

// Byte patterns for Load-Push family
constexpr uint8_t kPatternLpBc[] = {0x01, 0xC5, 0x01, 0xC5};
constexpr uint8_t kPatternLpDe[] = {0x11, 0xD5, 0x11, 0xD5};
constexpr uint8_t kPatternLpHl[] = {0x21, 0xE5, 0x21, 0xE5};
constexpr uint8_t kPatternLpHl2[] = {0xE5, 0x2A, 0xE5, 0x2A};

}  // namespace

bool ContainsBytePattern(const uint8_t* tape, size_t tape_len,
                         const uint8_t* pattern, size_t pattern_len) {
  if (pattern_len == 0 || pattern_len > tape_len) {
    return false;
  }
  for (size_t i = 0; i <= tape_len - pattern_len; ++i) {
    if (std::memcmp(tape + i, pattern, pattern_len) == 0) {
      return true;
    }
  }
  return false;
}

ReplicatorClassification ClassifyTape(const uint8_t* tape, size_t tape_len) {
  ReplicatorClassification c;

  c.has_ldir =
      ContainsBytePattern(tape, tape_len, kPatternLdir, sizeof(kPatternLdir));
  c.has_lddr =
      ContainsBytePattern(tape, tape_len, kPatternLddr, sizeof(kPatternLddr));
  c.has_ldi =
      ContainsBytePattern(tape, tape_len, kPatternLdi, sizeof(kPatternLdi));
  c.has_ldd =
      ContainsBytePattern(tape, tape_len, kPatternLdd, sizeof(kPatternLdd));

  c.has_lp_bc =
      ContainsBytePattern(tape, tape_len, kPatternLpBc, sizeof(kPatternLpBc));
  c.has_lp_de =
      ContainsBytePattern(tape, tape_len, kPatternLpDe, sizeof(kPatternLpDe));
  c.has_lp_hl =
      ContainsBytePattern(tape, tape_len, kPatternLpHl, sizeof(kPatternLpHl));
  c.has_lp_hl2 =
      ContainsBytePattern(tape, tape_len, kPatternLpHl2, sizeof(kPatternLpHl2));

  bool is_ldir_fam = (c.has_ldir || c.has_lddr || c.has_ldi || c.has_ldd);
  bool is_lp_fam = (c.has_lp_bc || c.has_lp_de || c.has_lp_hl || c.has_lp_hl2);

  c.is_replicator = is_ldir_fam || is_lp_fam;

  if (c.has_ldir) {
    c.primary_family = ReplicatorFamily::kLdir;
    c.primary_variant = ReplicatorVariant::kLdir;
  } else if (c.has_lddr) {
    c.primary_family = ReplicatorFamily::kLdir;
    c.primary_variant = ReplicatorVariant::kLddr;
  } else if (c.has_ldi) {
    c.primary_family = ReplicatorFamily::kLdir;
    c.primary_variant = ReplicatorVariant::kLdi;
  } else if (c.has_ldd) {
    c.primary_family = ReplicatorFamily::kLdir;
    c.primary_variant = ReplicatorVariant::kLdd;
  } else if (c.has_lp_bc) {
    c.primary_family = ReplicatorFamily::kLoadPush;
    c.primary_variant = ReplicatorVariant::kLoadPushBc;
  } else if (c.has_lp_de) {
    c.primary_family = ReplicatorFamily::kLoadPush;
    c.primary_variant = ReplicatorVariant::kLoadPushDe;
  } else if (c.has_lp_hl) {
    c.primary_family = ReplicatorFamily::kLoadPush;
    c.primary_variant = ReplicatorVariant::kLoadPushHl;
  } else if (c.has_lp_hl2) {
    c.primary_family = ReplicatorFamily::kLoadPush;
    c.primary_variant = ReplicatorVariant::kLoadPushHl2;
  } else {
    c.primary_family = ReplicatorFamily::kNone;
    c.primary_variant = ReplicatorVariant::kNone;
  }

  return c;
}

PopulationReplicatorCounts CountPopulationReplicators(
    const uint8_t* population_tapes, size_t num_programs, size_t tape_len) {
  PopulationReplicatorCounts counts;
  counts.total_programs = static_cast<int>(num_programs);

  for (size_t i = 0; i < num_programs; ++i) {
    const uint8_t* tape = population_tapes + i * tape_len;
    ReplicatorClassification c = ClassifyTape(tape, tape_len);

    if (c.has_ldir) counts.count_ldir++;
    if (c.has_lddr) counts.count_lddr++;
    if (c.has_ldi) counts.count_ldi++;
    if (c.has_ldd) counts.count_ldd++;

    if (c.has_lp_bc) counts.count_lp_bc++;
    if (c.has_lp_de) counts.count_lp_de++;
    if (c.has_lp_hl) counts.count_lp_hl++;
    if (c.has_lp_hl2) counts.count_lp_hl2++;

    if (c.has_ldir || c.has_lddr || c.has_ldi || c.has_ldd) {
      counts.total_ldir_family++;
    }
    if (c.has_lp_bc || c.has_lp_de || c.has_lp_hl || c.has_lp_hl2) {
      counts.total_load_push_family++;
    }
    if (c.is_replicator) {
      counts.total_replicators++;
    }
  }

  return counts;
}

bool IsLdirFamily(const uint8_t* tape, size_t tape_len) {
  ReplicatorClassification c = ClassifyTape(tape, tape_len);
  return c.has_ldir || c.has_lddr || c.has_ldi || c.has_ldd;
}

bool IsLoadPushFamily(const uint8_t* tape, size_t tape_len) {
  ReplicatorClassification c = ClassifyTape(tape, tape_len);
  return c.has_lp_bc || c.has_lp_de || c.has_lp_hl || c.has_lp_hl2;
}

bool IsReplicator(const uint8_t* tape, size_t tape_len) {
  return ClassifyTape(tape, tape_len).is_replicator;
}

}  // namespace coevolution
