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

#include "core/execution.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

#include "core/tasks.h"
#include "core/types.h"

#if defined(__has_include)
#if __has_include("z80/z80.h")
#include "z80/z80.h"
#else
#include "z80.h"
#endif
#else
#include "z80/z80.h"
#endif

namespace coevolution {
namespace {

struct MemoryContext {
  uint8_t memory[kAddressSpace];
};

uint8_t MemoryRead(void* userdata, uint16_t addr) {
  auto* ctx = static_cast<MemoryContext*>(userdata);
  return ctx->memory[addr & 0x3F];
}

void MemoryWrite(void* userdata, uint16_t addr, uint8_t val) {
  auto* ctx = static_cast<MemoryContext*>(userdata);
  ctx->memory[addr & 0x3F] = val;
}

uint8_t PortIn(z80* const z, uint8_t port) {
  (void)z;
  (void)port;
  return 0;
}

void PortOut(z80* const z, uint8_t port, uint8_t val) {
  (void)z;
  (void)port;
  (void)val;
}

void SetupZ80Cpu(z80* cpu, MemoryContext* ctx, bool disable_ldir) {
  z80_init(cpu);
  cpu->read_byte = MemoryRead;
  cpu->write_byte = MemoryWrite;
  cpu->port_in = PortIn;
  cpu->port_out = PortOut;
  cpu->userdata = ctx;
  cpu->config.disable_ldir_family = disable_ldir;
  cpu->h = 0;
  cpu->l = 0;
  cpu->b = 0;
  cpu->c = 0;
  cpu->e = 0;
  cpu->d = 0;
  cpu->a = 0xFF;
  cpu->sp = 0x00FF;
  cpu->pc = 0;
}

}  // namespace

ExecutionResult ExecuteValidation(uint8_t* p1_tape, uint8_t input_x,
                                  int max_steps, bool persist_writes,
                                  bool disable_ldir) {
  MemoryContext ctx;
  std::memcpy(ctx.memory, p1_tape, kTapeLength);
  std::memset(ctx.memory + kTapeLength, 0, kTapeLength);

  z80 cpu;
  SetupZ80Cpu(&cpu, &ctx, disable_ldir);
  cpu.d = input_x;

  int steps = 0;
  while (!cpu.halted && steps < max_steps) {
    z80_step(&cpu);
    steps++;
  }

  if (persist_writes) {
    std::memcpy(p1_tape, ctx.memory, kTapeLength);
  }

  return ExecutionResult{steps, static_cast<bool>(cpu.halted), cpu.e};
}

ValidationResult EvaluateValidationDraws(
    uint8_t* p1_tape, int task_id, const std::vector<uint8_t>& sampled_inputs,
    float penalty_coeff, bool persist_writes, bool smooth_fitness,
    bool disable_ldir) {
  if (sampled_inputs.empty()) {
    return ValidationResult{true, kSuccInteractProb, 0.0f, 0.0f};
  }

  uint8_t working_tape[kTapeLength];
  uint8_t* tape_to_use = persist_writes ? p1_tape : working_tape;
  if (!persist_writes) {
    std::memcpy(working_tape, p1_tape, kTapeLength);
  }

  int total_steps = 0;
  int total_dist = 0;
  int executed_inputs = 0;
  bool all_passed = true;

  for (uint8_t input_x : sampled_inputs) {
    executed_inputs++;
    uint8_t target = EvaluateTask(task_id, input_x);
    ExecutionResult res =
        ExecuteValidation(tape_to_use, input_x, kMaxSteps,
                          /*persist_writes=*/true, disable_ldir);
    total_steps += res.steps_executed;
    int dist = CircularDistance(res.output_e, target);
    total_dist += dist;
    if (res.output_e != target) {
      all_passed = false;
      if (!smooth_fitness) {
        break;
      }
    }
  }

  float n = static_cast<float>(executed_inputs);
  float avg_steps = (n > 0.0f) ? (static_cast<float>(total_steps) / n) : 0.0f;
  float avg_distance_norm =
      (n > 0.0f) ? ((static_cast<float>(total_dist) / n) / 128.0f) : 0.0f;

  float p = kBaseInteractProb;
  if (smooth_fitness) {
    float rho =
        1.0f - penalty_coeff * (avg_steps / static_cast<float>(kMaxSteps));
    p = (kSuccInteractProb -
         (kSuccInteractProb - kBaseInteractProb) * avg_distance_norm) *
        rho;
    p = std::max(kBaseInteractProb, p);
  } else {
    if (all_passed) {
      p = kSuccInteractProb -
          penalty_coeff * (avg_steps / static_cast<float>(kMaxSteps));
      p = std::max(0.0f, std::min(1.0f, p));
    } else {
      p = kBaseInteractProb;
    }
  }

  return ValidationResult{all_passed, p, avg_steps, avg_distance_norm};
}

bool CheckFullDomainSolved(const uint8_t* p1_tape, int task_id, int max_steps,
                           int domain_size, bool disable_ldir) {
  for (int x = 0; x < domain_size; ++x) {
    uint8_t temp[kTapeLength];
    std::memcpy(temp, p1_tape, kTapeLength);
    uint8_t input_x = static_cast<uint8_t>(x);
    uint8_t expected = EvaluateTask(task_id, input_x);
    ExecutionResult res = ExecuteValidation(
        temp, input_x, max_steps, /*persist_writes=*/false, disable_ldir);
    if (res.output_e != expected) {
      return false;
    }
  }
  return true;
}

ExecutionResult ExecuteInteraction(uint8_t* p1_tape, uint8_t* p2_tape,
                                   int max_steps, bool disable_ldir,
                                   bool hardwired_copy) {
  if (hardwired_copy) {
    std::memcpy(p2_tape, p1_tape, kTapeLength);
    return ExecutionResult{0, true, 0};
  }

  MemoryContext ctx;
  std::memcpy(ctx.memory, p1_tape, kTapeLength);
  std::memcpy(ctx.memory + kTapeLength, p2_tape, kTapeLength);

  z80 cpu;
  SetupZ80Cpu(&cpu, &ctx, disable_ldir);

  int steps = 0;
  while (!cpu.halted && steps < max_steps) {
    z80_step(&cpu);
    steps++;
  }

  std::memcpy(p1_tape, ctx.memory, kTapeLength);
  std::memcpy(p2_tape, ctx.memory + kTapeLength, kTapeLength);

  return ExecutionResult{steps, static_cast<bool>(cpu.halted), cpu.e};
}

}  // namespace coevolution
