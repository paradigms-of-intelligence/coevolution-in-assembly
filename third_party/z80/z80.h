// MIT License
//
// Copyright (c) 2019 Nicolas Allemand
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

// Interface of the Z80 CPU emulator, derived from the single-file emulator by
// Nicolas Allemand, https://github.com/superzazu/z80, MIT License,
// Copyright (c) 2019 Nicolas Allemand.

#ifndef COEVOLUTION_Z80_Z80_H_
#define COEVOLUTION_Z80_Z80_H_

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#if defined(__has_include)
#if __has_include("z80/z80_config.h")
#include "z80/z80_config.h"
#else
#include "z80_config.h"
#endif
#else
#include "z80/z80_config.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct z80 z80;
struct z80 {
  uint8_t (*read_byte)(void*, uint16_t);
  void (*write_byte)(void*, uint16_t, uint8_t);
  uint8_t (*port_in)(z80*, uint8_t);
  void (*port_out)(z80*, uint8_t, uint8_t);
  void* userdata;

  z80_config config;

  unsigned long cyc;  // Cycle count (t-states)

  uint16_t pc, sp, ix, iy;                 // Special purpose registers
  uint16_t mem_ptr;                        // "wz" register
  uint8_t a, b, c, d, e, h, l;             // Main registers
  uint8_t a_, b_, c_, d_, e_, h_, l_, f_;  // Alternate registers
  uint8_t i, r;                            // Interrupt vector, memory refresh

  // Flags: sign, zero, yf, half-carry, xf, parity/overflow, negative, carry
  bool sf : 1, zf : 1, yf : 1, hf : 1, xf : 1, pf : 1, nf : 1, cf : 1;

  uint8_t iff_delay;
  uint8_t interrupt_mode;
  uint8_t int_data;
  bool iff1 : 1, iff2 : 1;
  bool halted : 1;
  bool int_pending : 1, nmi_pending : 1;
};

void z80_init(z80* const z);
void z80_step(z80* const z);
void z80_debug_output(z80* const z);
void z80_gen_nmi(z80* const z);
void z80_gen_int(z80* const z, uint8_t data);

#ifdef __cplusplus
}
#endif

#endif  // COEVOLUTION_Z80_Z80_H_
