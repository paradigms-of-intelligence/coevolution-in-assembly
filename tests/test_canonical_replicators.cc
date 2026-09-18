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

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#include "core/execution.h"
#include "core/replicator_detector.h"
#include "core/tasks.h"
#include "core/types.h"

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

#define TEST_EXPECT_EQ(a, b)                                                 \
  do {                                                                       \
    auto val_a = (a);                                                        \
    auto val_b = (b);                                                        \
    if (val_a != val_b) {                                                    \
      std::fprintf(stderr, "%s:%d: Failure: %s == %s\n", __FILE__, __LINE__, \
                   #a, #b);                                                  \
      g_test_failures++;                                                     \
    }                                                                        \
  } while (0)

// Helper to decode a 64-character hexadecimal string into a 32-byte array
std::vector<uint8_t> HexToBytes(const std::string& hex) {
  std::vector<uint8_t> bytes;
  for (size_t i = 0; i + 1 < hex.size(); i += 2) {
    std::string byte_str = hex.substr(i, 2);
    uint8_t byte =
        static_cast<uint8_t>(std::strtoul(byte_str.c_str(), nullptr, 16));
    bytes.push_back(byte);
  }
  return bytes;
}

// 1. Canonical 4-byte LDIR replicator: [0x1E, 0x20, 0xED, 0xB0] + 28 random
// bytes
void TestCanonicalLdirReplicator() {
  std::printf("[ RUN      ] ReplicatorsTest.CanonicalLdirReplicator\n");
  int initial_failures = g_test_failures;

  uint8_t p1[coevolution::kTapeLength] = {0x1E, 0x20, 0xED, 0xB0};
  // Fill trailing 28 bytes with arbitrary non-zero pattern
  for (int i = 4; i < coevolution::kTapeLength; ++i) {
    p1[i] = static_cast<uint8_t>((i * 37 + 13) & 0xFF);
  }

  uint8_t p2[coevolution::kTapeLength];
  std::memset(p2, 0, sizeof(p2));

  // Verify detector classification
  auto classification = coevolution::ClassifyTape(p1);
  TEST_EXPECT_TRUE(classification.is_replicator);
  TEST_EXPECT_TRUE(classification.has_ldir);
  TEST_EXPECT_TRUE(coevolution::IsLdirFamily(p1));
  TEST_EXPECT_FALSE(coevolution::IsLoadPushFamily(p1));
  TEST_EXPECT_EQ(static_cast<int>(classification.primary_family),
                 static_cast<int>(coevolution::ReplicatorFamily::kLdir));

  // Run interaction
  uint8_t p1_copy[coevolution::kTapeLength];
  std::memcpy(p1_copy, p1, sizeof(p1));
  coevolution::ExecutionResult res = coevolution::ExecuteInteraction(
      p1_copy, p2, coevolution::kMaxSteps, /*disable_ldir=*/false,
      /*hardwired_copy=*/false);
  (void)res;

  // Assert p2 is a byte-for-byte exact clone of p1
  for (int i = 0; i < coevolution::kTapeLength; ++i) {
    TEST_EXPECT_EQ(p2[i], p1[i]);
  }

  // Also test opcode masking: disable_ldir=true prevents replication
  std::memset(p2, 0, sizeof(p2));
  std::memcpy(p1_copy, p1, sizeof(p1));
  coevolution::ExecuteInteraction(p1_copy, p2, coevolution::kMaxSteps,
                                  /*disable_ldir=*/true,
                                  /*hardwired_copy=*/false);
  bool all_zeros = true;
  for (int i = 0; i < coevolution::kTapeLength; ++i) {
    if (p2[i] != 0) all_zeros = false;
  }
  TEST_EXPECT_TRUE(all_zeros);

  if (g_test_failures == initial_failures) {
    std::printf("[       OK ] ReplicatorsTest.CanonicalLdirReplicator\n");
  } else {
    std::printf("[  FAILED  ] ReplicatorsTest.CanonicalLdirReplicator\n");
  }
}

// 2. Canonical 11-byte LDD loop replicator:
// [0x2E, 0x1F, 0x1E, 0x3F, 0x0E, 0x20, 0xED, 0xA8, 0x28, 0xFC, 0x76] + 21 zeros
void TestCanonicalLddLoopReplicator() {
  std::printf("[ RUN      ] ReplicatorsTest.CanonicalLddLoopReplicator\n");
  int initial_failures = g_test_failures;

  uint8_t p1[coevolution::kTapeLength] = {0x2E, 0x1F, 0x1E, 0x3F, 0x0E, 0x20,
                                          0xED, 0xA8, 0x28, 0xFC, 0x76};
  // Remaining 21 bytes are zero

  uint8_t p2[coevolution::kTapeLength];
  std::memset(p2, 0xFF,
              sizeof(p2));  // Fill with 0xFF to ensure zeros are copied too

  auto classification = coevolution::ClassifyTape(p1);
  TEST_EXPECT_TRUE(classification.is_replicator);
  TEST_EXPECT_TRUE(classification.has_ldd);
  TEST_EXPECT_TRUE(coevolution::IsLdirFamily(p1));
  TEST_EXPECT_FALSE(coevolution::IsLoadPushFamily(p1));

  uint8_t p1_copy[coevolution::kTapeLength];
  std::memcpy(p1_copy, p1, sizeof(p1));
  coevolution::ExecutionResult res = coevolution::ExecuteInteraction(
      p1_copy, p2, coevolution::kMaxSteps, /*disable_ldir=*/false,
      /*hardwired_copy=*/false);
  (void)res;

  for (int i = 0; i < coevolution::kTapeLength; ++i) {
    TEST_EXPECT_EQ(p2[i], p1[i]);
  }

  // LDD is NOT disabled even when disable_ldir=true (as per experiment design)
  std::memset(p2, 0xFF, sizeof(p2));
  std::memcpy(p1_copy, p1, sizeof(p1));
  coevolution::ExecuteInteraction(p1_copy, p2, coevolution::kMaxSteps,
                                  /*disable_ldir=*/true,
                                  /*hardwired_copy=*/false);
  for (int i = 0; i < coevolution::kTapeLength; ++i) {
    TEST_EXPECT_EQ(p2[i], p1[i]);
  }

  if (g_test_failures == initial_failures) {
    std::printf("[       OK ] ReplicatorsTest.CanonicalLddLoopReplicator\n");
  } else {
    std::printf("[  FAILED  ] ReplicatorsTest.CanonicalLddLoopReplicator\n");
  }
}

// 3. Canonical 32-byte Load-Push replicator: ([0x01, 0xC5] * 16)
void TestCanonicalLoadPushReplicator() {
  std::printf("[ RUN      ] ReplicatorsTest.CanonicalLoadPushReplicator\n");
  int initial_failures = g_test_failures;

  uint8_t p1[coevolution::kTapeLength];
  for (int i = 0; i < 16; ++i) {
    p1[2 * i] = 0x01;
    p1[2 * i + 1] = 0xC5;
  }

  uint8_t p2[coevolution::kTapeLength];
  std::memset(p2, 0, sizeof(p2));

  auto classification = coevolution::ClassifyTape(p1);
  TEST_EXPECT_TRUE(classification.is_replicator);
  TEST_EXPECT_TRUE(classification.has_lp_bc);
  TEST_EXPECT_TRUE(coevolution::IsLoadPushFamily(p1));
  TEST_EXPECT_FALSE(coevolution::IsLdirFamily(p1));

  uint8_t p1_copy[coevolution::kTapeLength];
  std::memcpy(p1_copy, p1, sizeof(p1));
  coevolution::ExecutionResult res = coevolution::ExecuteInteraction(
      p1_copy, p2, coevolution::kMaxSteps, /*disable_ldir=*/false,
      /*hardwired_copy=*/false);
  (void)res;

  for (int i = 0; i < coevolution::kTapeLength; ++i) {
    TEST_EXPECT_EQ(p2[i], p1[i]);
  }

  if (g_test_failures == initial_failures) {
    std::printf("[       OK ] ReplicatorsTest.CanonicalLoadPushReplicator\n");
  } else {
    std::printf("[  FAILED  ] ReplicatorsTest.CanonicalLoadPushReplicator\n");
  }
}

// 4. Representative evolved paper programs from Supplementary Information
void TestRepresentativePaperPrograms() {
  std::printf("[ RUN      ] ReplicatorsTest.RepresentativePaperPrograms\n");
  int initial_failures = g_test_failures;

  struct ProgramCase {
    int task_id;
    const char* description;
    std::string emergent_hex;
    std::string hardwired_hex;
  };

  const std::vector<ProgramCase> test_cases = {
      // Task 1: Linear f(n) = n + 1
      {1, "Linear Task 1 (n+1)",
       "E05E0E09EDB0145A764100410041004100410041004100410041004100410041",
       "5A1C7636C5A31B9482A2494DB832AF184EFB3B318BE326AA6678A39399053758"},

      // Task 7: Linear scaling f(n) = 2n
      {7, "Linear Task 7 (2n)",
       "A05E0E2EEDB009946A29EB760C0D56473D31D3468A08BD5F58D42C19E8CDFF4F",
       "F6447A875F76F81F8E47C14874CD3D1AC35D5560202011DBC174A0FABED20571"},

      // Task 18: Pure Quadratic f(n) = n^2
      {18, "Quadratic Task 18 (n^2)",
       "20F25EED4BEDB08A287AD7CC27BFD11047A520908210BD5F76899832FF0B0079",
       "7D42048210FD925F761803DC9B4BCB4C3174A974E2A1B5711F1D613F799DD228"},

      // Task 21: Quadratic f(n) = n^2 + n
      {21, "Quadratic Task 21 (n^2+n)",
       "20FA5EED4BEDB08A28FA1ED80193A5473DEA2C088A10BD5F76464F1248174768",
       "8D42048210BD5F767AF910D9EE164E32B4B84AA8A558D35152B4096ED8B79B03"},

      // Task 28: Pure Cubic f(n) = n^3
      {28, "Cubic Task 28 (n^3)",
       "20365E7A4BEDB084B0195F1C43FC1CF357CC9CCE92101D435FC076478906FBB0",
       "B14B0482103DFD435F523A2422BC08D0E21876122424BB644351F868CB6D2783"},

      // Task 30: Cubic f(n) = n^3 + n^2 + n
      {30, "Cubic Task 30 (n^3+n^2+n)",
       "209A5E144BEDB08ABD67D39B422085DFC6377EE894103D5F20E476DC004D3DC9",
       "A34B0482103D0C435F9B222422BC08D0C2970BB93AAE98BB4351F876D6611913"},

      // Task 74: Sextic f(n) = n^6 + n^2 + n (Emergent Horner solver)
      {74, "Sextic Task 74 (n^6+n^2+n)",
       "202B5E4BEDB0BDC3144C37D35A44EABA761910FDEB6954DE2DE0CC5270B53B2C", ""},
  };

  for (const auto& item : test_cases) {
    std::printf("  Testing representative program: %s\n", item.description);

    // Test Emergent Self-Replicating Program
    std::vector<uint8_t> emergent_bytes = HexToBytes(item.emergent_hex);
    TEST_EXPECT_EQ(emergent_bytes.size(), static_cast<size_t>(32));

    // 1. Must solve task across all 16 domain inputs
    bool solved = coevolution::CheckFullDomainSolved(
        emergent_bytes.data(), item.task_id, coevolution::kMaxSteps, 16);
    TEST_EXPECT_TRUE(solved);

    // 2. Must be classified as LDIR replicator
    TEST_EXPECT_TRUE(coevolution::IsLdirFamily(emergent_bytes.data()));

    // 3. Must successfully replicate into partner cell during interaction
    uint8_t p1[coevolution::kTapeLength];
    uint8_t p2[coevolution::kTapeLength];
    std::memcpy(p1, emergent_bytes.data(), 32);
    std::memset(p2, 0, 32);

    coevolution::ExecutionResult res = coevolution::ExecuteInteraction(
        p1, p2, coevolution::kMaxSteps, /*disable_ldir=*/false,
        /*hardwired_copy=*/false);
    (void)res;

    // Verify replication of functional prefix (at least first 8 bytes)
    for (int i = 0; i < 8; ++i) {
      TEST_EXPECT_EQ(p2[i], emergent_bytes[i]);
    }

    // Test Hard-wired Copy Program (if present)
    if (!item.hardwired_hex.empty()) {
      std::vector<uint8_t> hardwired_bytes = HexToBytes(item.hardwired_hex);
      TEST_EXPECT_EQ(hardwired_bytes.size(), static_cast<size_t>(32));

      bool hw_solved = coevolution::CheckFullDomainSolved(
          hardwired_bytes.data(), item.task_id, coevolution::kMaxSteps, 16);
      TEST_EXPECT_TRUE(hw_solved);
    }
  }

  if (g_test_failures == initial_failures) {
    std::printf("[       OK ] ReplicatorsTest.RepresentativePaperPrograms\n");
  } else {
    std::printf("[  FAILED  ] ReplicatorsTest.RepresentativePaperPrograms\n");
  }
}

// 5. Population aggregation statistics test
void TestPopulationReplicatorAggregation() {
  std::printf("[ RUN      ] ReplicatorsTest.PopulationReplicatorAggregation\n");
  int initial_failures = g_test_failures;

  // Build a synthetic population of 100 programs:
  // 30 LDIR, 20 LDD, 15 Load-Push BC, 10 Load-Push DE, 25 Non-replicator random
  std::vector<uint8_t> pop(100 * coevolution::kTapeLength, 0);

  for (int i = 0; i < 30; ++i) {
    uint8_t* tape = &pop[i * coevolution::kTapeLength];
    tape[0] = 0x1E;
    tape[1] = 0x20;
    tape[2] = 0xED;
    tape[3] = 0xB0;
  }
  for (int i = 30; i < 50; ++i) {
    uint8_t* tape = &pop[i * coevolution::kTapeLength];
    tape[6] = 0xED;
    tape[7] = 0xA8;
  }
  for (int i = 50; i < 65; ++i) {
    uint8_t* tape = &pop[i * coevolution::kTapeLength];
    tape[2] = 0x01;
    tape[3] = 0xC5;
    tape[4] = 0x01;
    tape[5] = 0xC5;
  }
  for (int i = 65; i < 75; ++i) {
    uint8_t* tape = &pop[i * coevolution::kTapeLength];
    tape[0] = 0x11;
    tape[1] = 0xD5;
    tape[2] = 0x11;
    tape[3] = 0xD5;
  }
  for (int i = 75; i < 100; ++i) {
    uint8_t* tape = &pop[i * coevolution::kTapeLength];
    for (int b = 0; b < coevolution::kTapeLength; ++b) {
      tape[b] = static_cast<uint8_t>(
          b + 1);  // Sequential bytes with no replicator opcodes
    }
  }

  coevolution::PopulationReplicatorCounts counts =
      coevolution::CountPopulationReplicators(pop.data(), 100);

  TEST_EXPECT_EQ(counts.total_programs, 100);
  TEST_EXPECT_EQ(counts.count_ldir, 30);
  TEST_EXPECT_EQ(counts.count_ldd, 20);
  TEST_EXPECT_EQ(counts.count_lp_bc, 15);
  TEST_EXPECT_EQ(counts.count_lp_de, 10);
  TEST_EXPECT_EQ(counts.total_ldir_family, 50);
  TEST_EXPECT_EQ(counts.total_load_push_family, 25);
  TEST_EXPECT_EQ(counts.total_replicators, 75);

  if (g_test_failures == initial_failures) {
    std::printf(
        "[       OK ] ReplicatorsTest.PopulationReplicatorAggregation\n");
  } else {
    std::printf(
        "[  FAILED  ] ReplicatorsTest.PopulationReplicatorAggregation\n");
  }
}

// The three validation draws share one tape: writes a program makes to its own
// bytes on input 1 are visible on inputs 2 and 3, and the final state is
// written back to the cell. Only the CPU state is reset between draws. Both
// halves of this are load-bearing, so assert them rather than leave them to be
// "fixed".
void TestValidationDrawsChainTapeButResetRegisters() {
  std::printf(
      "[ RUN      ] ExecutionTest.ValidationDrawsChainTapeButResetRegisters\n");
  int initial_failures = g_test_failures;

  // Byte 20 is a counter incremented once per draw, so it reaches 3 only if the
  // tape carried across all three draws. It is kept clear of the instruction
  // stream so the program does not rewrite its own opcodes. LD E,A then makes
  // the output depend on A, which must be re-initialised to 0xFF on every draw
  // regardless of what the previous draw left in it.
  uint8_t tape[coevolution::kTapeLength] = {};
  tape[0] = 0x21;  // LD HL,0x0014
  tape[1] = 0x14;
  tape[2] = 0x00;
  tape[3] = 0x34;  // INC (HL)  -- bumps tape[20]
  tape[4] = 0x5F;  // LD E,A    -- A is 0xFF at reset
  tape[5] = 0x3C;  // INC A
  tape[6] = 0x76;  // HALT

  uint8_t last_e = 0;
  for (int draw = 0; draw < 3; ++draw) {
    coevolution::ExecutionResult res = coevolution::ExecuteValidation(
        tape, static_cast<uint8_t>(draw), coevolution::kMaxSteps,
        /*persist_writes=*/true);
    TEST_EXPECT_TRUE(res.halted);
    last_e = res.output_e;
  }

  // Tape chained across all three draws.
  TEST_EXPECT_EQ(static_cast<int>(tape[20]), 3);
  // Registers did not chain: A was 0xFF at the start of the third draw too,
  // so E is 0xFF and not 0xFF + the previous draws' increments.
  TEST_EXPECT_EQ(static_cast<int>(last_e), 0xFF);

  // The partner half is a scratchpad and is re-zeroed between inputs, unlike
  // the program's own half. This tape reads scratch byte 40 into E *before*
  // writing 0xAA there, so E reports what the previous draw left behind: it
  // stays 0 on every draw only because the half is cleared each time.
  uint8_t scratch_tape[coevolution::kTapeLength] = {};
  scratch_tape[0] = 0x3A;  // LD A,(0x0028)  -- read scratch byte 40
  scratch_tape[1] = 0x28;
  scratch_tape[2] = 0x00;
  scratch_tape[3] = 0x5F;  // LD E,A
  scratch_tape[4] = 0x3E;  // LD A,0xAA
  scratch_tape[5] = 0xAA;
  scratch_tape[6] = 0x32;  // LD (0x0028),A  -- write it back to scratch
  scratch_tape[7] = 0x28;
  scratch_tape[8] = 0x00;
  scratch_tape[9] = 0x76;  // HALT

  for (int draw = 0; draw < 3; ++draw) {
    coevolution::ExecutionResult res = coevolution::ExecuteValidation(
        scratch_tape, static_cast<uint8_t>(draw), coevolution::kMaxSteps,
        /*persist_writes=*/true);
    TEST_EXPECT_TRUE(res.halted);
    TEST_EXPECT_EQ(static_cast<int>(res.output_e), 0);
  }

  if (g_test_failures == initial_failures) {
    std::printf(
        "[       OK ] "
        "ExecutionTest.ValidationDrawsChainTapeButResetRegisters\n");
  } else {
    std::printf(
        "[  FAILED  ] "
        "ExecutionTest.ValidationDrawsChainTapeButResetRegisters\n");
  }
}

}  // namespace

int main() {
  std::printf(
      "[==========] Running canonical replicators and paper programs unit "
      "tests.\n");

  TestCanonicalLdirReplicator();
  TestCanonicalLddLoopReplicator();
  TestCanonicalLoadPushReplicator();
  TestRepresentativePaperPrograms();
  TestPopulationReplicatorAggregation();
  TestValidationDrawsChainTapeButResetRegisters();

  if (g_test_failures == 0) {
    std::printf("[  PASSED  ] All replicator tests passed successfully.\n");
    return 0;
  } else {
    std::fprintf(stderr, "[  FAILED  ] %d failure(s) detected.\n",
                 g_test_failures);
    return 1;
  }
}
