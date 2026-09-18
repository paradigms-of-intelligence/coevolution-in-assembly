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

#include "sim/thread_pool.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

namespace coevolution {

ThreadPool::ThreadPool(size_t num_threads) {
  if (num_threads == 0) {
    num_threads = std::thread::hardware_concurrency();
  }
  if (num_threads == 0) {
    num_threads = 1;
  }

  workers_.reserve(num_threads);
  for (size_t i = 0; i < num_threads; ++i) {
    workers_.emplace_back(&ThreadPool::WorkerLoop, this, static_cast<int>(i));
  }
}

ThreadPool::~ThreadPool() {
  {
    std::unique_lock<std::mutex> lock(queue_mutex_);
    stop_ = true;
  }
  cv_task_.notify_all();
  for (std::thread& worker : workers_) {
    if (worker.joinable()) {
      worker.join();
    }
  }
}

void ThreadPool::WorkerLoop(int thread_id) {
  while (true) {
    std::function<void(int)> task;
    {
      std::unique_lock<std::mutex> lock(queue_mutex_);
      cv_task_.wait(lock, [this]() { return stop_.load() || !tasks_.empty(); });
      if (stop_.load() && tasks_.empty()) {
        return;
      }
      task = std::move(tasks_.front());
      tasks_.pop();
    }
    task(thread_id);
  }
}

void ThreadPool::ParallelFor(
    int start, int end,
    const std::function<void(int start, int end, int thread_id)>& task,
    int chunk_size) {
  if (start >= end) {
    return;
  }

  chunk_size = std::max(1, chunk_size);

  if (workers_.size() <= 1) {
    // Walk the same chunk boundaries the multi-worker path uses. Callers derive
    // per-chunk RNG seeds from `start`, so handing the whole range over as one
    // chunk would give a single-threaded run a different random stream, and
    // therefore a different trajectory, than an otherwise identical run.
    for (int chunk_start = start; chunk_start < end;
         chunk_start += chunk_size) {
      task(chunk_start, std::min(chunk_start + chunk_size, end), 0);
    }
    return;
  }

  int total_chunks = (end - start + chunk_size - 1) / chunk_size;

  std::mutex completion_mutex;
  std::condition_variable cv_completion;
  int remaining_chunks = total_chunks;

  {
    std::unique_lock<std::mutex> lock(queue_mutex_);
    for (int chunk_start = start; chunk_start < end;
         chunk_start += chunk_size) {
      int chunk_end = std::min(chunk_start + chunk_size, end);
      tasks_.push([&task, chunk_start, chunk_end, &remaining_chunks,
                   &completion_mutex, &cv_completion](int thread_id) {
        task(chunk_start, chunk_end, thread_id);
        // The decrement runs under completion_mutex and the waiter only
        // evaluates its predicate under the same mutex, so the waiter cannot
        // observe zero and return, destroying the mutex and the condition
        // variable, while a worker is still about to lock or signal them.
        std::lock_guard<std::mutex> completion_lock(completion_mutex);
        if (--remaining_chunks == 0) {
          cv_completion.notify_one();
        }
      });
    }
  }

  cv_task_.notify_all();

  std::unique_lock<std::mutex> comp_lock(completion_mutex);
  cv_completion.wait(comp_lock,
                     [&remaining_chunks]() { return remaining_chunks == 0; });
}

}  // namespace coevolution
