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

#ifndef COEVOLUTION_SIM_THREAD_POOL_H_
#define COEVOLUTION_SIM_THREAD_POOL_H_

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

namespace coevolution {

// Zero-dependency thread pool for parallel batch execution.
class ThreadPool {
 public:
  // Initializes thread pool with specified thread count (0 = hardware
  // concurrency).
  explicit ThreadPool(size_t num_threads = 0);

  // Destructor joins all worker threads.
  ~ThreadPool();

  // Deleted copy and move constructors.
  ThreadPool(const ThreadPool&) = delete;
  ThreadPool& operator=(const ThreadPool&) = delete;
  ThreadPool(ThreadPool&&) = delete;
  ThreadPool& operator=(ThreadPool&&) = delete;

  // Number of worker threads.
  size_t NumThreads() const { return workers_.size(); }

  // Parallel range loop dividing [start, end) into chunks executed by worker
  // threads.
  void ParallelFor(
      int start, int end,
      const std::function<void(int start, int end, int thread_id)>& task,
      int chunk_size = 1024);

 private:
  // Worker loop executed by each background thread.
  void WorkerLoop(int thread_id);

  std::vector<std::thread> workers_;
  std::queue<std::function<void(int thread_id)>> tasks_;
  std::mutex queue_mutex_;
  std::condition_variable cv_task_;
  std::atomic<bool> stop_{false};
};

}  // namespace coevolution

#endif  // COEVOLUTION_SIM_THREAD_POOL_H_
