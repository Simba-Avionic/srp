/**
 * @file test_radio_controller_large_read.cc
 * @brief (S-A1-02) RX loop uses uint8_t index over a UART read buffer (>255 B => endless loop)
 *
 * @copyright Copyright (c) 2026
 *
 */
#include <gtest/gtest.h>

#include <atomic>
#include <chrono>  // NOLINT
#include <memory>
#include <optional>
#include <stop_token>  // NOLINT
#include <thread>  // NOLINT
#include <utility>
#include <vector>

#include "apps/ec/radio_service/radio_controller.hpp"
#include "core/uart/mock_uart_driver.hpp"

using ::testing::_;
using ::testing::An;
using ::testing::Invoke;
using ::testing::NiceMock;
using ::testing::Return;
using srp::core::uart::UartConfig;

namespace {
// MAVLink v1 heartbeat (sysid 255, compid 190), 17 bytes
const std::vector<uint8_t> kHeartbeat{0xfe, 0x09, 0x00, 0xff, 0xbe, 0x00, 0x00, 0x00, 0x00, 0x00,
                                      0x06, 0x08, 0x00, 0x04, 0x03, 0x49, 0x21
};
constexpr int kFrames = 17;      // 17 * 17 = 289 B
constexpr size_t kReadSize = 300;  // 289 B of frames + 11 B of zero padding

struct State {
  std::atomic<int> callbacks{0};
  std::atomic<int> wait_calls{0};
  std::atomic<bool> delivered{false};
};
}  // namespace

// S-A1-02: the RX loop used to index the read buffer with a uint8_t. For a single Read() of
// >= 256 B the index wrapped 255 -> 0 and the loop never ended: the RX thread did not return
// to WaitForData()/stop_requested() and re-delivered the first 256 B forever. Every frame must
// be delivered exactly once and the loop must return to WaitForData(). The controller is
// intentionally leaked when the loop is stuck (its destructor would join forever); the process
// exit reaps the spinning thread.
TEST(RadioControllerLargeRead, ReadLargerThan255BytesIsProcessedOnceAndLoopContinues) {
  auto st = std::make_shared<State>();
  std::vector<uint8_t> data;
  for (int i = 0; i < kFrames; ++i) data.insert(data.end(), kHeartbeat.begin(), kHeartbeat.end());
  data.resize(kReadSize, 0x00);

  auto mock = std::make_unique<NiceMock<MockUartDriver>>();
  auto* uart = mock.get();
  ::testing::Mock::AllowLeak(uart);  // leaked on purpose when the RX loop is stuck
  ON_CALL(*uart, Open(_, An<const UartConfig&>())).WillByDefault(Return(true));
  ON_CALL(*uart, WaitForData(_, _))
      .WillByDefault(Invoke([st](std::chrono::milliseconds, const std::stop_token&) {
        st->wait_calls++;
        if (!st->delivered.exchange(true)) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        return false;
      }));
  ON_CALL(*uart, Read(_)).WillByDefault(Invoke([data](size_t) -> std::optional<std::vector<uint8_t>> {
    static std::atomic<bool> once{false};
    if (once.exchange(true)) return std::nullopt;
    return data;
  }));

  auto* controller = new srp::apps::radio::MavRadioController(std::move(mock));
  std::stop_source stop;
  controller->Init({"/dev/ttyS1", 57600}, [st](const mavlink_message_t&) {
    if (st->callbacks.fetch_add(1) > 1000) std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }, stop.get_token());

  // loop should return to WaitForData() (2nd call) after processing the buffer
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  while (st->wait_calls.load() < 2 && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  const bool returned = st->wait_calls.load() >= 2;
  const int cb = st->callbacks.load();
  if (returned) {
    stop.request_stop();
    delete controller;  // only safe when the RX loop is not stuck
  }
  EXPECT_TRUE(returned) << "RX thread stuck in the parse loop (uint8_t index wrapped), callbacks=" << cb;
  EXPECT_EQ(cb, kFrames) << "each frame must be delivered exactly once";
}
