/**
 * @file timer_driver_test.cc
 * @brief Unit tests for core::clock::BasicTimerDriver using an injected FakeClock.
 * @version 0.1
 * @date 2026-12-21
 *
 * @copyright Copyright (c) 2026
 *
 */

#include <gtest/gtest.h>

#include <chrono>      // NOLINT
#include <stop_token>  // NOLINT

#include "core/clock/timer_driver.hpp"

namespace srp {
namespace core {
namespace clock {
namespace {

struct FakeClock {
  using duration = std::chrono::nanoseconds;
  using rep = duration::rep;
  using period = duration::period;
  using time_point = std::chrono::time_point<FakeClock, duration>;
  static constexpr bool is_steady = true;

  static time_point current;

  static time_point now() noexcept { return current; }

  static void Reset(const time_point tp = time_point{duration::zero()}) noexcept {
    current = tp;
  }

  template <typename Rep, typename Period>
  static void Advance(const std::chrono::duration<Rep, Period> delta) noexcept {
    current += std::chrono::duration_cast<duration>(delta);
  }
};

FakeClock::time_point FakeClock::current{FakeClock::duration::zero()};

struct FakeMsClock {
  using duration = std::chrono::milliseconds;
  using rep = duration::rep;
  using period = duration::period;
  using time_point = std::chrono::time_point<FakeMsClock, duration>;
  static constexpr bool is_steady = true;

  static time_point current;

