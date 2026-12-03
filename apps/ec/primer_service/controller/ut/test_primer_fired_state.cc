/**
 * @file test_primer_fired_state.cc
 * @brief Primer state must latch FIRED after a shot (audit 2026-12, S-A3-10).
 *
 * @copyright Copyright (c) 2026
 */
// S-A3-10: EnablePrimer() used to never set kFIRED (assignment commented out), so DisablePrimer()
// (needs kFIRED) always refused and a second EnablePrimer() fired the igniter again. Expected: state
// FIRED after a shot, a repeated shot is rejected without touching GPIO, DisablePrimer() succeeds
// after a shot, and the periodic continuity check does not overwrite FIRED.
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <chrono>  // NOLINT
#include <memory>
#include <optional>
#include <thread>  // NOLINT
#include <utility>
#include <vector>

#include "communication-core/sockets/mock/mockSocket.h"
#include "mw/i2c_service/controller/mock/mock_i2ccontroller.h"

#define private public  // NOLINT
#include "apps/ec/primer_service/controller/primer_controller.hpp"
#undef private

using ::testing::_;
using ::testing::Return;
using srp::core::ErrorCode;
using srp::primer::PrimerState_t;

namespace {
const std::optional<std::vector<uint8_t>> kAdcConnected = std::vector<uint8_t>{0x0E, 0x8C};  // ~3.0 V
const std::optional<std::vector<uint8_t>> kGpioOk = std::vector<uint8_t>{static_cast<uint8_t>(ErrorCode::kOk)};

class PrimerFiredTest : public ::testing::Test {
 protected:
  void SetUp() override {
    auto i2c = std::make_unique<srp::mock::MockI2CController>();
    auto* i2c_raw = i2c.get();
    i2c_raw_ = i2c_raw;
    ::testing::Mock::AllowLeak(i2c_raw);
    // leaked on purpose: ~GPIOController/StreamIpcSocket is not safe in a unit-test process
    ctrl_ = new srp::primer::PrimerController();
    ctrl_->Initialize(std::move(i2c));
    EXPECT_CALL(*i2c_raw, WriteRead(_, _, _)).WillRepeatedly(Return(kAdcConnected));
    auto sock = std::make_unique<::testing::NiceMock<MockStreamSocket>>();
    sock_ = sock.get();
    ::testing::Mock::AllowLeak(sock_);
    (void)ctrl_->gpio_.sock_.release();  // leak the real socket
    ctrl_->gpio_.sock_ = std::move(sock);
    ctrl_->VerifyPrimerConection();
  }
  srp::primer::PrimerController* ctrl_ = nullptr;
  srp::mock::MockI2CController* i2c_raw_ = nullptr;
  MockStreamSocket* sock_ = nullptr;
};
}  // namespace

TEST_F(PrimerFiredTest, SecondEnableIsRejectedAndStateIsFired) {
  ASSERT_EQ(ctrl_->GetPrimerState(), PrimerState_t::kCONNECTED);
  EXPECT_CALL(*sock_, Transmit(_, _, _)).Times(1).WillRepeatedly(Return(kGpioOk));  // one pin, one pulse only
  EXPECT_TRUE(ctrl_->EnablePrimer(false));
  EXPECT_EQ(ctrl_->GetPrimerState(), PrimerState_t::kFIRED) << "state must be FIRED after a shot";
  EXPECT_FALSE(ctrl_->EnablePrimer(false)) << "a second shot must be rejected";
}

TEST_F(PrimerFiredTest, DisablePrimerWorksAfterShot) {
  ASSERT_EQ(ctrl_->GetPrimerState(), PrimerState_t::kCONNECTED);
  EXPECT_CALL(*sock_, Transmit(_, _, _)).WillRepeatedly(Return(kGpioOk));
  ASSERT_TRUE(ctrl_->EnablePrimer(false));
  EXPECT_TRUE(ctrl_->DisablePrimer()) << "DisablePrimer must succeed after a shot";
}

