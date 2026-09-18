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

#ifndef COEVOLUTION_Z80_Z80_CONFIG_H_
#define COEVOLUTION_Z80_Z80_CONFIG_H_

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// Z80 emulator configuration options.
typedef struct z80_config {
  // When enabled, treats 0xED 0xB0 (LDIR), 0xED 0xB8 (LDDR), and 0xED 0xA0
  // (LDI) as NOPs without executing the copy, while leaving 0xED 0xA8 (LDD)
  // enabled.
  bool disable_ldir_family;
} z80_config;

#ifdef __cplusplus
}
#endif

#endif  // COEVOLUTION_Z80_Z80_CONFIG_H_
