/**
 * @file test_worker_join.cc
 * @brief RefuelController must join its worker before destroying members it uses (audit 2026-12, S-A3-01).
 *
 * @copyright Copyright (c) 2026
 */
#include <gtest/gtest.h>
#include <atomic>
#include <chrono>  // NOLINT
#include <memory>
#include <thread>  // NOLINT
#include "apps/ec/fuel_service/controller/refuel_controller.hpp"

namespace srp::apps {
namespace {

struct Probe {
    std::atomic<bool> in_callback{false};
    std::atomic<bool> release{false};
    std::atomic<bool> callback_destroyed{false};
    std::atomic<bool> destroyed_while_worker_running{false};
};

// Sets Probe::callback_destroyed when the std::function holding the callback (and thus this capture) is destroyed.
struct DestroyGuard {
    explicit DestroyGuard(Probe* p) : probe(p) {}
    DestroyGuard(const DestroyGuard& o) : probe(o.probe) {}
    ~DestroyGuard() { probe->callback_destroyed = true; }
    Probe* probe;
};

}  // namespace

// S-A3-01: the std::jthread used to be declared before the mutex, cv, config and valve callbacks, so it was joined
// last and RefuelingLoop could run on destroyed members. Deterministic check: the worker is blocked inside the main
// valve callback; the destructor must wait for it (join) instead of destroying the callback that is still executing.
TEST(WorkerJoinTest, DestructorJoinsWorkerBeforeDestroyingCallbacks) {
    Probe probe;
    auto c = std::make_unique<RefuelController>();
    Config cfg{};
    cfg.tank_name = "UT_TANK";
    cfg.min_gs_pressure = 4000;
    cfg.max_gs_pressure = 6000;
    cfg.test_pressure = 400;
    cfg.test_max_drop_percent = 10;
    cfg.max_safe_pressure = 6500;
    cfg.max_tanking_time_s = 5;
    DestroyGuard guard(&probe);
    ASSERT_TRUE(c->Initialize(
        cfg,
        [guard, pp = &probe](uint8_t) {
            Probe* p = pp;  // copy: the closure itself may be destroyed while we block
            if (!p->in_callback.exchange(true)) {
                while (!p->release.load()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        },
        nullptr, [guard](uint8_t) {}));
    probe.callback_destroyed = false;  // temporaries of the setup may have fired the guard
    c->timeouts.pressure_test_time_s = 1;
    c->timeouts.pressure_stabilization_time_ms = 3;
    c->timeouts.flow_check_interval_ms = 5;
    c->timeouts.valve_delay_ms = 1;
    c->OnGSPressureReceived(5000);
    c->StartRefueling(RefuelingType_t::PRESSURE, 5500);
    for (int i = 0; i < 1000 && !probe.in_callback.load(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    ASSERT_TRUE(probe.in_callback.load()) << "worker never entered the main valve callback";
    probe.callback_destroyed = false;

    // Releaser: after the destructor had time to run, record whether the callback is already destroyed, then unblock.
    std::thread releaser([&probe] {
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        probe.destroyed_while_worker_running = probe.callback_destroyed.load();
        probe.release = true;
    });
    c.reset();
    releaser.join();

    EXPECT_FALSE(probe.destroyed_while_worker_running.load())
        << "callback destroyed while the worker thread was still executing it (no join in destructor)";
}

// Joining must not stall shutdown: an idle worker (waiting up to 10 s in handleIdle) is woken and joined promptly.
TEST(WorkerJoinTest, DestroyIdleControllerReturnsPromptly) {
    auto c = std::make_unique<RefuelController>();
    Config cfg{};
    cfg.tank_name = "UT_TANK";
    cfg.min_gs_pressure = 4000;
    cfg.max_gs_pressure = 6000;
    cfg.test_pressure = 400;
    cfg.test_max_drop_percent = 10;
    cfg.max_safe_pressure = 6500;
    cfg.max_tanking_time_s = 5;
    ASSERT_TRUE(c->Initialize(cfg, [](uint8_t) {}, nullptr, [](uint8_t) {}));
    for (int i = 0; i < 500 && c->GetState() != RefuelingState_t::IDLE; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    ASSERT_EQ(c->GetState(), RefuelingState_t::IDLE);

    const auto start = std::chrono::steady_clock::now();
    c.reset();
    EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds(1));
}

}  // namespace srp::apps
