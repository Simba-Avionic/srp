/**
 * @file test_env_service_temp_mutex.cc
 * @brief EnvService publishes temperature events under service_mtx_ (S-A2-05)
 *
 * @copyright Copyright (c) 2026
 */
#include <gtest/gtest.h>
#include <atomic>
#include <chrono>  // NOLINT
#include <mutex>  // NOLINT
#include <thread>  // NOLINT
#include <vector>

// white-box access to EnvService::service_mtx_ / sensorIdsToPaths / TempRxCallback (no injection point)
#define private public
#define protected public
#include "apps/ec/env_service/env_service.hpp"
#undef protected
#undef private

/**
 * S-A2-05: pressure threads call skeleton Update() under service_mtx_, while TempRxCallback (RX thread)
 * used to call Update() on the same skeletons without taking it, so both reached the shared send path
 * (IPCSkeletonBindings::HandleEvent) at once.
 * Expected: all Update() calls on the skeletons are serialised by service_mtx_ (never two senders in flight).
 */
TEST(EnvServiceTempMutex, TempUpdateSerialisedWithPressureUpdate) {
  // leaked on purpose: ~EnvService tears down real ara skeletons/sockets, not usable in a unit-test process
  auto& svc = *new srp::envService::EnvService;
  auto* in_flight = new std::atomic<int>{0};
  auto* overlap = new std::atomic<int>{0};
  auto* calls = new std::atomic<int>{0};
  auto cb = [in_flight, overlap, calls](const uint16_t, const std::vector<uint8_t>&) {
    if (in_flight->fetch_add(1) != 0) overlap->fetch_add(1);
    calls->fetch_add(1);
    std::this_thread::sleep_for(std::chrono::microseconds(200));  // widen the critical section
    in_flight->fetch_sub(1);
  };
  svc.service_ipc.newOxidizerPressEvent.SetCallback(cb);
  svc.service_udp.newOxidizerPressEvent.SetCallback(cb);
  svc.service_ipc.newBoardTempEvent1.SetCallback(cb);
  svc.service_udp.newBoardTempEvent1.SetCallback(cb);
  svc.sensorIdsToPaths[1] = {"board_1", "28-test"};

  constexpr int kIterations = 500;
  std::thread pressure([&svc] {
    for (int i = 0; i < kIterations; ++i) {
      std::lock_guard lock(svc.service_mtx_);  // exactly what GenericPressureLoop does (env_service.cpp:232)
      svc.service_ipc.newOxidizerPressEvent.Update(static_cast<int16_t>(i));
      svc.service_udp.newOxidizerPressEvent.Update(static_cast<int16_t>(i));
    }
  });
  srp::mw::temp::TempReadHdr hdr{};
  hdr.actuator_id = 1;
  hdr.value = 21.5F;
  const std::vector<srp::mw::temp::TempReadHdr> data{hdr};
  for (int i = 0; i < kIterations; ++i) {
    svc.TempRxCallback(data);  // RX thread path
  }
  pressure.join();

  EXPECT_EQ(calls->load(), 4 * kIterations);
  EXPECT_EQ(overlap->load(), 0) << "temperature Update() ran concurrently with pressure Update() "
                                   "(TempRxCallback does not take service_mtx_)";
}
