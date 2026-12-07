/**
 * @file timer_driver.cpp
 * @brief Implementation of static TimerDriver wrapper.
 * @version 0.1
 * @date 2026-12-07
 *
 * @copyright Copyright (c) 2026
 *
 */

#include "core/clock/timer_driver.hpp"

namespace srp {
namespace core {
namespace clock {

TimePoint TimerDriver::Now() {
  return Clock::now();
}

Duration TimerDriver::ElapsedSince(const TimePoint start) {
  return Now() - start;
}

int64_t TimerDriver::ElapsedMsSince(const TimePoint start) {
  return std::chrono::duration_cast<Milliseconds>(Now() - start).count();
}

bool TimerDriver::IsExpired(const TimePoint deadline) {
  return Now() >= deadline;
}

Duration TimerDriver::Remaining(const TimePoint deadline) {
  const auto now = Now();
  if (now >= deadline) {
    return Duration::zero();
  }
  return deadline - now;
}

int64_t TimerDriver::RemainingMs(const TimePoint deadline) {
  return std::chrono::duration_cast<Milliseconds>(Remaining(deadline)).count();
}

}  // namespace clock
}  // namespace core
}  // namespace srp
