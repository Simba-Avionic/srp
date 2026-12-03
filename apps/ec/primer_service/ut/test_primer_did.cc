/**
 * @file test_primer_did.cc
 * @brief Primer DID write must not confirm a refused fire (audit 2026-12, S-A3-09).
 *
 * @copyright Copyright (c) 2026
 */
// S-A3-09: PrimerDID::Write used to ignore the result of PrimerController::EnablePrimer() and always
// return a positive UDS response (0x6E) even when the primer was NOT fired (state != CONNECTED).
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <memory>
#include <optional>
#include <utility>
#include <vector>
#include "ara/core/instance_specifier.h"
#include "communication-core/sockets/mock/mockSocket.h"
#include "mw/i2c_service/controller/mock/mock_i2ccontroller.h"

#define private public  // NOLINT: swap the GPIO socket for a mock
#include "apps/ec/primer_service/primer_did.hpp"
#undef private

namespace srp {
namespace primer {
namespace {

constexpr uint8_t kWriteSid = 0x2E;
constexpr uint8_t kDidMsb = 0x12;
constexpr uint8_t kDidLsb = 0x34;
constexpr uint8_t kNrcConditionsNotCorrect = 0x22;
constexpr uint8_t kNrcProgrammingFailure = 0x72;
const std::optional<std::vector<uint8_t>> kAdcConnected = std::vector<uint8_t>{0x0E, 0x8C};  // ~3.0 V

TEST(PrimerDidTest, WriteIsNegativeWhenPrimerRefusedInUnknownState) {
  // Intentionally leaked: ~GPIOController -> StreamIpcSocket::StopRXThread() dereferences a null thread.
  auto* raw = new PrimerController();
  std::shared_ptr<PrimerController> ctrl(raw, [](PrimerController*) {});
  auto i2c = std::make_unique<mock::MockI2CController>();
  ::testing::Mock::AllowLeak(i2c.get());
  ctrl->Initialize(std::move(i2c));  // no VerifyPrimerConection() -> state != kCONNECTED
  ASSERT_NE(ctrl->GetPrimerState(), PrimerState_t::kCONNECTED);

  PrimerDID did{ara::core::InstanceSpecifier{"srp/apps/PrimerService/PrimerDID"}, ctrl};
  const auto res = did.HandleMessage({kWriteSid, kDidMsb, kDidLsb});
  ASSERT_FALSE(res.HasValue()) << "UDS 0x2E returned a positive response although EnablePrimer() refused";
  EXPECT_EQ(res.Error().Value(), kNrcConditionsNotCorrect);
}

TEST(PrimerDidTest, WriteIsProgrammingFailureWhenGpioFails) {
  // Intentionally leaked, as above.
  auto* raw = new PrimerController();
  std::shared_ptr<PrimerController> ctrl(raw, [](PrimerController*) {});
  auto i2c = std::make_unique<mock::MockI2CController>();
  auto* i2c_raw = i2c.get();
  ::testing::Mock::AllowLeak(i2c_raw);
  ctrl->Initialize(std::move(i2c));
  EXPECT_CALL(*i2c_raw, WriteRead(::testing::_, ::testing::_, ::testing::_))
      .WillRepeatedly(::testing::Return(kAdcConnected));
  ctrl->VerifyPrimerConection();
  ASSERT_EQ(ctrl->GetPrimerState(), PrimerState_t::kCONNECTED);
  auto sock = std::make_unique<::testing::NiceMock<MockStreamSocket>>();
  auto* sock_raw = sock.get();
  ::testing::Mock::AllowLeak(sock_raw);
  (void)ctrl->gpio_.sock_.release();  // leak the real socket
  ctrl->gpio_.sock_ = std::move(sock);
  EXPECT_CALL(*sock_raw, Transmit(::testing::_, ::testing::_, ::testing::_))
      .WillRepeatedly(::testing::Return(std::nullopt));  // GPIO server unreachable

  PrimerDID did{ara::core::InstanceSpecifier{"srp/apps/PrimerService/PrimerDID"}, ctrl};
  const auto res = did.HandleMessage({kWriteSid, kDidMsb, kDidLsb});
  ASSERT_FALSE(res.HasValue()) << "UDS 0x2E returned a positive response although the GPIO write failed";
  EXPECT_EQ(res.Error().Value(), kNrcProgrammingFailure);
}

}  // namespace
}  // namespace primer
}  // namespace srp
