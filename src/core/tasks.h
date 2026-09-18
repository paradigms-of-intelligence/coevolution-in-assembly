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

#ifndef COEVOLUTION_CORE_TASKS_H_
#define COEVOLUTION_CORE_TASKS_H_

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace coevolution {

// Metadata describing a computational task niche.
struct TaskMetadata {
  int task_id;
  std::string name;
  std::string formula;
  int degree;
};

// Computes exact task output for a given 8-bit unsigned input modulo 256.
uint8_t EvaluateTask(int task_id, uint8_t input);

// Computes circular distance modulo 256: min(|a - b|, 256 - |a - b|).
int CircularDistance(uint8_t a, uint8_t b);

// Returns metadata for the given task_id (nullptr if task_id is invalid).
const TaskMetadata* GetTaskMetadata(int task_id);

// Returns the list of standard 32 curriculum tasks (IDs 0..31).
const std::vector<TaskMetadata>& GetAllStandardTasks();

// Returns all registered tasks including extended symbiogenesis tasks.
const std::vector<TaskMetadata>& GetAllRegisteredTasks();

}  // namespace coevolution

#endif  // COEVOLUTION_CORE_TASKS_H_
