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

#ifndef COEVOLUTION_CORE_EXECUTION_H_
#define COEVOLUTION_CORE_EXECUTION_H_

#include <cstdint>
#include <vector>

#include "core/types.h"

namespace coevolution {

// Executes validation of a single candidate program P1 with partner buffer
// initialized to zero. Registers initialized to: HL=BC=E=0, A=SP=0xFF
// (SP=0x00FF -> address 63), D=input_x, PC=0. If persist_writes is true,
// modifications P1 makes to bytes 0..31 persist; partner buffer (32..63) is
// discarded. disable_ldir removes LDIR/LDDR/LDI from the instruction set here
// too, so the blocked-family arms run the same language in every phase.
ExecutionResult ExecuteValidation(uint8_t* p1_tape, uint8_t input_x,
                                  int max_steps = kMaxSteps,
                                  bool persist_writes = true,
                                  bool disable_ldir = false);

// Evaluates a program against sampled inputs (e.g. 3 inputs) for a given task.
// Computes passed status, avg steps, circular distance, and interaction
// probability.
ValidationResult EvaluateValidationDraws(
    uint8_t* p1_tape, int task_id, const std::vector<uint8_t>& sampled_inputs,
    float penalty_coeff = kDefaultPenaltyCoeff, bool persist_writes = true,
    bool smooth_fitness = false, bool disable_ldir = false);

// Checks if P1 computes f(x) mod 256 correctly for all inputs in
// {0..domain_size-1} without modifying P1 tape permanently.
bool CheckFullDomainSolved(const uint8_t* p1_tape, int task_id,
                           int max_steps = kMaxSteps, int domain_size = 16,
                           bool disable_ldir = false);

// Executes interaction between P1 (winner/invader) and P2 (loser/resident
// partner). If hardwired_copy is true, memcpy(p2_tape, p1_tape, 32) is executed
// immediately with 0 steps. Otherwise, executes concatenated 64-byte tape with
// HL=BC=E=D=0, A=SP=0xFF, PC=0 up to max_steps.
ExecutionResult ExecuteInteraction(uint8_t* p1_tape, uint8_t* p2_tape,
                                   int max_steps = kMaxSteps,
                                   bool disable_ldir = false,
                                   bool hardwired_copy = false);

}  // namespace coevolution

#endif  // COEVOLUTION_CORE_EXECUTION_H_
