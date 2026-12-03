/**
 * @file wait_queue_race_test.cc
 * @brief WaitQueue: no lost wake-up and no data race on std::queue (audit S-A8-01).
 *
 * @copyright Copyright (c) 2026
 *
 */
#include <gtest/gtest.h>

#include <atomic>
#include <chrono>  // NOLINT
#include <future>  // NOLINT
#include <optional>
#include <stop_token>  // NOLINT
#include <thread>      // NOLINT

#include "core/common/wait_queue.h"

namespace {

constexpr int kItems = 200000;

// S-A8-01: Push() used to modify the queue under a different mutex than the one Get() used for its
// predicate/wait: a data race on std::queue and a lost wake-up (consumer sleeps although the queue is not
// empty). Expected: every pushed item is delivered, no race, stop works.
// This target runs without a sanitizer (the race itself is reported by the manual TSan target built from
// the same source, see BUILD); the ping-pong test below hits the lost wake-up window deterministically enough.
TEST(WaitQueueRace, GetDeliversAllItemsWithoutRaceOrLostWakeup) {
  srp::core::WaitQueue<int> queue;
  std::atomic<int> received{0};
  std::promise<void> all_done;
  auto done_future = all_done.get_future();

  std::jthread consumer([&](std::stop_token st) {
    while (true) {
      auto v = queue.Get(st);
      if (!v.has_value()) {
        return;
      }
      if (received.fetch_add(1) + 1 == kItems) {
        all_done.set_value();
      }
    }
  });

  for (int i = 0; i < kItems; ++i) {
    queue.Push(i);
    if ((i & 0x7) == 0) {
      std::this_thread::yield();
    }
  }

  const bool delivered = done_future.wait_for(std::chrono::seconds(10)) == std::future_status::ready;
  const int got = received.load();
  if (!delivered) {
    // Unblock a possibly sleeping consumer so that the jthread can be joined.
    for (int i = 0; i < 8; ++i) {
      queue.Push(-1);
    }
  }
  consumer.request_stop();
  consumer.join();
  EXPECT_TRUE(delivered) << "lost wake-up, consumer received only " << got << " of " << kItems
                         << " items (queue not empty but Get() sleeps)";
}

// Ping-pong: the producer pushes the next item right after the consumer took the previous one, i.e. just when
// the consumer enters Get() on an empty queue (the lost wake-up window). Each item must arrive within the limit.
TEST(WaitQueueRace, PingPongDoesNotLoseWakeUps) {
  constexpr int kRounds = 50000;
  constexpr auto kLimit = std::chrono::seconds(2);
  srp::core::WaitQueue<int> queue;
  std::atomic<int> received{-1};
  std::jthread consumer([&](std::stop_token st) {
    while (true) {
      auto v = queue.Get(st);
      if (!v.has_value()) {
        return;
      }
      received.store(*v, std::memory_order_release);
    }
  });
  int lost_at = -1;
  for (int i = 0; i < kRounds && lost_at < 0; ++i) {
    queue.Push(i);
    const auto deadline = std::chrono::steady_clock::now() + kLimit;
    while (received.load(std::memory_order_acquire) != i) {
      if (std::chrono::steady_clock::now() > deadline) {
        lost_at = i;
        break;
      }
    }
  }
  consumer.request_stop();
  if (lost_at >= 0) {
    queue.Push(-1);  // unblock a consumer sleeping on a lost wake-up so that it can be joined
  }
  consumer.join();
  EXPECT_EQ(lost_at, -1) << "lost wake-up: item " << lost_at << " not delivered within 2 s";
}

// Get(stoken) on an empty queue returns nullopt once stop is requested, and still delivers pending items.
TEST(WaitQueueRace, GetReturnsNulloptOnStopAndDeliversPending) {
  srp::core::WaitQueue<int> queue;
  std::stop_source source;
  std::optional<int> result{42};
  std::jthread waiter([&] { result = queue.Get(source.get_token()); });
  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  source.request_stop();
  waiter.join();
  EXPECT_FALSE(result.has_value());

  queue.Push(7);
  auto pending = queue.Get(source.get_token());
  ASSERT_TRUE(pending.has_value());
  EXPECT_EQ(*pending, 7);
}

}  // namespace
