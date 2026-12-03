/**
 * @file test_primer_adc_log.cc
 * @brief Logged primer ADC voltage must match its unit (audit 2026-12, S-A3-12).
 *
 * @copyright Copyright (c) 2026
 */
// S-A3-12: VerifyPrimerConection() used to log the ADC voltage (GetAdcVoltage() returns volts, e.g. 2.1)
// with the unit suffix " mV" ("ADC voltage: 2.100000 mV"). The logged value and unit must be consistent.
#include <gtest/gtest.h>
#include <cstdlib>
#include <memory>
#include <mutex>  // NOLINT
#include <string>
#include <utility>
#include <vector>
#include "ara/log/logging_menager.h"
#include "ara/log/sink/log_sink.h"
#include "apps/ec/primer_service/controller/primer_controller.hpp"
#include "mw/i2c_service/controller/mock/mock_i2ccontroller.h"

namespace srp {
namespace primer {
namespace {

std::mutex g_mutex;
std::vector<std::string> g_messages;

class CaptureSink : public ara::log::sink::LogSink {
 public:
  void Log(const ara::log::LogStream& stream) override {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_messages.push_back(stream.ToString());
  }
};

TEST(PrimerAdcLogTest, LoggedVoltageUnitMatchesValue) {
  ara::log::LoggingMenager::Create("ut", static_cast<ara::log::LogMode>(0), ara::log::LogLevel::kInfo);
  ara::log::LoggingMenager::AddSink(std::make_unique<CaptureSink>());
  // Pre-create the "CTRL" logger at kInfo: PrimerController's CreateLogger("CTRL", .., kWarn) returns this one,
  // so the (otherwise filtered) Info message reaches the sink.
  ara::log::LoggingMenager::GetInstance()->CreateLogger("CTRL", "", ara::log::LogLevel::kInfo);

  // Intentionally leaked: ~GPIOController -> StreamIpcSocket::StopRXThread() dereferences a null thread.
  auto* ctrl = new PrimerController();
  auto i2c = std::make_unique<mock::MockI2CController>();
  ::testing::Mock::AllowLeak(i2c.get());
  // raw = 0x0A2E = 2606 -> 2606 / 4096 * 3.3 V = 2.1 V
  EXPECT_CALL(*i2c, WriteRead(::testing::_, ::testing::_, ::testing::_))
      .WillRepeatedly(::testing::Return(std::optional<std::vector<uint8_t>>{{0x0A, 0x2E}}));
  ctrl->Initialize(std::move(i2c));
  ctrl->VerifyPrimerConection();  // kUNKNOWN -> kCONNECTED (2.1 V >= 1.5 V)
  ASSERT_EQ(ctrl->GetPrimerState(), PrimerState_t::kCONNECTED);

  std::string msg;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    for (const auto& m : g_messages) {
      if (m.find("ADC voltage:") != std::string::npos) msg = m;
    }
  }
  ASSERT_FALSE(msg.empty()) << "state-change log with ADC voltage was not captured";
  const std::string key = "ADC voltage: ";
  const char* num = msg.c_str() + msg.find(key) + key.size();
  char* end = nullptr;
  const double value = std::strtod(num, &end);
  const std::string unit(end);
  const double volts = unit.find("mV") != std::string::npos ? value / 1000.0 : value;
  EXPECT_NEAR(volts, 2.1, 0.05) << "log says '" << std::string(num) << "' but the measured voltage is 2.1 V";
}

}  // namespace
}  // namespace primer
}  // namespace srp
