/**
 * @file refuel_controller_shutdown_test.cc
 * @brief Destruction of RefuelController must stop and join the refuelling worker
 *        before any member (callbacks, cv, mutex, config) is destroyed (audit S-A3-01).
 *
 * @copyright Copyright (c) 2026
 *
 */

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>  // NOLINT
#include <condition_variable>  // NOLINT
#include <future>  // NOLINT
#include <memory>
#include <mutex>  // NOLINT
#include <string>
#include <thread>  // NOLINT
#include <vector>

#include "apps/ec/fuel_service/controller/refuel_controller.hpp"

namespace srp::apps {
namespace {

constexpr uint8_t kMainValveOpen100 = 1;
constexpr uint8_t kMainValveOpen50 = 2;
constexpr auto kWatchdog = std::chrono::seconds(5);
constexpr auto kMaxStopTime = std::chrono::seconds(1);

// Thread-safe event log shared by the test and the controller callbacks.
// Always outlives the controller.
class EventLog {
 public:
    void Add(const std::string& event) {
        {
            std::lock_guard<std::mutex> lock(mtx_);
            events_.push_back(event);
        }
        cv_.notify_all();
    }

    std::vector<std::string> Events() {
        std::lock_guard<std::mutex> lock(mtx_);
        return events_;
    }

    size_t Count() {
        std::lock_guard<std::mutex> lock(mtx_);
        return events_.size();
    }

    // Watchdog wait (not a timing assumption): true when `event` was logged.
    bool WaitFor(const std::string& event, std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lock(mtx_);
        return cv_.wait_for(lock, timeout, [&] {
            for (const auto& e : events_) {
                if (e == event) return true;
            }
            return false;
        });
    }

 private:
    std::mutex mtx_;
    std::condition_variable cv_;
    std::vector<std::string> events_;
};

// Logs "callback_destroyed" when the std::function holding it is destroyed.
class DestructionProbe {
 public:
    explicit DestructionProbe(EventLog* log) : log_(log) {}
    DestructionProbe(const DestructionProbe&) = delete;
    DestructionProbe& operator=(const DestructionProbe&) = delete;
    ~DestructionProbe() { log_->Add("callback_destroyed"); }

