CC ?= gcc
CFLAGS ?= -O3 -std=c11 -Wall -Wextra
CXX ?= g++
CXXFLAGS ?= -O3 -std=c++17 -Wall -Wextra -pthread
INCLUDES = -Ithird_party -Isrc

# Recorded in the provenance sidecars so a figure can name the commit that
# produced its data. Empty outside a git checkout, in which case the sidecar
# simply omits the field.
GIT_SHA := $(shell git rev-parse --short=12 HEAD 2>/dev/null)
ifneq ($(GIT_SHA),)
INCLUDES += -DCOEVOLUTION_GIT_SHA=\"$(GIT_SHA)\"
endif

BUILD_DIR = build
BIN_DIR = bin

TARGET_TEST_Z80 = $(BIN_DIR)/test_z80_emulator
TARGET_TEST_TASKS = $(BIN_DIR)/test_tasks
TARGET_TEST_REPLICATORS = $(BIN_DIR)/test_canonical_replicators
TARGET_TEST_GRID = $(BIN_DIR)/test_grid_and_pairing
TARGET_TEST_LINEAGE = $(BIN_DIR)/test_lineage_tracker
TARGET_TEST_SIMULATION = $(BIN_DIR)/test_simulation_short_run

TARGET_EXP_FIG5 = $(BIN_DIR)/run_fig5_curriculum

TARGET_FIG2 = $(BIN_DIR)/run_fig2_spontaneous_replication
TARGET_FIG3 = $(BIN_DIR)/run_fig3_effects_of_tasks
TARGET_FIG4 = $(BIN_DIR)/run_fig4_genealogy_heatmaps

OBJS_Z80 = $(BUILD_DIR)/z80.o
OBJS_CORE = $(BUILD_DIR)/tasks.o $(BUILD_DIR)/execution.o $(BUILD_DIR)/replicator_detector.o
OBJS_SIM = $(BUILD_DIR)/grid.o $(BUILD_DIR)/thread_pool.o $(BUILD_DIR)/lineage_tracker.o $(BUILD_DIR)/simulation.o
OBJS_LIB = $(OBJS_Z80) $(OBJS_CORE) $(OBJS_SIM)

TEST_TARGETS = $(TARGET_TEST_Z80) $(TARGET_TEST_TASKS) $(TARGET_TEST_REPLICATORS) $(TARGET_TEST_GRID) $(TARGET_TEST_LINEAGE) $(TARGET_TEST_SIMULATION)
EXP_TARGETS = $(TARGET_EXP_FIG5) $(TARGET_FIG2) $(TARGET_FIG3) $(TARGET_FIG4)

.PHONY: all test experiments clean

all: $(TEST_TARGETS) $(EXP_TARGETS)

experiments: $(EXP_TARGETS)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BIN_DIR):
	mkdir -p $(BIN_DIR)

$(BUILD_DIR)/z80.o: third_party/z80/z80.c third_party/z80/z80.h third_party/z80/z80_config.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@

$(BUILD_DIR)/tasks.o: src/core/tasks.cc src/core/tasks.h src/core/types.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(BUILD_DIR)/execution.o: src/core/execution.cc src/core/execution.h src/core/tasks.h src/core/types.h third_party/z80/z80.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(BUILD_DIR)/replicator_detector.o: src/core/replicator_detector.cc src/core/replicator_detector.h src/core/types.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(BUILD_DIR)/grid.o: src/sim/grid.cc src/sim/grid.h src/core/types.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(BUILD_DIR)/thread_pool.o: src/sim/thread_pool.cc src/sim/thread_pool.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(BUILD_DIR)/lineage_tracker.o: src/sim/lineage_tracker.cc src/sim/lineage_tracker.h src/sim/grid.h src/core/types.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(BUILD_DIR)/simulation.o: src/sim/simulation.cc src/sim/simulation.h src/sim/grid.h src/sim/lineage_tracker.h src/sim/thread_pool.h src/core/execution.h src/core/tasks.h src/core/types.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

# Unit test object files and binaries
$(BUILD_DIR)/test_z80_emulator.o: tests/test_z80_emulator.cc third_party/z80/z80.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(TARGET_TEST_Z80): $(OBJS_Z80) $(BUILD_DIR)/test_z80_emulator.o | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(BUILD_DIR)/test_tasks.o: tests/test_tasks.cc src/core/tasks.h src/core/types.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(TARGET_TEST_TASKS): $(OBJS_LIB) $(BUILD_DIR)/test_tasks.o | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(BUILD_DIR)/test_canonical_replicators.o: tests/test_canonical_replicators.cc src/core/execution.h src/core/replicator_detector.h src/core/tasks.h src/core/types.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(TARGET_TEST_REPLICATORS): $(OBJS_LIB) $(BUILD_DIR)/test_canonical_replicators.o | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(BUILD_DIR)/test_grid_and_pairing.o: tests/test_grid_and_pairing.cc src/sim/grid.h src/core/types.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(TARGET_TEST_GRID): $(OBJS_LIB) $(BUILD_DIR)/test_grid_and_pairing.o | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(BUILD_DIR)/test_lineage_tracker.o: tests/test_lineage_tracker.cc src/sim/lineage_tracker.h src/sim/grid.h src/core/types.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(TARGET_TEST_LINEAGE): $(OBJS_LIB) $(BUILD_DIR)/test_lineage_tracker.o | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(BUILD_DIR)/test_simulation_short_run.o: tests/test_simulation_short_run.cc src/sim/simulation.h src/sim/grid.h src/sim/lineage_tracker.h src/sim/thread_pool.h src/core/types.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(TARGET_TEST_SIMULATION): $(OBJS_LIB) $(BUILD_DIR)/test_simulation_short_run.o | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

# Experiment & tool object files and binaries
$(BUILD_DIR)/run_fig5_curriculum.o: src/experiments/run_fig5_curriculum.cc src/sim/simulation.h src/core/tasks.h src/core/types.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(TARGET_EXP_FIG5): $(OBJS_LIB) $(BUILD_DIR)/run_fig5_curriculum.o | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(BUILD_DIR)/run_fig2_spontaneous_replication.o: src/experiments/run_fig2_spontaneous_replication.cc src/utils/cli_parser.h src/utils/csv_writer.h src/sim/simulation.h src/core/types.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(TARGET_FIG2): $(OBJS_LIB) $(BUILD_DIR)/run_fig2_spontaneous_replication.o | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(BUILD_DIR)/run_fig3_effects_of_tasks.o: src/experiments/run_fig3_effects_of_tasks.cc src/utils/cli_parser.h src/utils/csv_writer.h src/sim/simulation.h src/core/types.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(TARGET_FIG3): $(OBJS_LIB) $(BUILD_DIR)/run_fig3_effects_of_tasks.o | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(BUILD_DIR)/run_fig4_genealogy_heatmaps.o: src/experiments/run_fig4_genealogy_heatmaps.cc src/utils/cli_parser.h src/utils/csv_writer.h src/sim/simulation.h src/core/types.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(TARGET_FIG4): $(OBJS_LIB) $(BUILD_DIR)/run_fig4_genealogy_heatmaps.o | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@

test: $(TEST_TARGETS)
	./$(TARGET_TEST_Z80)
	./$(TARGET_TEST_TASKS)
	./$(TARGET_TEST_REPLICATORS)
	./$(TARGET_TEST_GRID)
	./$(TARGET_TEST_LINEAGE)
	./$(TARGET_TEST_SIMULATION)

clean:
	rm -rf $(BUILD_DIR) $(BIN_DIR)
