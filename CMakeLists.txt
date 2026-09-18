# Copyright 2026 Google LLC
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

cmake_minimum_required(VERSION 3.16)
project(coevolution_in_z80 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Match the warning level used by the Makefile so both build paths gate equally.
if(MSVC)
  add_compile_options(/W4)
else()
  add_compile_options(-Wall -Wextra)
endif()

# Binaries land in bin/ so that the commands in the README are the same
# whichever build system produced them.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin)

find_package(Threads REQUIRED)

# Recorded in the provenance sidecars so a figure can name the commit that
# produced its data. Empty outside a git checkout, in which case the sidecar
# simply omits the field.
execute_process(
  COMMAND git rev-parse --short=12 HEAD
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
  OUTPUT_VARIABLE COEVOLUTION_GIT_SHA
  OUTPUT_STRIP_TRAILING_WHITESPACE
  ERROR_QUIET
)
if(COEVOLUTION_GIT_SHA)
  add_compile_definitions(COEVOLUTION_GIT_SHA="${COEVOLUTION_GIT_SHA}")
endif()

include(CTest)

# Core Z80 emulator library
add_library(z80 STATIC
    third_party/z80/z80.c
    third_party/z80/z80.h
    third_party/z80/z80_config.h
)

target_include_directories(z80 PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/third_party>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
    $<INSTALL_INTERFACE:include>
)

# Core coevolution library
add_library(coevolution_core STATIC
    src/core/tasks.cc
    src/core/tasks.h
    src/core/types.h
    src/core/execution.cc
    src/core/execution.h
    src/core/replicator_detector.cc
    src/core/replicator_detector.h
)

target_link_libraries(coevolution_core PUBLIC z80)
target_include_directories(coevolution_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/third_party>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
)

# Simulation library
add_library(coevolution_sim STATIC
    src/sim/grid.cc
    src/sim/grid.h
    src/sim/thread_pool.cc
    src/sim/thread_pool.h
    src/sim/lineage_tracker.cc
    src/sim/lineage_tracker.h
    src/sim/simulation.cc
    src/sim/simulation.h
)

target_link_libraries(coevolution_sim PUBLIC coevolution_core z80 Threads::Threads)
target_include_directories(coevolution_sim PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/third_party>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
)

# Unit test targets
add_executable(test_z80_emulator tests/test_z80_emulator.cc)
target_link_libraries(test_z80_emulator PRIVATE z80)
target_include_directories(test_z80_emulator PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)
add_test(NAME test_z80_emulator COMMAND test_z80_emulator)

add_executable(test_tasks tests/test_tasks.cc)
target_link_libraries(test_tasks PRIVATE coevolution_core z80)
target_include_directories(test_tasks PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)
add_test(NAME test_tasks COMMAND test_tasks)

add_executable(test_canonical_replicators tests/test_canonical_replicators.cc)
target_link_libraries(test_canonical_replicators PRIVATE coevolution_core z80)
target_include_directories(test_canonical_replicators PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)
add_test(NAME test_canonical_replicators COMMAND test_canonical_replicators)

add_executable(test_grid_and_pairing tests/test_grid_and_pairing.cc)
target_link_libraries(test_grid_and_pairing PRIVATE coevolution_sim coevolution_core z80 Threads::Threads)
target_include_directories(test_grid_and_pairing PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)
add_test(NAME test_grid_and_pairing COMMAND test_grid_and_pairing)

add_executable(test_lineage_tracker tests/test_lineage_tracker.cc)
target_link_libraries(test_lineage_tracker PRIVATE coevolution_sim coevolution_core z80 Threads::Threads)
target_include_directories(test_lineage_tracker PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)
add_test(NAME test_lineage_tracker COMMAND test_lineage_tracker)

add_executable(test_simulation_short_run tests/test_simulation_short_run.cc)
target_link_libraries(test_simulation_short_run PRIVATE coevolution_sim coevolution_core z80 Threads::Threads)
target_include_directories(test_simulation_short_run PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)
add_test(NAME test_simulation_short_run COMMAND test_simulation_short_run)

# Experiment and tool executables
add_executable(run_fig5_curriculum src/experiments/run_fig5_curriculum.cc)
target_link_libraries(run_fig5_curriculum PRIVATE coevolution_sim coevolution_core z80 Threads::Threads)
target_include_directories(run_fig5_curriculum PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

add_executable(run_fig2_spontaneous_replication src/experiments/run_fig2_spontaneous_replication.cc)
target_link_libraries(run_fig2_spontaneous_replication PRIVATE coevolution_sim coevolution_core z80 Threads::Threads)
target_include_directories(run_fig2_spontaneous_replication PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

add_executable(run_fig3_effects_of_tasks src/experiments/run_fig3_effects_of_tasks.cc)
target_link_libraries(run_fig3_effects_of_tasks PRIVATE coevolution_sim coevolution_core z80 Threads::Threads)
target_include_directories(run_fig3_effects_of_tasks PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

add_executable(run_fig4_genealogy_heatmaps src/experiments/run_fig4_genealogy_heatmaps.cc)
target_link_libraries(run_fig4_genealogy_heatmaps PRIVATE coevolution_sim coevolution_core z80 Threads::Threads)
target_include_directories(run_fig4_genealogy_heatmaps PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)
