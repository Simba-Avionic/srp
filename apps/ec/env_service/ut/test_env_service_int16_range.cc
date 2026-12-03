/**
 * @file test_env_service_int16_range.cc
 * @brief EnvService saturates sensor values to the int16 range (S-A2-04)
 *
 * @copyright Copyright (c) 2026
 *
 */
#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <atomic>
#include <chrono>  // NOLINT
#include <condition_variable>  // NOLINT
#include <cstdint>
#include <iomanip>
#include <limits>
#include <map>
#include <memory>
#include <mutex>  // NOLINT
#include <optional>
#include <sstream>
#include <string>
#include <thread>  // NOLINT
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "mw/i2c_service/controller/mock/mock_ads7828.h"

// The pressure encoding lives inline in the private template EnvService::GenericPressureLoop,
// so the production translation unit is compiled into the test with private access opened.
// The standard headers used by env_service.cpp/hpp are included above so that the macro does not
// reach into them.
#define private public
#include "apps/ec/env_service/env_service.cpp"  // NOLINT
#undef private

namespace {

class AdcSensorForTest : public srp::i2c::ADCSensorController {
 public:
  using srp::i2c::ADCSensorController::setConfig;
  using srp::i2c::ADCSensorController::setPtr;
};

struct FakeEvent {
  void Update(int16_t v) {
    std::lock_guard<std::mutex> lk(mtx);
    value = v;
    got = true;
    cv.notify_all();
  }
  std::mutex mtx;
  std::condition_variable cv;
  bool got = false;
  int16_t value = 0;
};

// Runs EnvService::GenericPressureLoop for sensor 11 (PFS, config a=166.67, b=-99) with the ADC
// returning `volts` and returns the value passed to the event.
std::optional<int16_t> EncodedFor(float volts) {
  using ::testing::_;
  using ::testing::Return;
  auto mock = std::make_unique<srp::mock::MockADS7828>();
  EXPECT_CALL(*mock, GetAdcVoltage(_)).WillRepeatedly(Return(std::optional<float>(volts)));
  auto ctrl = std::make_shared<AdcSensorForTest>();
  EXPECT_EQ(ctrl->setPtr(std::move(mock)), srp::core::ErrorCode::kOk);
  srp::i2c::SensorConfig cfg;
  cfg.channel = 1;
  cfg.a = 166.67f;
  cfg.b = -99.0f;
  ctrl->setConfig({{11, cfg}});

  srp::envService::EnvService svc;
  svc.press_ = ctrl;
  FakeEvent ipc, udp;
  std::stop_source src;
  std::jthread th([&] {
    svc.GenericPressureLoop(src.get_token(), 11, std::chrono::milliseconds(10), "PFS", ipc, udp);
  });
  std::optional<int16_t> out;
  {
    std::unique_lock<std::mutex> lk(ipc.mtx);
    if (ipc.cv.wait_for(lk, std::chrono::seconds(5), [&] { return ipc.got; })) {
      out = ipc.value;
    }
  }
  src.request_stop();
  th.join();
  return out;
}

}  // namespace

// S-A2-04: the pressure value x100 used to be cast to int16_t without a range check. Sensor 11 with
// a=166.67, b=-99 gives 401 bar at 3.0 V; 40100 does not fit in int16 (UB, wrapped to a negative
// pressure). Expected: saturation to INT16_MAX.
TEST(EnvServiceInt16Range, OverrangePressureSaturatesInsteadOfWrapping) {
  const auto encoded = EncodedFor(3.0f);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(encoded.value(), std::numeric_limits<int16_t>::max())
      << "401 bar must saturate, got " << encoded.value();
}

// Same for the negative side: -4 V (faulty ADC path) -> -765.7 bar -> -76568 does not fit in int16.
TEST(EnvServiceInt16Range, NegativeOverrangeSaturates) {
  const auto encoded = EncodedFor(-4.0f);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(encoded.value(), std::numeric_limits<int16_t>::min())
      << "-765 bar must saturate, got " << encoded.value();
}

// 2.0 V -> 166.67 * 2 - 99 = 234.34 bar -> 23434 (truncated), unchanged by the fix.
TEST(EnvServiceInt16Range, PressureInRangeIsEncodedAsBefore) {
  const auto encoded = EncodedFor(2.0f);
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(encoded.value(), 23434);
}

