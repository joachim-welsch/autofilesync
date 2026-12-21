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
#include <algorithm>
#include <condition_variable>
#include <deque>
#include <exception>
#include <functional>
#include <mutex>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>
module utilities.worker_pool;
import utilities.logging;
import utilities.str_util;

namespace Utilities {

namespace {
void run(WorkerPool::Task &task) // [WorkerPool.md#exceptions]
{
  try {
    task();
  } catch (const std::exception &e) {
    log_error(L"WorkerPool: " + util::string_to_wstring(e.what()));
  } catch (...) {
    log_error(L"WorkerPool: unknown exception");
  }
}
} // namespace

WorkerPool::WorkerPool(unsigned workers)
{
  const unsigned count = std::max(1u, workers);
  workers_.reserve(count);
  for (unsigned worker = 0; worker < count; ++worker)
    workers_.emplace_back([this](std::stop_token stop) { work(stop); });
}

WorkerPool::~WorkerPool() // [WorkerPool.md#destruction]
{
  for (std::jthread &worker : workers_)
    worker.request_stop();
  workers_.clear();
}

unsigned WorkerPool::size() const
{
  return static_cast<unsigned>(workers_.size());
}

unsigned WorkerPool::busy() const
{
  return std::min(size(), running_ + static_cast<unsigned>(waiting_.size()));
}

unsigned WorkerPool::idle() const
{
  const std::lock_guard<std::mutex> lock(mutex_);
  return size() - busy();
}

bool WorkerPool::queued() const // [WorkerPool.md#queued]
{
  const std::lock_guard<std::mutex> lock(mutex_);
  return !waiting_.empty();
}

void WorkerPool::submit(Task task)
{
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    waiting_.push_back(std::move(task));
  }
  wake_.notify_one();
}

bool WorkerPool::try_submit(Task task) // [WorkerPool.md#try_submit]
{
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (busy() == size())
      return false;
    waiting_.push_back(std::move(task));
  }
  wake_.notify_one();
  return true;
}

void WorkerPool::wait_idle() // [WorkerPool.md#wait_idle]
{
  std::unique_lock<std::mutex> lock(mutex_);
  idle_.wait(lock, [this] { return waiting_.empty() && running_ == 0; });
}

bool WorkerPool::take(Task &task, std::stop_token stop)
{
  std::unique_lock<std::mutex> lock(mutex_);
  wake_.wait(lock, stop, [this] { return !waiting_.empty(); });
  if (stop.stop_requested()) // [WorkerPool.md#destruction]
    return false;
  task = std::move(waiting_.front());
  waiting_.pop_front();
  ++running_;
  return true;
}

void WorkerPool::finished()
{
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    --running_;
  }
  idle_.notify_all();
}

void WorkerPool::work(std::stop_token stop)
{
  for (Task task; take(task, stop); finished()) {
    run(task);
    task = nullptr; // [WorkerPool.md#wait_idle]
  }
}

} // namespace Utilities
