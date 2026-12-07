/**
 * @file timer_driver.hpp
 * @brief Static monotonic clock wrapper backed by std::chrono::steady_clock.
 * @version 0.1
 * @date 2026-12-07
 *
 * @copyright Copyright (c) 2026
 *
 */

#ifndef CORE_CLOCK_TIMER_DRIVER_HPP_
#define CORE_CLOCK_TIMER_DRIVER_HPP_

#include <chrono>      // NOLINT
#include <cstdint>
#include <stop_token>  // NOLINT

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

class TimerDriver {
 public:
  TimerDriver() = delete;

  static TimePoint Now();

  static Duration ElapsedSince(TimePoint start);

  static int64_t ElapsedMsSince(TimePoint start);

  template <typename Rep, typename Period>
  static bool HasElapsed(const TimePoint start,
                         const std::chrono::duration<Rep, Period> timeout) {
    return (Now() - start) >= timeout;
  }

  template <typename Rep, typename Period>
  static TimePoint DeadlineFromNow(
      const std::chrono::duration<Rep, Period> timeout) {
    return Now() + timeout;
  }

  static bool IsExpired(TimePoint deadline);

  static Duration Remaining(TimePoint deadline);

  static int64_t RemainingMs(TimePoint deadline);

  template <typename Rep, typename Period>
  static void WaitRemaining(const TimePoint start,
                            const std::chrono::duration<Rep, Period> period,
                            const std::stop_token& token) {
    const auto elapsed = ElapsedSince(start);
    if (elapsed < period) {
      core::condition::wait_for(period - elapsed, token);
    }
  }
};

}  // namespace clock
}  // namespace core
}  // namespace srp

#endif  // CORE_CLOCK_TIMER_DRIVER_HPP_
