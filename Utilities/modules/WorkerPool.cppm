/*
 * Copyright (C) 2026 Joachim Welsch <https://welsch-software.com>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of Utilities, the general-purpose helpers of AutoFileSync.
 *
 * AutoFileSync is free software: you can redistribute it and/or modify it under
 * the terms of the GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option) any later
 * version.
 *
 * AutoFileSync is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along with
 * AutoFileSync. If not, see <https://www.gnu.org/licenses/>.
 */
module;
#include <UtilitiesConfig.h>

#include <concepts>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <stop_token>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>
export module utilities.worker_pool;
export import utilities.move_only_function;

export namespace Utilities {

class WorkerPool { // [WorkerPool.md#WorkerPool]
public:
  using Task = MoveOnlyFunction<void()>;
  explicit WorkerPool(unsigned workers);
  ~WorkerPool(); // [WorkerPool.md#destruction]
  WorkerPool(const WorkerPool &) = delete;
  WorkerPool &operator=(const WorkerPool &) = delete;
  void submit(Task task);
  [[nodiscard]] bool try_submit(Task task); // [WorkerPool.md#try_submit]
  void wait_idle();                         // [WorkerPool.md#wait_idle]
  unsigned size() const;
  unsigned idle() const;
  bool queued() const; // [WorkerPool.md#queued]

private:
  void work(std::stop_token stop);
  [[nodiscard]] bool take(Task &task, std::stop_token stop);
  void finished();
  unsigned busy() const;

  mutable std::mutex mutex_;
  std::condition_variable_any wake_;
  std::condition_variable idle_;
  std::deque<Task> waiting_;
  unsigned running_ = 0;
  std::vector<std::jthread> workers_; // [WorkerPool.md#member-order]
};

} // namespace Utilities
