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

#if defined(__has_include)
#if __has_include("z80/z80.h")
#include "z80/z80.h"
#else
#include "z80.h"
#endif
#else
#include "z80/z80.h"
#endif

namespace {

// Test assertion macros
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

#define TEST_EXPECT_EQ(a, b)                                              \
  do {                                                                    \
    auto val_a = (a);                                                     \
    auto val_b = (b);                                                     \
    if (val_a != val_b) {                                                 \
      std::fprintf(stderr, "%s:%d: Failure: %s == %s (0x%lX vs 0x%lX)\n", \
                   __FILE__, __LINE__, #a, #b,                            \
                   static_cast<unsigned long>(val_a),                     \
                   static_cast<unsigned long>(val_b));                    \
      g_test_failures++;                                                  \
    }                                                                     \
  } while (0)

// Memory context for 64-byte circular buffer
struct MemoryContext {
  uint8_t memory[64];

  void Clear() { std::memset(memory, 0, sizeof(memory)); }

  void Load(uint16_t addr, const std::vector<uint8_t>& data) {
    for (size_t i = 0; i < data.size(); ++i) {
      memory[(addr + i) & 0x3F] = data[i];
    }
  }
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

void SetupZ80(z80* z, MemoryContext* ctx) {
  z80_init(z);
  z->read_byte = MemoryRead;
  z->write_byte = MemoryWrite;
  z->port_in = PortIn;
  z->port_out = PortOut;
  z->userdata = ctx;
}

// Basic instructions and flag updates
void TestBasicInstructionsAndFlags() {
  std::printf("[ RUN      ] Z80Test.BasicInstructionsAndFlags\n");
  int initial_failures = g_test_failures;

  MemoryContext ctx;
  ctx.Clear();
  z80 cpu;
  SetupZ80(&cpu, &ctx);

  // Program:
  // LD A, 0x12   (0x3E, 0x12)
  // LD B, 0x34   (0x06, 0x34)
  // ADD A, B     (0x80)
  ctx.Load(0, {0x3E, 0x12, 0x06, 0x34, 0x80});
  cpu.pc = 0;

  z80_step(&cpu);  // LD A, 0x12
  TEST_EXPECT_EQ(cpu.a, 0x12);
  TEST_EXPECT_EQ(cpu.pc, 2);

  z80_step(&cpu);  // LD B, 0x34
  TEST_EXPECT_EQ(cpu.b, 0x34);
  TEST_EXPECT_EQ(cpu.pc, 4);

  z80_step(&cpu);  // ADD A, B
  TEST_EXPECT_EQ(cpu.a, 0x46);
  TEST_EXPECT_FALSE(cpu.zf);
  TEST_EXPECT_FALSE(cpu.sf);
  TEST_EXPECT_FALSE(cpu.cf);
  TEST_EXPECT_EQ(cpu.pc, 5);

  // Test zero flag and carry flag on overflow:
  // LD A, 0xFF   (0x3E, 0xFF)
  // ADD A, 0x01  (0xC6, 0x01)
  ctx.Load(5, {0x3E, 0xFF, 0xC6, 0x01});
  z80_step(&cpu);  // LD A, 0xFF
  TEST_EXPECT_EQ(cpu.a, 0xFF);
  z80_step(&cpu);  // ADD A, 0x01
  TEST_EXPECT_EQ(cpu.a, 0x00);
  TEST_EXPECT_TRUE(cpu.zf);
  TEST_EXPECT_TRUE(cpu.cf);
  TEST_EXPECT_FALSE(cpu.sf);

  // Test SUB A (0x97):
  ctx.Load(9, {0x97});
  z80_step(&cpu);
  TEST_EXPECT_EQ(cpu.a, 0x00);
  TEST_EXPECT_TRUE(cpu.zf);
  TEST_EXPECT_TRUE(cpu.nf);
  TEST_EXPECT_FALSE(cpu.cf);

  // Test DEC A (0x3D) from 0x00 -> 0xFF (sign flag set):
  ctx.Load(10, {0x3D});
  z80_step(&cpu);
  TEST_EXPECT_EQ(cpu.a, 0xFF);
  TEST_EXPECT_FALSE(cpu.zf);
  TEST_EXPECT_TRUE(cpu.sf);
  TEST_EXPECT_TRUE(cpu.nf);

  if (g_test_failures == initial_failures) {
    std::printf("[       OK ] Z80Test.BasicInstructionsAndFlags\n");
  } else {
    std::printf("[  FAILED  ] Z80Test.BasicInstructionsAndFlags\n");
  }
}

// 64-byte address wrapping in memory callbacks
void Test64ByteAddressWrapping() {
  std::printf("[ RUN      ] Z80Test.64ByteAddressWrapping\n");
  int initial_failures = g_test_failures;

  MemoryContext ctx;
  ctx.Clear();
  z80 cpu;
  SetupZ80(&cpu, &ctx);

  // Write instruction straddling the 63 -> 0 boundary:
  // At addr 62: LD A, 0x42 (0x3E at 62, 0x42 at 63)
  // At addr 0 (PC=64 wrapped): LD (0x0045), A (0x32 at 0, 0x45 at 1, 0x00 at 2)
  // 0x0045 & 0x3F = 5, so memory[5] should receive 0x42.
  ctx.Load(62, {0x3E, 0x42, 0x32, 0x45, 0x00});
  cpu.pc = 62;

  z80_step(&cpu);  // LD A, 0x42
  TEST_EXPECT_EQ(cpu.a, 0x42);
  TEST_EXPECT_EQ(cpu.pc, 64);

  z80_step(&cpu);  // LD (0x0045), A (fetches from 0, 1, 2)
  TEST_EXPECT_EQ(ctx.memory[5], 0x42);
  TEST_EXPECT_EQ(cpu.pc, 67);

  // Test direct wrapping in callback reads:
  ctx.memory[10] = 0xAA;
  TEST_EXPECT_EQ(MemoryRead(&ctx, 10), 0xAA);
  TEST_EXPECT_EQ(MemoryRead(&ctx, 10 + 64), 0xAA);
  TEST_EXPECT_EQ(MemoryRead(&ctx, 10 + 128), 0xAA);

  // Test direct wrapping in callback writes:
  MemoryWrite(&ctx, 20 + 64 * 3, 0xBB);
  TEST_EXPECT_EQ(ctx.memory[20], 0xBB);

  if (g_test_failures == initial_failures) {
    std::printf("[       OK ] Z80Test.64ByteAddressWrapping\n");
  } else {
    std::printf("[  FAILED  ] Z80Test.64ByteAddressWrapping\n");
  }
}

// Stack pointer wrapping (SP=0x00FF mapping to address 63)
void TestStackPointerWrapping() {
  std::printf("[ RUN      ] Z80Test.StackPointerWrapping\n");
  int initial_failures = g_test_failures;

  MemoryContext ctx;
  ctx.Clear();
  z80 cpu;
  SetupZ80(&cpu, &ctx);

  // Set SP to 0x00FF (0x00FF & 0x3F = 63)
  cpu.sp = 0x00FF;
  cpu.b = 0x12;
  cpu.c = 0x34;
  cpu.d = 0x56;
  cpu.e = 0x78;

  // Program:
  // PUSH BC (0xC5)
  // PUSH DE (0xD5)
  // POP HL  (0xE1)
  // POP AF  (0xF1)
  ctx.Load(0, {0xC5, 0xD5, 0xE1, 0xF1});
  cpu.pc = 0;

  // PUSH BC: SP becomes 0x00FD.
  // Writes low byte 0x34 to addr 0x00FD (61), high byte 0x12 to addr 0x00FE
  // (62).
  z80_step(&cpu);
  TEST_EXPECT_EQ(cpu.sp, 0x00FD);
  TEST_EXPECT_EQ(ctx.memory[61], 0x34);
  TEST_EXPECT_EQ(ctx.memory[62], 0x12);
  TEST_EXPECT_EQ(ctx.memory[63], 0x00);  // Unmodified

  // PUSH DE: SP becomes 0x00FB.
  // Writes low byte 0x78 to addr 0x00FB (59), high byte 0x56 to addr 0x00FC
  // (60).
  z80_step(&cpu);
  TEST_EXPECT_EQ(cpu.sp, 0x00FB);
  TEST_EXPECT_EQ(ctx.memory[59], 0x78);
  TEST_EXPECT_EQ(ctx.memory[60], 0x56);

  // POP HL: restores top of stack into HL (0x5678), SP becomes 0x00FD.
  z80_step(&cpu);
  TEST_EXPECT_EQ(cpu.sp, 0x00FD);
  TEST_EXPECT_EQ(cpu.h, 0x56);
  TEST_EXPECT_EQ(cpu.l, 0x78);

  // POP AF: restores next value into AF (0x1234), SP becomes 0x00FF.
  z80_step(&cpu);
  TEST_EXPECT_EQ(cpu.sp, 0x00FF);
  TEST_EXPECT_EQ(cpu.a, 0x12);

  if (g_test_failures == initial_failures) {
    std::printf("[       OK ] Z80Test.StackPointerWrapping\n");
  } else {
    std::printf("[  FAILED  ] Z80Test.StackPointerWrapping\n");
  }
}

// HALT opcode (0x76) setting halted=true and halting the loop
void TestHaltInstruction() {
  std::printf("[ RUN      ] Z80Test.HaltInstruction\n");
  int initial_failures = g_test_failures;

  MemoryContext ctx;
  ctx.Clear();
  z80 cpu;
  SetupZ80(&cpu, &ctx);

  // Program:
  // NOP   (0x00)
  // HALT  (0x76)
  // INC A (0x3C)
  ctx.Load(0, {0x00, 0x76, 0x3C});
  cpu.pc = 0;
  cpu.a = 42;

  int steps = 0;
  while (!cpu.halted && steps < 100) {
    z80_step(&cpu);
    steps++;
  }

  TEST_EXPECT_EQ(steps, 2);
  TEST_EXPECT_TRUE(cpu.halted);
  TEST_EXPECT_EQ(cpu.a, 42);  // INC A was not executed
  TEST_EXPECT_EQ(cpu.pc, 2);

  // Stepping while halted should remain halted and not execute instructions
  z80_step(&cpu);
  TEST_EXPECT_TRUE(cpu.halted);
  TEST_EXPECT_EQ(cpu.a, 42);
  TEST_EXPECT_EQ(cpu.pc, 2);

  if (g_test_failures == initial_failures) {
    std::printf("[       OK ] Z80Test.HaltInstruction\n");
  } else {
    std::printf("[  FAILED  ] Z80Test.HaltInstruction\n");
  }
}

// Opcode masking: disable_ldir_family behavior
void TestOpcodeMaskingDisableLdirFamily() {
  std::printf("[ RUN      ] Z80Test.OpcodeMaskingDisableLdirFamily\n");
  int initial_failures = g_test_failures;

  // Subtest 1: disable_ldir_family == false -> LDIR copies all bytes
  {
    MemoryContext ctx;
    ctx.Clear();
    z80 cpu;
    SetupZ80(&cpu, &ctx);
    cpu.config.disable_ldir_family = false;

    // Source data at 10..14
    ctx.Load(10, {0x11, 0x22, 0x33, 0x44, 0x55});
    // LDIR at PC=0 (0xED, 0xB0)
    ctx.Load(0, {0xED, 0xB0});

    cpu.pc = 0;
    cpu.h = 0;
    cpu.l = 10;  // HL = 10
    cpu.d = 0;
    cpu.e = 30;  // DE = 30
    cpu.b = 0;
    cpu.c = 5;  // BC = 5

    int steps = 0;
    while (cpu.pc < 2 && steps < 50) {
      z80_step(&cpu);
      steps++;
    }

    TEST_EXPECT_EQ(cpu.pc, 2);
    TEST_EXPECT_EQ(cpu.b, 0);
    TEST_EXPECT_EQ(cpu.c, 0);
    TEST_EXPECT_EQ(cpu.l, 15);
    TEST_EXPECT_EQ(cpu.e, 35);
    TEST_EXPECT_EQ(ctx.memory[30], 0x11);
    TEST_EXPECT_EQ(ctx.memory[31], 0x22);
    TEST_EXPECT_EQ(ctx.memory[32], 0x33);
    TEST_EXPECT_EQ(ctx.memory[33], 0x44);
    TEST_EXPECT_EQ(ctx.memory[34], 0x55);
  }

  // Subtest 2: disable_ldir_family == true -> LDIR advances PC without copying
  {
    MemoryContext ctx;
    ctx.Clear();
    z80 cpu;
    SetupZ80(&cpu, &ctx);
    cpu.config.disable_ldir_family = true;

    // Source data at 10..14
    ctx.Load(10, {0x11, 0x22, 0x33, 0x44, 0x55});
    // LDIR at PC=0 (0xED, 0xB0) followed by INC A (0x3C)
    ctx.Load(0, {0xED, 0xB0, 0x3C});

    cpu.pc = 0;
    cpu.a = 7;
    cpu.h = 0;
    cpu.l = 10;
    cpu.d = 0;
    cpu.e = 30;
    cpu.b = 0;
    cpu.c = 5;

    // Execute LDIR (should be treated as NOP)
    z80_step(&cpu);
    TEST_EXPECT_EQ(cpu.pc, 2);
    TEST_EXPECT_EQ(cpu.b, 0);
    TEST_EXPECT_EQ(cpu.c, 5);   // Untouched
    TEST_EXPECT_EQ(cpu.l, 10);  // Untouched
    TEST_EXPECT_EQ(cpu.e, 30);  // Untouched
    for (int i = 30; i < 35; ++i) {
      TEST_EXPECT_EQ(ctx.memory[i], 0x00);  // Destination untouched
    }

    // Execute INC A at PC=2
    z80_step(&cpu);
    TEST_EXPECT_EQ(cpu.a, 8);
    TEST_EXPECT_EQ(cpu.pc, 3);
  }

  // Subtest 3: disable_ldir_family == true -> LDI (0xED, 0xA0) is masked as NOP
  {
    MemoryContext ctx;
    ctx.Clear();
    z80 cpu;
    SetupZ80(&cpu, &ctx);
    cpu.config.disable_ldir_family = true;

    ctx.Load(10, {0x99});
    ctx.Load(0, {0xED, 0xA0});

    cpu.pc = 0;
    cpu.h = 0;
    cpu.l = 10;
    cpu.d = 0;
    cpu.e = 30;
    cpu.b = 0;
    cpu.c = 1;

    z80_step(&cpu);
    TEST_EXPECT_EQ(cpu.pc, 2);
    TEST_EXPECT_EQ(cpu.c, 1);
    TEST_EXPECT_EQ(cpu.l, 10);
    TEST_EXPECT_EQ(cpu.e, 30);
    TEST_EXPECT_EQ(ctx.memory[30], 0x00);
  }

  // Subtest 4: disable_ldir_family == true -> LDDR (0xED, 0xB8) is masked as
  // NOP
  {
    MemoryContext ctx;
    ctx.Clear();
    z80 cpu;
    SetupZ80(&cpu, &ctx);
    cpu.config.disable_ldir_family = true;

    ctx.Load(14, {0x88});
    ctx.Load(0, {0xED, 0xB8});

    cpu.pc = 0;
    cpu.h = 0;
    cpu.l = 14;
    cpu.d = 0;
    cpu.e = 34;
    cpu.b = 0;
    cpu.c = 1;

    z80_step(&cpu);
    TEST_EXPECT_EQ(cpu.pc, 2);
    TEST_EXPECT_EQ(cpu.c, 1);
    TEST_EXPECT_EQ(cpu.l, 14);
    TEST_EXPECT_EQ(cpu.e, 34);
    TEST_EXPECT_EQ(ctx.memory[34], 0x00);
  }

  // Subtest 5: disable_ldir_family == true -> LDD (0xED, 0xA8) remains enabled
  {
    MemoryContext ctx;
    ctx.Clear();
    z80 cpu;
    SetupZ80(&cpu, &ctx);
    cpu.config.disable_ldir_family = true;

    ctx.Load(14, {0x77});
    ctx.Load(0, {0xED, 0xA8});

    cpu.pc = 0;
    cpu.h = 0;
    cpu.l = 14;
    cpu.d = 0;
    cpu.e = 34;
    cpu.b = 0;
    cpu.c = 5;

    z80_step(&cpu);
    TEST_EXPECT_EQ(cpu.pc, 2);
    TEST_EXPECT_EQ(ctx.memory[34], 0x77);  // Successfully copied
    TEST_EXPECT_EQ(cpu.l, 13);             // Decremented
    TEST_EXPECT_EQ(cpu.e, 33);             // Decremented
    TEST_EXPECT_EQ(cpu.c, 4);              // Decremented
  }

  if (g_test_failures == initial_failures) {
    std::printf("[       OK ] Z80Test.OpcodeMaskingDisableLdirFamily\n");
  } else {
    std::printf("[  FAILED  ] Z80Test.OpcodeMaskingDisableLdirFamily\n");
  }
}

}  // namespace

int main() {
  std::printf("[==========] Running Z80 emulator unit tests.\n");

  TestBasicInstructionsAndFlags();
  Test64ByteAddressWrapping();
  TestStackPointerWrapping();
  TestHaltInstruction();
  TestOpcodeMaskingDisableLdirFamily();

  if (g_test_failures == 0) {
    std::printf("[  PASSED  ] All 5 tests passed successfully.\n");
    return 0;
  } else {
    std::fprintf(stderr, "[  FAILED  ] %d failure(s) detected.\n",
                 g_test_failures);
    return 1;
  }
}
