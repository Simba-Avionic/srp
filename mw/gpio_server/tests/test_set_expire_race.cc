/**
 * @file test_set_expire_race.cc
 * @brief SET racing with CheckPinsExpired must not leave the pin off although SET returned kOk (audit S-A6-03)
 *
 * SET used to write the pin before it registered the expire entry, while CheckPinsExpired erased the expired
 * entry, wrote 0 outside the lock and only afterwards looked for a reactivation. A SET landing between those steps
 * left the pin at 0 with an active entry and kOk. Now both sides do GPIO write + map update under one mutex.
 *
 * @copyright Copyright (c) 2026
 */
#include <chrono>  // NOLINT
#include <condition_variable>  // NOLINT
#include <memory>
#include <mutex>  // NOLINT
#include <thread>  // NOLINT
#include <unordered_map>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "gmock/gmock.h"

#include "mw/gpio_server/data/header.hpp"
#include "mw/gpio_server/gpio_mw.hpp"
#include "core/gpio/mock/mock_gpio_driver.h"
#include "communication-core/sockets/mock/mockSocket.h"

namespace {
using ::testing::_;
using ::testing::Invoke;

class Wrapper : public srp::mw::GPIOMWService {
 public:
  void TestInit(std::unique_ptr<MockStreamSocket> s, std::shared_ptr<MockGPIO> g) {
    this->Init(std::move(s), std::move(g));
  }
  void SetConfig(const std::unordered_map<uint8_t, srp::mw::GpioConf>& c) { this->config = c; }
  std::vector<uint8_t> Rx(srp::gpio::ACTION a, uint8_t pin, uint8_t value, uint16_t period = 0) {
    srp::mw::gpio::GpioHdr hdr{a, pin, value, period, false};
    return this->RxCallback("", 0, srp::data::Convert2Vector<srp::mw::gpio::GpioHdr>::Conv(hdr));
  }
  std::chrono::milliseconds Expire() { return this->CheckPinsExpired(); }
  bool HasEntry(uint8_t pin) {
    std::lock_guard<std::mutex> lock(pin_expire_mutex);
    return pin_expire.find(pin) != pin_expire.end();
  }
};
}  // namespace

// SET(1) interleaved with the auto-disable of the previous (just expired) timed SET.
// Expected: after both calls the pin is 1 (SET returned kOk).
TEST(GpioSetExpireRace, SetRacingWithExpireLeavesPinOn) {
  Wrapper service;
  auto socket = std::make_unique<MockStreamSocket>();
  auto gpio = std::make_shared<MockGPIO>();
  std::mutex m;
  std::condition_variable cv;
  bool gate_armed = false;
  bool written = false;
  bool release = false;
  int last_value = -1;
  ON_CALL(*gpio, setValue(_, _, _)).WillByDefault(Invoke(
      [&](const uint16_t&, const uint8_t& v, bool) {
        std::unique_lock<std::mutex> lock(m);
        last_value = v;
        if (v == 1 && gate_armed) {
          // the racing SET: pin is written, now stall before the expire entry is registered
          gate_armed = false;
          written = true;
          cv.notify_all();
          cv.wait_for(lock, std::chrono::seconds(5), [&] { return release; });
        }
        return srp::core::ErrorCode::kOk;
      }));
  service.TestInit(std::move(socket), gpio);
  service.SetConfig({{1, {21, srp::core::gpio::direction_t::OUT}}});

  // first timed SET, let it expire (entry still in the map: nobody called Expire yet)
  ASSERT_EQ(service.Rx(srp::gpio::ACTION::SET, 1, 1, 30).at(0), srp::core::ErrorCode::kOk);
  std::this_thread::sleep_for(std::chrono::milliseconds(80));
  {
    std::lock_guard<std::mutex> lock(m);
    gate_armed = true;
  }

  // refresh SET: writes 1, then blocks inside the driver (before the entry registration)
  std::vector<uint8_t> set_result;
  std::thread setter([&] { set_result = service.Rx(srp::gpio::ACTION::SET, 1, 1, 1000); });
  {
    std::unique_lock<std::mutex> lock(m);
    ASSERT_TRUE(cv.wait_for(lock, std::chrono::seconds(5), [&] { return written; }));
  }

  // expire checker runs now (in its own thread: it must wait for the SET in progress, it must not overtake it)
  std::thread expirer([&] { service.Expire(); });
  std::this_thread::sleep_for(std::chrono::milliseconds(100));

  {
    std::lock_guard<std::mutex> lock(m);
    release = true;
  }
  cv.notify_all();
  setter.join();
  expirer.join();

  ASSERT_EQ(set_result.size(), 1U);
  ASSERT_EQ(set_result[0], srp::core::ErrorCode::kOk);
  ASSERT_TRUE(service.HasEntry(1)) << "SET did not register the expire entry";
  std::lock_guard<std::mutex> lock(m);
  EXPECT_EQ(last_value, 1) << "SET returned kOk with an active entry, but the pin was switched off";
}
