/**
 * @file timestamp_recovery_test.cc
 * @brief TimestampController retries attaching to a timestamp service that appears after Init() (S-A2-02)
 *
 * @copyright Copyright (c) 2026
 *
 */
#include <gtest/gtest.h>
#include <unistd.h>

#include <chrono>  // NOLINT
#include <optional>
#include <string>

#include "ara/core/instance_specifier.h"
#include "bindings/common/shm/shm_skeleton.h"
#include "core/timestamp/timestamp_driver.hpp"

namespace srp {
namespace core {
namespace timestamp {
namespace {

using std::chrono::milliseconds;
using TimePoint = std::chrono::steady_clock::time_point;

constexpr milliseconds kRetryPeriod{100};
constexpr int64_t kElapsedMs = 250;

/**
 * Controller with a hand-driven clock that counts its attempts to attach to the service.
 */
class CountingController : public TimestampController {
 public:
  CountingController(const TimePoint* now, const std::string& name)
      : TimestampController(kRetryPeriod, [now] { return *now; }, name) {}
  int attempts{0};

 protected:
  bool TryAttach() override {
    ++attempts;
    return TimestampController::TryAttach();
  }
};

/**
 * S-A2-02: Init() looks for the TIMESTAMP service only once (LoggerService constructor). When the service
 * was missing at that moment GetNewTimeStamp() returned nullopt forever, even after the service appeared.
 * Each test uses its own shared memory name, so it neither depends on nor touches /dev/shm/TIMESTAMP.
 */
class TimestampRetryTest : public ::testing::Test {
 protected:
  TimePoint now_{std::chrono::steady_clock::now()};
  const std::string name_ = "TIMESTAMP_UT_" + std::to_string(getpid()) + "_" +
      ::testing::UnitTest::GetInstance()->current_test_info()->name();
  CountingController controller_{&now_, name_};

  /** Offers the service under name_ with a start point kElapsedMs in the past. */
  void Offer(bindings::com::shm::ShmSkeleton<int64_t>* skeleton) {
    ASSERT_TRUE(skeleton->OfferService().HasValue());
    const int64_t now_ms = std::chrono::duration_cast<milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    skeleton->Send(now_ms - kElapsedMs);
  }
};

TEST_F(TimestampRetryTest, RetriesAfterPeriodAndReturnsTimestamp) {
  EXPECT_FALSE(controller_.GetNewTimeStamp().has_value());  // no service yet
  EXPECT_EQ(controller_.attempts, 1);

  bindings::com::shm::ShmSkeleton<int64_t> skeleton{ara::core::InstanceSpecifier{name_}};
  Offer(&skeleton);
  now_ += kRetryPeriod;

  const auto ts = controller_.GetNewTimeStamp();
  ASSERT_TRUE(ts.has_value()) << "GetNewTimeStamp() stays nullopt after the service appeared";
  EXPECT_GE(ts.value(), kElapsedMs);
  EXPECT_EQ(controller_.attempts, 2);
}

TEST_F(TimestampRetryTest, NoRetryWithinPeriod) {
  EXPECT_FALSE(controller_.GetNewTimeStamp().has_value());
  EXPECT_EQ(controller_.attempts, 1);

  bindings::com::shm::ShmSkeleton<int64_t> skeleton{ara::core::InstanceSpecifier{name_}};
  Offer(&skeleton);
  now_ += kRetryPeriod - milliseconds(1);
  for (int i = 0; i < 3; ++i) {
    EXPECT_FALSE(controller_.GetNewTimeStamp().has_value());
  }
  EXPECT_EQ(controller_.attempts, 1) << "attach retried before the retry period elapsed";

  now_ += milliseconds(1);
  EXPECT_TRUE(controller_.GetNewTimeStamp().has_value());
  EXPECT_EQ(controller_.attempts, 2);
}

TEST_F(TimestampRetryTest, NoAttemptsAfterSuccess) {
  bindings::com::shm::ShmSkeleton<int64_t> skeleton{ara::core::InstanceSpecifier{name_}};
  Offer(&skeleton);
  EXPECT_TRUE(controller_.GetNewTimeStamp().has_value());
  EXPECT_EQ(controller_.attempts, 1);

  for (int i = 0; i < 3; ++i) {
    now_ += 2 * kRetryPeriod;
    EXPECT_TRUE(controller_.GetNewTimeStamp().has_value());
  }
  EXPECT_EQ(controller_.attempts, 1) << "attach retried although the controller is attached";
}

}  // namespace
}  // namespace timestamp
}  // namespace core
}  // namespace srp