  static time_point now() noexcept { return current; }
};

FakeMsClock::time_point FakeMsClock::current{FakeMsClock::duration::zero()};

using FakeTimer = BasicTimerDriver<FakeClock>;
using FakeMsTimer = BasicTimerDriver<FakeMsClock>;

class TimerDriverTest : public ::testing::Test {
 protected:
  void SetUp() override {
    FakeClock::Reset(FakeClock::time_point{std::chrono::seconds(1000)});
    FakeMsClock::current = FakeMsClock::time_point{std::chrono::milliseconds(1000)};
  }
};

TEST_F(TimerDriverTest, NowReturnsInjectedClockTime) {
  const auto t0 = FakeTimer::Now();
  EXPECT_EQ(t0, FakeClock::time_point{std::chrono::seconds(1000)});
  FakeClock::Advance(Milliseconds(250));
  EXPECT_EQ(FakeTimer::Now() - t0, Milliseconds(250));
}

TEST_F(TimerDriverTest, ElapsedSinceMeasuresPositiveAndClampsFutureToZero) {
  const auto start = FakeTimer::Now();
  EXPECT_EQ(FakeTimer::ElapsedSince(start), FakeClock::duration::zero());

  FakeClock::Advance(Milliseconds(42));
  EXPECT_EQ(FakeTimer::ElapsedSince(start), Milliseconds(42));

  const auto future = FakeTimer::Now() + Seconds(10);
  EXPECT_EQ(FakeTimer::ElapsedSince(future), FakeClock::duration::zero());
}

TEST_F(TimerDriverTest, HasElapsedChecksBoundaryAndFutureStart) {
  const auto start = FakeTimer::Now();
  EXPECT_FALSE(FakeTimer::HasElapsed(start, Milliseconds(100)));

  FakeClock::Advance(Milliseconds(99));
  EXPECT_FALSE(FakeTimer::HasElapsed(start, Milliseconds(100)));

  FakeClock::Advance(Milliseconds(1));
  EXPECT_TRUE(FakeTimer::HasElapsed(start, Milliseconds(100)));

  FakeClock::Advance(Milliseconds(50));
  EXPECT_TRUE(FakeTimer::HasElapsed(start, Milliseconds(100)));

  const auto future = FakeTimer::Now() + Seconds(5);
  EXPECT_FALSE(FakeTimer::HasElapsed(future, Milliseconds(1)));
}

TEST_F(TimerDriverTest, DeadlineFromNowNormalZeroAndNegative) {
  const auto now = FakeTimer::Now();
  EXPECT_EQ(FakeTimer::DeadlineFromNow(Milliseconds(500)), now + Milliseconds(500));
  EXPECT_EQ(FakeTimer::DeadlineFromNow(Seconds(2)), now + Seconds(2));
  EXPECT_EQ(FakeTimer::DeadlineFromNow(Milliseconds(0)), now);
  EXPECT_EQ(FakeTimer::DeadlineFromNow(Milliseconds(-100)), now);
}

TEST_F(TimerDriverTest, DeadlineFromNowSaturatesWithoutOverflow) {
  EXPECT_EQ(FakeTimer::DeadlineFromNow(Seconds::max()), FakeClock::time_point::max());
  EXPECT_EQ(FakeTimer::DeadlineFromNow(Milliseconds::max()), FakeClock::time_point::max());
  EXPECT_EQ(FakeTimer::DeadlineFromNow(FakeClock::duration::max()), FakeClock::time_point::max());

  FakeClock::Reset(FakeClock::time_point::max() - Milliseconds(5));
  EXPECT_EQ(FakeTimer::DeadlineFromNow(Milliseconds(5)), FakeClock::time_point::max());
  EXPECT_EQ(FakeTimer::DeadlineFromNow(Milliseconds(6)), FakeClock::time_point::max());
  EXPECT_EQ(FakeTimer::DeadlineFromNow(Seconds(1)), FakeClock::time_point::max());
}

TEST_F(TimerDriverTest, DeadlineFromNowCeilsFinerUnitAndSaturates) {
  const auto now = FakeMsTimer::Now();
  EXPECT_EQ(FakeMsTimer::DeadlineFromNow(Microseconds(1)), now + Milliseconds(1));
  EXPECT_EQ(FakeMsTimer::DeadlineFromNow(Microseconds(1000)), now + Milliseconds(1));
  EXPECT_EQ(FakeMsTimer::DeadlineFromNow(Microseconds(1001)), now + Milliseconds(2));

  FakeMsClock::current = FakeMsClock::time_point::max() - Milliseconds(1);
  EXPECT_EQ(FakeMsTimer::DeadlineFromNow(Microseconds(1000)), FakeMsClock::time_point::max());
  EXPECT_EQ(FakeMsTimer::DeadlineFromNow(Microseconds(1001)), FakeMsClock::time_point::max());
  EXPECT_EQ(FakeMsTimer::DeadlineFromNow(Microseconds::max()), FakeMsClock::time_point::max());
}

TEST_F(TimerDriverTest, IsExpiredAndRemaining) {
  const auto deadline = FakeTimer::DeadlineFromNow(Milliseconds(100));
  EXPECT_FALSE(FakeTimer::IsExpired(deadline));
  EXPECT_EQ(FakeTimer::Remaining(deadline), Milliseconds(100));
  EXPECT_EQ(FakeTimer::RemainingMs(deadline), Milliseconds(100));

  FakeClock::Advance(Milliseconds(99) + Microseconds(500));
  EXPECT_FALSE(FakeTimer::IsExpired(deadline));
  EXPECT_EQ(FakeTimer::Remaining(deadline), Microseconds(500));
  EXPECT_EQ(FakeTimer::RemainingMs(deadline), Milliseconds(1));

  FakeClock::Advance(Microseconds(500));
  EXPECT_TRUE(FakeTimer::IsExpired(deadline));
  EXPECT_EQ(FakeTimer::Remaining(deadline), FakeClock::duration::zero());
  EXPECT_EQ(FakeTimer::RemainingMs(deadline), Milliseconds(0));

  FakeClock::Advance(Seconds(5));
  EXPECT_TRUE(FakeTimer::IsExpired(deadline));
  EXPECT_EQ(FakeTimer::Remaining(deadline), FakeClock::duration::zero());
  EXPECT_EQ(FakeTimer::RemainingMs(deadline), Milliseconds(0));
}

TEST_F(TimerDriverTest, RemainingMsRoundsSubMillisecondUp) {
  const auto deadline = FakeTimer::Now() + std::chrono::nanoseconds(1);
  EXPECT_EQ(FakeTimer::RemainingMs(deadline), Milliseconds(1));

  const auto deadline2 = FakeTimer::Now() + Microseconds(1500);
  EXPECT_EQ(FakeTimer::RemainingMs(deadline2), Milliseconds(2));
}

TEST_F(TimerDriverTest, WaitRemainingReturnsImmediatelyWhenElapsedOrStopped) {
  std::stop_source src;
  const auto start = FakeTimer::Now();
  FakeClock::Advance(Milliseconds(100));
  FakeTimer::WaitRemaining(start, Milliseconds(50), src.get_token());

  src.request_stop();
  FakeTimer::WaitRemaining(FakeTimer::Now(), Seconds(60), src.get_token());
}

TEST_F(TimerDriverTest, DefaultSteadyClockAliasWorks) {
  const auto t0 = TimerDriver::Now();
  const auto deadline = TimerDriver::DeadlineFromNow(Milliseconds(10));
  EXPECT_GE(deadline, t0);
  EXPECT_GE(TimerDriver::Now(), t0);
}

}  // namespace
}  // namespace clock
}  // namespace core
}  // namespace srp
