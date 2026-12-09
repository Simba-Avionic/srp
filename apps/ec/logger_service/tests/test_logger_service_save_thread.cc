/**
 * @file test_logger_service_save_thread.cc
 * @brief LoggerService::start_func_handler is safe against concurrent callers (S-A2-01).
 *
 * @copyright Copyright (c) 2026
 */
#include <gtest/gtest.h>
#include <atomic>
#include <chrono>  // NOLINT
#include <latch>  // NOLINT
#include <memory>
#include <thread>  // NOLINT

// white-box access to LoggerService::save_thread_ / start_func_handler (private, no injection point)
#define private public
#define protected public
#include "apps/ec/logger_service/service/logger_service.hpp"
#undef protected
#undef private

/**
 * S-A2-01: save_thread_ (plain shared_ptr<jthread>) used to be read/modified without a mutex, while
 * the handler is called from the IPC skeleton, UDP skeleton, DID 0x2E and Run(). Two concurrent Stop
 * (status 0) calls both passed the `save_thread_` check, then join()ed the same jthread / reset() the
 * same pointer concurrently (hang or std::system_error).
 * Expected: concurrent Stop calls are safe (no exception, no hang, thread stopped exactly once).
 */
TEST(LoggerServiceSaveThread, ConcurrentStopIsSafe) {
  // leaked on purpose: ~LoggerService tears down real ara proxies/sockets, not usable in a unit-test process
  auto& svc = *new srp::logger::LoggerService;
  constexpr int kIterations = 1000;
  // leaked: if the bug makes the threads hang in join(), they are detached and must outlive the test body
  auto* failures = new std::atomic<int>{0};
  auto* finished = new std::atomic<int>{0};

  for (int i = 0; i < kIterations; ++i) {
    // a running "save thread" whose shutdown takes a while, so both callers are inside the handler together
    svc.save_thread_ = std::make_shared<std::jthread>([](std::stop_token t) {
      while (!t.stop_requested()) std::this_thread::sleep_for(std::chrono::microseconds(100));
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    });
    auto* go = new std::latch(3);
    finished->store(0);
    auto stopper = [&svc, go, failures, finished]() {
      go->arrive_and_wait();
      try {
        svc.start_func_handler(0);
      } catch (...) {
        failures->fetch_add(1);
      }
      finished->fetch_add(1);
    };
    std::thread(stopper).detach();
    std::thread(stopper).detach();
    go->arrive_and_wait();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (finished->load() < 2 && std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    if (finished->load() < 2) {
      ADD_FAILURE() << "iteration " << i << ": concurrent start_func_handler(0) hung/deadlocked";
      break;
    }
    if (failures->load() != 0) break;
    EXPECT_EQ(svc.save_thread_, nullptr);
  }
  EXPECT_EQ(failures->load(), 0) << "concurrent start_func_handler(0) threw (join on same jthread)";
}
