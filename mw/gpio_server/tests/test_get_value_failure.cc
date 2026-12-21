/**
 * @file test_get_value_failure.cc
 * @brief A failed pin read is neither answered nor published as a pin value (audit S-A6-02).
 *
 * @copyright Copyright (c) 2026
 */
#include <chrono>  // NOLINT
#include <condition_variable>  // NOLINT
#include <mutex>  // NOLINT
#include <memory>
#include <optional>
#include <thread>  // NOLINT
#include <unordered_map>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "gmock/gmock.h"

#include "mw/gpio_server/gpio_mw_did.h"
#include "mw/gpio_server/data/header.hpp"
#include "mw/gpio_server/gpio_mw.hpp"
#include "core/gpio/mock/mock_gpio_driver.h"
#include "communication-core/sockets/mock/mockSocket.h"

namespace {
using ::testing::_;
using ::testing::Invoke;
using ::testing::Return;

constexpr uint8_t kPinId = 1;
constexpr uint16_t kPinNum = 21;

class Wrapper : public srp::mw::GPIOMWService {
 public:
  void TestInit(std::unique_ptr<MockStreamSocket> s, std::shared_ptr<MockGPIO> g) {
    this->Init(std::move(s), std::move(g));
  }
  void SetConfig(const std::unordered_map<uint8_t, srp::mw::GpioConf>& c) { this->config = c; }
  std::vector<uint8_t> Rx(srp::gpio::ACTION a, uint8_t pin, uint8_t value) {
    srp::mw::gpio::GpioHdr hdr{a, pin, value, 0, false};
    return this->RxCallback("", 0, srp::data::Convert2Vector<srp::mw::gpio::GpioHdr>::Conv(hdr));
  }
  void Poll(const std::stop_token& t) { this->PollSubscribedPinsLoop(t); }
};
}  // namespace

TEST(GpioGetValueFailure, GetAnswersWithErrorCodeNotWithValue) {
  auto gpio = std::make_shared<MockGPIO>();
  Wrapper service;
  service.TestInit(std::make_unique<MockStreamSocket>(), gpio);
  service.SetConfig({{kPinId, {kPinNum, srp::core::gpio::direction_t::IN}}});
  EXPECT_CALL(*gpio, getValue(kPinNum, _)).WillOnce(Return(std::nullopt));
  const auto res = service.Rx(srp::gpio::ACTION::GET, kPinId, 0);
  // an error code is a single byte; a RES header with value 2 would be a full GpioHdr
  ASSERT_EQ(res.size(), 1U);
  EXPECT_EQ(res[0], srp::core::ErrorCode::kError);
}

TEST(GpioGetValueFailure, GetStillAnswersWithValue) {
  auto gpio = std::make_shared<MockGPIO>();
  Wrapper service;
  service.TestInit(std::make_unique<MockStreamSocket>(), gpio);
  service.SetConfig({{kPinId, {kPinNum, srp::core::gpio::direction_t::IN}}});
  EXPECT_CALL(*gpio, getValue(kPinNum, _)).WillOnce(Return(std::optional<uint8_t>{1}));
  const auto res = service.Rx(srp::gpio::ACTION::GET, kPinId, 0);
  const auto hdr = srp::data::Convert<srp::mw::gpio::GpioHdr>::Conv(res);
  ASSERT_TRUE(hdr.has_value());
  EXPECT_EQ(hdr.value().action, srp::gpio::ACTION::RES);
  EXPECT_EQ(hdr.value().pin_id, kPinId);
  EXPECT_EQ(hdr.value().value, 1);
}

// A failed read in the subscription loop is not a state change: no callback is sent for it.
TEST(GpioGetValueFailure, FailedReadIsNotPublishedToSubscribers) {
  auto gpio = std::make_shared<MockGPIO>();
  auto socket = std::make_unique<MockStreamSocket>();
  EXPECT_CALL(*socket, Transmit(_, _, _)).Times(0);
  std::mutex m;
  std::condition_variable cv;
  int reads = 0;
  ON_CALL(*gpio, getValue(_, _)).WillByDefault(Invoke([&](const uint16_t&, bool) -> std::optional<uint8_t> {
    std::lock_guard<std::mutex> lock(m);
    ++reads;
    cv.notify_all();
    if (reads == 1) {
      return 0;  // initial state
    }
    return std::nullopt;
  }));
  Wrapper service;
  service.TestInit(std::move(socket), gpio);
  service.SetConfig({{kPinId, {kPinNum, srp::core::gpio::direction_t::IN}}});
  ASSERT_EQ(service.Rx(srp::gpio::ACTION::SUBSCRIBE, kPinId, 0).size(), 1U);
  bool enough = false;
  {
    std::jthread poll([&](const std::stop_token& t) { service.Poll(t); });
    // wait (with a deadline) until the loop has seen the initial state and two failed reads
    std::unique_lock<std::mutex> lock(m);
    enough = cv.wait_for(lock, std::chrono::seconds(10), [&] { return reads >= 3; });
  }  // jthread requests stop and joins here
  EXPECT_TRUE(enough);
}

// Read() is public in ara::diag::GenericDiD, so the DID is called through the base class.
class GpioDidReadTest : public ::testing::Test {
 protected:
  GpioDidReadTest()
      : gpio_(std::make_shared<MockGPIO>()),
        did_(ara::core::InstanceSpecifier{"/srp/mw/gpio_service/gpio_pin_did"}, gpio_,
             std::unordered_map<uint8_t, srp::mw::GpioConf>{{kPinId, {kPinNum, srp::core::gpio::direction_t::IN}}}) {}
  std::shared_ptr<MockGPIO> gpio_;
  srp::mw::GpioMWDID did_;
  ara::diag::GenericDiD& did() { return did_; }
};

// the DID used to report a failed read as "pin high" (2 converted to bool)
TEST_F(GpioDidReadTest, FailedReadFailsTheDidInsteadOfReportingHigh) {
  EXPECT_CALL(*gpio_, getValue(kPinNum, _)).WillOnce(Return(std::nullopt));
  const auto res = did().Read();
  ASSERT_FALSE(res.HasValue());
  EXPECT_EQ(res.Error().Value(), static_cast<ara::core::ErrorDomain::CodeType>(
                                     ara::diag::UdsDiagErrc::kFailurePreventsExecutionOfRequestedAction));
}

TEST_F(GpioDidReadTest, ReadReportsPinStateBit) {
  EXPECT_CALL(*gpio_, getValue(kPinNum, _)).WillOnce(Return(std::optional<uint8_t>{1}));
  const auto res = did().Read();
  ASSERT_TRUE(res.HasValue());
  EXPECT_EQ(res.Value().responseData[0], 1 << kPinId);
}