TEST_F(PrimerFiredTest, ContinuityCheckDoesNotClearFiredState) {
  EXPECT_CALL(*sock_, Transmit(_, _, _)).WillRepeatedly(Return(kGpioOk));
  ASSERT_TRUE(ctrl_->EnablePrimer(false));
  // bridge burnt through: continuity voltage drops, but the state stays FIRED
  EXPECT_CALL(*i2c_raw_, WriteRead(_, _, _)).WillRepeatedly(Return(std::vector<uint8_t>{0x00, 0x00}));
  ctrl_->VerifyPrimerConection();
  EXPECT_EQ(ctrl_->GetPrimerState(), PrimerState_t::kFIRED);
  EXPECT_FALSE(ctrl_->EnablePrimer(false));
}

// S-A3-10 (user decision): the latched FIRED state is cleared when the rocket returns to DISARM
// (EngineApp::OnDisarm -> PrimerService::ClearFired). Clearing sends no GPIO command and is refused
// while the igniter pulse of the last shot is still running.
TEST_F(PrimerFiredTest, ClearFiredAfterPulseClearsFiredState) {
  ctrl_->config_.active_time_ms = 20;
  EXPECT_CALL(*sock_, Transmit(_, _, _)).WillRepeatedly(Return(kGpioOk));
  ASSERT_TRUE(ctrl_->EnablePrimer(false));
  ASSERT_EQ(ctrl_->GetPrimerState(), PrimerState_t::kFIRED);
  std::this_thread::sleep_for(std::chrono::milliseconds(60));
  testing::Mock::VerifyAndClearExpectations(sock_);
  EXPECT_CALL(*sock_, Transmit(_, _, _)).Times(0);  // clearing must not drive any pin
  EXPECT_TRUE(ctrl_->ClearFired());
  EXPECT_NE(ctrl_->GetPrimerState(), PrimerState_t::kFIRED) << "DISARM must clear FIRED";
}

TEST_F(PrimerFiredTest, ClearFiredDuringPulseKeepsFiredState) {
  EXPECT_CALL(*sock_, Transmit(_, _, _)).WillRepeatedly(Return(kGpioOk));
  ASSERT_TRUE(ctrl_->EnablePrimer(false));  // default pulse is 2500 ms
  EXPECT_FALSE(ctrl_->ClearFired()) << "clearing during the pulse must be refused";
  EXPECT_EQ(ctrl_->GetPrimerState(), PrimerState_t::kFIRED);
  EXPECT_FALSE(ctrl_->EnablePrimer(false)) << "a refused clear must not re-open the igniter";
}

TEST_F(PrimerFiredTest, ClearFiredWithoutFireIsNoOp) {
  ASSERT_EQ(ctrl_->GetPrimerState(), PrimerState_t::kCONNECTED);
  EXPECT_CALL(*sock_, Transmit(_, _, _)).Times(0);
  EXPECT_TRUE(ctrl_->ClearFired());
  EXPECT_EQ(ctrl_->GetPrimerState(), PrimerState_t::kCONNECTED) << "non-FIRED state must stay untouched";
}

TEST_F(PrimerFiredTest, PrimerCanBeFiredAgainAfterClearAndReverification) {
  ctrl_->config_.active_time_ms = 20;
  EXPECT_CALL(*sock_, Transmit(_, _, _)).WillRepeatedly(Return(kGpioOk));
  ASSERT_TRUE(ctrl_->EnablePrimer(false));
  std::this_thread::sleep_for(std::chrono::milliseconds(60));
  ASSERT_TRUE(ctrl_->ClearFired());
  EXPECT_FALSE(ctrl_->EnablePrimer(false)) << "continuity must be re-verified before a new shot";
  ctrl_->VerifyPrimerConection();
  ASSERT_EQ(ctrl_->GetPrimerState(), PrimerState_t::kCONNECTED);
  EXPECT_TRUE(ctrl_->EnablePrimer(false));
}
