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

#include <exception>
#include <memory>
#include <mutex>
#include <stack>
export module utilities.thread_save_stack;

export namespace Utilities {

struct EmptyStack : std::exception {
  const char *what() const noexcept override { return "empty stack"; }
};

template <typename T> class ThreadSaveStack {
  std::stack<T> data_;
  mutable std::mutex m_;

public:
  ThreadSaveStack() = default;
  ThreadSaveStack(const ThreadSaveStack &other)
  {
    std::lock_guard<std::mutex> lock(other.m_);
    data_ = other.data_;
  }
  ThreadSaveStack &operator=(const ThreadSaveStack &) = delete;
  void push(T value)
  {
    std::lock_guard<std::mutex> lock(m_);
    data_.push(std::move(value));
  }
  std::shared_ptr<T> pop()
  {
    std::lock_guard<std::mutex> lock(m_);
    if (data_.empty())
      throw EmptyStack();
    std::shared_ptr<T> const res(std::make_shared<T>(data_.top()));
    data_.pop();
    return res;
  }
  void pop(T &value)
  {
    std::lock_guard<std::mutex> lock(m_);
    if (data_.empty())
      throw EmptyStack();
    value = data_.top();
    data_.pop();
  }
  bool empty() const
  {
    std::lock_guard<std::mutex> lock(m_);
    return data_.empty();
  }
};

} // namespace Utilities
