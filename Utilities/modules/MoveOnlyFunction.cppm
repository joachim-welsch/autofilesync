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
#include <cstddef>
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>
export module utilities.move_only_function;

export namespace Utilities {

#ifdef __cpp_lib_move_only_function
template <typename Signature>
using MoveOnlyFunction = std::move_only_function<Signature>;
#else
template <typename Signature>
class MoveOnlyFunction; // [MoveOnlyFunction.md#fallback]

template <typename R, typename... Args> class MoveOnlyFunction<R(Args...)> {
public:
  MoveOnlyFunction() = default;
  MoveOnlyFunction(std::nullptr_t) {}
  template <typename F>
    requires(!std::same_as<std::remove_cvref_t<F>, MoveOnlyFunction>) &&
            std::is_invocable_r_v<R, std::decay_t<F> &, Args...>
  MoveOnlyFunction(F &&callable)
      : call_{[held = std::make_shared<std::decay_t<F>>(
                   std::forward<F>(callable))](Args... args) -> R {
          return std::invoke(*held, std::forward<Args>(args)...);
        }}
  {
  }
  MoveOnlyFunction(MoveOnlyFunction &&) noexcept = default;
  MoveOnlyFunction &operator=(MoveOnlyFunction &&) noexcept = default;
  MoveOnlyFunction(const MoveOnlyFunction &) = delete;
  MoveOnlyFunction &operator=(const MoveOnlyFunction &) = delete;
  explicit operator bool() const noexcept { return static_cast<bool>(call_); }
  R operator()(Args... args) { return call_(std::forward<Args>(args)...); }

private:
  std::function<R(Args...)> call_;
};
#endif

} // namespace Utilities
