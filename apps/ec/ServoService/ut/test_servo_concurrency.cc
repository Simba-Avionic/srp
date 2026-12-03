/**
 * @file test_servo_concurrency.cc
 * @brief ServoController: concurrent commands keep the stored position consistent with the hardware
 *
 * @copyright Copyright (c) 2026
 */
// Audit S-A4-07: AutoSetServoPosition was not atomic ("read cfg -> move servo -> store position").
// ServoDriver locks only a single move and ConfigReader only a single read/write, so two concurrent calls for the
// same actuator could store `position` in the opposite order to the real hardware move (same pattern in the
// auto-closing and pulsing threads). The stored position must always match the last PWM value written to the PCA9685.
#include <gtest/gtest.h>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>
#include <thread>  // NOLINT
#include <utility>
#include <vector>
// White-box access: ServoController has no public injection point for the I2C controller or the config file
// (Init() opens the real PCA9685/EEPROM); adding one only for this test would change production code. Same pattern
// as test_servo_errors.cpp.
#define private public  // NOLINT
#define protected public  // NOLINT
#include "apps/ec/ServoService/servoController/servo_controller.hpp"
#undef protected
#undef private
#include "mw/i2c_service/controller/mock/mock_i2ccontroller.h"

using ::testing::_;
using ::testing::Invoke;
using srp::service::ServoController;

namespace {
constexpr uint8_t kId = 60;
constexpr uint16_t kOpenTicks = 102;   // on_pos 0 deg
constexpr uint16_t kClosedTicks = 512;  // off_pos 180 deg
}  // namespace

TEST(ServoConcurrencyTest, ConcurrentAutoSetKeepsPositionConsistentWithHardware) {
  const std::string path = std::string(getenv("TEST_TMPDIR")) + "/servo_cfg_concurrency.json";
  std::ofstream(path) << R"({"servos": [{"actuator_id": 60, "channel": 3, "on_pos": 0, "off_pos": 180}]})";
  auto* c = new ServoController;  // leaked on purpose: ~ServoDriver segfaults in a unit-test process
  c->servo_cfg_mng.LoadServoConfig(path);
  c->servo_ctr_.config.pca9685_XO_corelation = 1.0f;

  std::atomic<uint16_t> last_pwm{0};  // written under ServoDriver::operation_mtx -> real order of hardware moves
  auto mock = std::make_unique<srp::mock::MockI2CController>();
  EXPECT_CALL(*mock, Write(_, _)).WillRepeatedly(Invoke([&](const uint8_t, const std::vector<uint8_t> v) {
    last_pwm = static_cast<uint16_t>(v[5] | (static_cast<uint16_t>(v[7]) << 8));
    return srp::core::ErrorCode::kOk;
  }));
  ::testing::Mock::AllowLeak(mock.get());
  ASSERT_EQ(c->servo_ctr_.driver_.setI2C(std::move(mock)), srp::core::ErrorCode::kOk);

  int mismatches = 0;
  constexpr int kIterations = 100000;
  for (int i = 0; i < kIterations && mismatches == 0; ++i) {
    std::atomic<int> ready{0};
    auto worker = [&](uint8_t state) {
      ready++;
      while (ready.load() < 2) {}
      c->AutoSetServoPosition(kId, state, true);
    };
    std::thread a(worker, 1);
    std::thread b(worker, 0);
    a.join();
    b.join();
    const uint8_t pos = c->ReadServoPosition(kId).value();
    const uint16_t pwm = last_pwm.load();
    const bool hw_open = (pwm == kOpenTicks);
    ASSERT_TRUE(pwm == kOpenTicks || pwm == kClosedTicks) << "unexpected PWM " << pwm;
    if ((pos == 1) != hw_open) {
      ++mismatches;
      ADD_FAILURE() << "iteration " << i << ": stored position " << static_cast<int>(pos)
                    << " but last PWM write is " << pwm << (hw_open ? " (open)" : " (closed)")
                    << " - position/hardware desync";
    }
  }
}
