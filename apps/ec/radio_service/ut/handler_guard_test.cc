/**
 * @file handler_guard_test.cc
 * @brief GuardedHandler: Set() on the SOME/IP find thread vs Get() + call on the RX/HB threads (audit S-A1-04).
 *
 * The concurrent test is meaningful under ThreadSanitizer: build the manual target
 * //apps/ec/radio_service/ut:handler_guard_tsan. With a bare std::shared_ptr in place of GuardedHandler the same
 * access pattern is reported as a data race, with GuardedHandler it is clean.
 *
 * @copyright Copyright (c) 2026
 */
#include <atomic>
#include <memory>
#include <thread>  // NOLINT

#include "gtest/gtest.h"

#include "apps/ec/radio_service/handler_guard.h"

namespace {
using srp::apps::radio::GuardedHandler;

struct Handler {
  std::atomic<int> calls{0};
  void Call() { calls.fetch_add(1, std::memory_order_relaxed); }
};
}  // namespace

TEST(GuardedHandler, GetReturnsNullBeforeSetAndHandlerAfter) {
  GuardedHandler<Handler> guarded;
  EXPECT_EQ(guarded.Get(), nullptr);
  auto handler = std::make_shared<Handler>();
  guarded.Set(handler);
  EXPECT_EQ(guarded.Get(), handler);
}

TEST(GuardedHandler, SnapshotStaysValidAfterReplace) {
  GuardedHandler<Handler> guarded;
  auto first = std::make_shared<Handler>();
  guarded.Set(first);
  std::weak_ptr<Handler> weak = first;
  auto snapshot = guarded.Get();
  first.reset();
  guarded.Set(std::make_shared<Handler>());
  ASSERT_NE(snapshot, nullptr);
  EXPECT_FALSE(weak.expired());
  snapshot->Call();
  EXPECT_EQ(snapshot->calls.load(), 1);
}

// find thread replaces the handler while two readers (RX, HB) take a snapshot and call it
TEST(GuardedHandler, SetRacingWithTwoReadersIsRaceFree) {
  GuardedHandler<Handler> guarded;
  std::atomic<bool> stop{false};
  std::atomic<int> started{0};
  std::atomic<int> reads{0};
  auto reader = [&] {
    started.fetch_add(1);
    while (!stop.load()) {
      auto h = guarded.Get();
      if (h) {
        h->Call();
        reads.fetch_add(1);
      }
    }
  };
  std::thread rx(reader);
  std::thread hb(reader);
  while (started.load() < 2) {
    std::this_thread::yield();
  }
  for (int i = 0; i < 20000; ++i) {
    guarded.Set(std::make_shared<Handler>());
  }
  stop.store(true);
  rx.join();
  hb.join();
  EXPECT_GT(reads.load(), 0);
}