 private:
    EventLog* log_;
};

Config MakeConfig() {
    Config config;
    config.tank_name = "UT_TANK";
    config.min_gs_pressure = 4000;
    config.max_gs_pressure = 6000;
    config.test_pressure = 400;
    config.test_max_drop_percent = 10;
    config.max_safe_pressure = 6500;
    config.max_tanking_time_s = 60;
    return config;
}

TimeoutConfig MakeTimeouts() {
    TimeoutConfig timeouts;
    timeouts.flow_check_interval_ms = 5;
    timeouts.pressure_stabilization_time_ms = 3;
    timeouts.pressure_test_time_s = 0;
    timeouts.valve_delay_ms = 1;
    return timeouts;
}

// Destroys the controller on another thread; the future is ready when the destructor returned.
std::future<void> DestroyAsync(std::unique_ptr<RefuelController>* controller, EventLog* log) {
    return std::async(std::launch::async, [controller, log] {
        controller->reset();
        log->Add("destructor_returned");
    });
}

}  // namespace

// (a) The worker is blocked inside the main valve callback. The destructor must not destroy
// the callbacks (or return) until the callback has returned and the worker has been joined.
TEST(RefuelControllerShutdownTest, DestructorWaitsForWorkerBlockedInValveCallback) {
    EventLog log;
    std::promise<void> release;
    std::shared_future<void> released = release.get_future().share();

    auto controller = std::make_unique<RefuelController>();
    auto probe = std::make_shared<DestructionProbe>(&log);
    ASSERT_TRUE(controller->Initialize(
        MakeConfig(),
        [probe, &log, released](uint8_t pos) {
            // Copy what is needed to the worker stack: the lambda itself may not be touched
            // after it has been destroyed.
            EventLog* const l = &log;
            const std::shared_future<void> r = released;
            if (pos == kMainValveOpen50) {
                l->Add("callback_entered");
                r.wait();
                l->Add("callback_returned");
            }
        },
        [](uint8_t) {},
        [](uint8_t) {}));
    probe.reset();  // the main valve callback holds the only reference now
    controller->timeouts = MakeTimeouts();

    controller->OnGSPressureReceived(5000);
    controller->StartRefueling(RefuelingType_t::PRESSURE, 1000);
    ASSERT_TRUE(log.WaitFor("callback_entered", kWatchdog));

    auto destroyed = DestroyAsync(&controller, &log);

    // While the worker is blocked in the callback, the callback must stay alive.
    EXPECT_FALSE(log.WaitFor("callback_destroyed", std::chrono::milliseconds(300)))
        << "callbacks destroyed while the worker is still running";
    EXPECT_EQ(destroyed.wait_for(std::chrono::seconds(0)), std::future_status::timeout)
        << "destructor returned while the worker is still running";

    release.set_value();
    ASSERT_EQ(destroyed.wait_for(kWatchdog), std::future_status::ready);

    const std::vector<std::string> expected{
        "callback_entered", "callback_returned", "callback_destroyed", "destructor_returned"};
    EXPECT_EQ(log.Events(), expected);
}

// (b) handleIdle waits up to 10 s; destruction must wake it and finish promptly.
TEST(RefuelControllerShutdownTest, DestructionOfIdleControllerIsPrompt) {
    EventLog log;
    auto controller = std::make_unique<RefuelController>();
    ASSERT_TRUE(controller->Initialize(
        MakeConfig(),
        [&log](uint8_t) { log.Add("main_valve"); },
        [&log](uint8_t) { log.Add("vent_valve"); },
        [&log](uint8_t) { log.Add("dump_valve"); }));
    ASSERT_EQ(controller->GetState(), RefuelingState_t::IDLE);

    auto destroyed = DestroyAsync(&controller, &log);
    ASSERT_EQ(destroyed.wait_for(kMaxStopTime), std::future_status::ready);
    EXPECT_EQ(log.Events(), std::vector<std::string>{"destructor_returned"});
}

// (c) Destruction while waiting for pressure in handlePressureTest / handleRefuelling:
// prompt; the only valve command is the GS main close sent after the join (S-A3-02).
class RefuelControllerShutdownInStateTest : public ::testing::TestWithParam<uint8_t> {};

TEST_P(RefuelControllerShutdownInStateTest, DestructionIsPromptAndOnlyClosesGsMain) {
    const uint8_t wait_for_command = GetParam();
    EventLog log;
    std::promise<void> reached;
    std::atomic<bool> reached_set{false};

    auto controller = std::make_unique<RefuelController>();
    ASSERT_TRUE(controller->Initialize(
        MakeConfig(),
        [&](uint8_t pos) {
            log.Add("main_valve");
            if (pos == wait_for_command && !reached_set.exchange(true)) reached.set_value();
        },
        [&log](uint8_t) { log.Add("vent_valve"); },
        [&log](uint8_t) { log.Add("dump_valve"); }));
    controller->timeouts = MakeTimeouts();

    controller->OnGSPressureReceived(5000);
    if (wait_for_command == kMainValveOpen100) {
        // Pressure test passes immediately; refuelling never reaches the target.
        controller->OnTankPressureReceived(500);
    }
    controller->StartRefueling(RefuelingType_t::PRESSURE, 5000);
    ASSERT_EQ(reached.get_future().wait_for(kWatchdog), std::future_status::ready);

    const size_t commands_before = log.Count();
    auto destroyed = DestroyAsync(&controller, &log);
    ASSERT_EQ(destroyed.wait_for(kMaxStopTime), std::future_status::ready);

    const auto events = log.Events();
    ASSERT_EQ(events.size(), commands_before + 2);
    EXPECT_EQ(events[commands_before], "main_valve") << "unexpected valve command during destruction";
    EXPECT_EQ(events.back(), "destructor_returned");
}

namespace {
std::string ShutdownStateName(const ::testing::TestParamInfo<uint8_t>& info) {
    return info.param == kMainValveOpen50 ? std::string("PressureTest") : std::string("Refuelling");
}
}  // namespace

INSTANTIATE_TEST_SUITE_P(WaitingForPressure, RefuelControllerShutdownInStateTest,
    ::testing::Values(kMainValveOpen50, kMainValveOpen100), ShutdownStateName);

}  // namespace srp::apps
