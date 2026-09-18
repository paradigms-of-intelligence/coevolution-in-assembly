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

#ifndef COEVOLUTION_CORE_REPLICATOR_DETECTOR_H_
#define COEVOLUTION_CORE_REPLICATOR_DETECTOR_H_

#include <cstddef>
#include <cstdint>

#include "core/types.h"

namespace coevolution {

// Checks whether `pattern` of length `pattern_len` appears as a contiguous
// subsequence in `tape`.
bool ContainsBytePattern(const uint8_t* tape, size_t tape_len,
                         const uint8_t* pattern, size_t pattern_len);

// Classifies a single 32-byte tape into replicator families and variants.
ReplicatorClassification ClassifyTape(const uint8_t* tape,
                                      size_t tape_len = kTapeLength);

// Aggregates replicator population statistics across an array of tapes.
PopulationReplicatorCounts CountPopulationReplicators(
    const uint8_t* population_tapes, size_t num_programs,
    size_t tape_len = kTapeLength);

// Helper predicates for individual tapes.
bool IsLdirFamily(const uint8_t* tape, size_t tape_len = kTapeLength);
bool IsLoadPushFamily(const uint8_t* tape, size_t tape_len = kTapeLength);
bool IsReplicator(const uint8_t* tape, size_t tape_len = kTapeLength);

}  // namespace coevolution

#endif  // COEVOLUTION_CORE_REPLICATOR_DETECTOR_H_
