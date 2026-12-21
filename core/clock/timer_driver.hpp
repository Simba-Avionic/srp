/**
 * @file timer_driver.hpp
 * @brief Static monotonic clock wrapper backed by std::chrono::steady_clock.
 * @version 0.2
 * @date 2026-12-21
 *
 * @copyright Copyright (c) 2026
 *
 */

#ifndef CORE_CLOCK_TIMER_DRIVER_HPP_
#define CORE_CLOCK_TIMER_DRIVER_HPP_

#include <chrono>       // NOLINT
#include <cstdint>
#include <ratio>        // NOLINT
#include <stop_token>   // NOLINT
#include <type_traits>

#include "core/common/condition.h"

namespace srp {
namespace core {
namespace clock {

using Clock = std::chrono::steady_clock;
using TimePoint = Clock::time_point;
using Duration = Clock::duration;
using Milliseconds = std::chrono::milliseconds;
using Microseconds = std::chrono::microseconds;
using Seconds = std::chrono::seconds;

template <typename ClockT = Clock>
class BasicTimerDriver {
 public:
  using ClockType = ClockT;
  using TimePointType = typename ClockT::time_point;
  using DurationType = typename ClockT::duration;

  BasicTimerDriver() = delete;

  [[nodiscard]] static TimePointType Now() noexcept {
    return ClockT::now();
  }

  [[nodiscard]] static DurationType ElapsedSince(const TimePointType start) noexcept {
    const auto now = Now();
    return now <= start ? DurationType::zero() : now - start;
  }

  template <typename Rep, typename Period>
  [[nodiscard]] static bool HasElapsed(
      const TimePointType start,
      const std::chrono::duration<Rep, Period> timeout) noexcept {
    return ElapsedSince(start) >= timeout;
  }

  template <class Rep, class Period>
    requires std::is_integral_v<Rep>
  [[nodiscard]] static TimePointType DeadlineFromNow(
      const std::chrono::duration<Rep, Period> timeout) noexcept {
    using Timeout = std::chrono::duration<Rep, Period>;
    const auto now = Now();
    if (timeout <= Timeout::zero()) {
      return now;
    }
    const auto max_left = TimePointType::max() - now;
    if constexpr (std::ratio_greater_equal_v<Period, typename DurationType::period>) {
      if (timeout > std::chrono::floor<Timeout>(max_left)) {
        return TimePointType::max();  // saturacja
      }
    } else {
      if (std::chrono::ceil<DurationType>(timeout) >= max_left) {
        return TimePointType::max();  // saturacja
      }
    }
    return now + std::chrono::ceil<DurationType>(timeout);
  }

  [[nodiscard]] static bool IsExpired(const TimePointType deadline) noexcept {
    return Now() >= deadline;
  }

  [[nodiscard]] static DurationType Remaining(const TimePointType deadline) noexcept {
    const auto now = Now();
    return now >= deadline ? DurationType::zero() : deadline - now;
  }

  [[nodiscard]] static Milliseconds RemainingMs(const TimePointType deadline) noexcept {
    return std::chrono::ceil<Milliseconds>(Remaining(deadline));
  }

  template <typename Rep, typename Period>
  static void WaitRemaining(const TimePointType start,
                            const std::chrono::duration<Rep, Period> period,
                            const std::stop_token& token) {
    const auto elapsed = ElapsedSince(start);
    if (elapsed < period) {
      core::condition::wait_for(period - elapsed, token);
    }
  }
};

using TimerDriver = BasicTimerDriver<Clock>;

}  // namespace clock
}  // namespace core
}  // namespace srp

#endif  // CORE_CLOCK_TIMER_DRIVER_HPP_
