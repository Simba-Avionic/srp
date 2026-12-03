/**
 * @file test_worker_join.cc
 * @brief RefuelController must stop and join its worker in the destructor (audit 2026-12, S-A3-01).
 *
 * @copyright Copyright (c) 2026
 */
#include <gtest/gtest.h>
#include <atomic>
#include <chrono>  // NOLINT
#include <future>  // NOLINT
#include <memory>
#include "apps/ec/fuel_service/controller/refuel_controller.hpp"

namespace srp::apps {
namespace {

using std::chrono::milliseconds;
using std::chrono::seconds;

// Hard limit for every wait in this file, so a regression fails instead of hanging the test runner.
constexpr auto kWatchdog = seconds(5);

Config MakeConfig() {
    Config cfg{};
    cfg.tank_name = "UT_TANK";
    cfg.min_gs_pressure = 4000;
    cfg.max_gs_pressure = 6000;
    cfg.test_pressure = 400;
    cfg.test_max_drop_percent = 10;
    cfg.max_safe_pressure = 6500;
    cfg.max_tanking_time_s = 5;
    return cfg;
}

// Fires the promise once, on the first call with the given valve position.
struct OneShot {
    std::promise<void> promise;
    std::atomic<bool> fired{false};
    void Fire() {
        if (!fired.exchange(true)) {
            promise.set_value();
        }
    }
};

// Destroys the controller on another thread; the future yields how long the destructor took.
std::future<std::chrono::steady_clock::duration> DestroyAsync(std::unique_ptr<RefuelController>* c) {
    return std::async(std::launch::async, [c] {
        const auto start = std::chrono::steady_clock::now();
        c->reset();
        return std::chrono::steady_clock::now() - start;
    });
}

}  // namespace

// Shared by the blocking valve callback, its capture guard and the test body.
struct CallbackProbe {
    OneShot entered;                     // worker is inside the main valve callback
    OneShot destroyed;                   // the stored callback (its capture) was destroyed
    std::promise<void> release;          // lets the blocked callback return
    std::atomic<bool> armed{false};      // ignore copies destroyed while the callback is being installed
    std::atomic<bool> callback_returned{false};
    std::atomic<bool> destroyed_while_running{false};
};

// Lives in the callback's capture: its destructor runs when the controller destroys the std::function.
struct CaptureGuard {
    explicit CaptureGuard(CallbackProbe* p) : probe(p) {}
    CaptureGuard(const CaptureGuard& other) : probe(other.probe) {}
    ~CaptureGuard() {
        if (probe->armed.load()) {
            probe->destroyed_while_running = !probe->callback_returned.load();
            probe->destroyed.Fire();
        }
    }
    CallbackProbe* probe;
};

// S-A3-01: the destructor did not join the worker; std::jthread (declared before cv, mutex, config and the valve
// callbacks) joined it only after those members were destroyed. Sequence check, no timing as evidence: the worker
// blocks inside the main valve callback, the controller is destroyed on another thread, and the callback object must
// not be destroyed, nor the destructor return, before the callback itself has returned.
TEST(WorkerJoinTest, DestructorJoinsWorkerBeforeDestroyingValveCallback) {
    CallbackProbe probe;
    std::shared_future<void> released = probe.release.get_future().share();
    auto c = std::make_unique<RefuelController>();
    ASSERT_TRUE(c->Initialize(
        MakeConfig(),
        [guard = CaptureGuard(&probe), released](uint8_t pos) {
            // Copy what is needed: without the join the closure itself is destroyed while it blocks.
            CallbackProbe* p = guard.probe;
            std::shared_future<void> release_signal = released;
            if (pos != 2 || p->entered.fired.load()) {  // block only on the first "open 50 %" of the pressure test
                return;
            }
            p->entered.Fire();
            release_signal.wait();
            p->callback_returned = true;
        },
        nullptr, [](uint8_t) {}));
    probe.armed = true;
    c->OnGSPressureReceived(5000);
    c->StartRefueling(RefuelingType_t::PRESSURE, 5500);
    ASSERT_EQ(probe.entered.promise.get_future().wait_for(kWatchdog), std::future_status::ready)
        << "worker never entered the main valve callback";

    std::atomic<bool> returned_before_callback{false};
    auto destroyed = std::async(std::launch::async, [&c, &probe, &returned_before_callback] {
        c.reset();
        returned_before_callback = !probe.callback_returned.load();
    });
    // Without the join the callback is destroyed right away (event fires); with it the destructor blocks in join()
    // until the callback is released, so the wait only times out. Release in both cases.
    probe.destroyed.promise.get_future().wait_for(milliseconds(500));
    probe.release.set_value();
    ASSERT_EQ(destroyed.wait_for(kWatchdog), std::future_status::ready) << "destructor did not return";

    EXPECT_TRUE(probe.destroyed.fired.load());
    EXPECT_FALSE(probe.destroyed_while_running.load())
        << "valve callback destroyed while the worker was still executing it";
    EXPECT_FALSE(returned_before_callback.load()) << "destructor returned before the worker left the valve callback";
}

// Joining must not stall shutdown: the worker waits up to 10 s in handleIdle and has to be woken.
TEST(WorkerJoinTest, DestroyIdleControllerIsPrompt) {
    auto c = std::make_unique<RefuelController>();
    ASSERT_TRUE(c->Initialize(MakeConfig(), [](uint8_t) {}, nullptr, [](uint8_t) {}));
    ASSERT_EQ(c->GetState(), RefuelingState_t::IDLE);

    auto destroyed = DestroyAsync(&c);
    ASSERT_EQ(destroyed.wait_for(seconds(1)), std::future_status::ready) << "idle worker was not woken by the destructor";
    EXPECT_LT(destroyed.get(), seconds(1));
}

// The same while the worker waits for tank pressure in PRESSURE_TEST (it would otherwise run until max_tanking_time_s).
TEST(WorkerJoinTest, DestroyDuringPressureTestIsPrompt) {
    OneShot in_pressure_test;
    auto c = std::make_unique<RefuelController>();
    ASSERT_TRUE(c->Initialize(
        MakeConfig(),
        [&in_pressure_test](uint8_t pos) {
            if (pos == 2) {
                in_pressure_test.Fire();
            }
        },
        nullptr, [](uint8_t) {}));
    c->OnGSPressureReceived(5000);
    c->StartRefueling(RefuelingType_t::PRESSURE, 5500);
    ASSERT_EQ(in_pressure_test.promise.get_future().wait_for(kWatchdog), std::future_status::ready)
        << "worker never started the pressure test";
    ASSERT_EQ(c->GetState(), RefuelingState_t::PRESSURE_TEST);

    auto destroyed = DestroyAsync(&c);
    ASSERT_EQ(destroyed.wait_for(seconds(1)), std::future_status::ready)
        << "worker waiting for pressure was not woken by the destructor";
    EXPECT_LT(destroyed.get(), seconds(1));
}

}  // namespace srp::apps
