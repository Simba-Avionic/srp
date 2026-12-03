/**
 * @file refuel_controller_close_on_shutdown_test.cc
 * @brief Destroying RefuelController in a tanking state must close the GS main valve, and only
 *        that valve, without changing the state (audit 2026-12, S-A3-02).
 *
 * @copyright Copyright (c) 2026
 *
 */

#include <gtest/gtest.h>

#include <chrono>  // NOLINT
#include <condition_variable>  // NOLINT
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>  // NOLINT
#include <ostream>
#include <string>
#include <vector>

#include "apps/ec/fuel_service/controller/refuel_controller.hpp"

namespace srp::apps {
namespace {

constexpr uint8_t kMainClosed = 0;
constexpr uint8_t kMainOpen100 = 1;
constexpr uint8_t kMainOpen50 = 2;
constexpr auto kWatchdog = std::chrono::seconds(5);

struct ValveCommand {
    std::string valve;
    uint8_t pos;
    RefuelingState_t state;  // controller state when the command was issued
    bool operator==(const ValveCommand& o) const {
        return valve == o.valve && pos == o.pos && state == o.state;
    }
};

std::ostream& operator<<(std::ostream& os, const ValveCommand& c) {
    return os << c.valve << "(" << static_cast<int>(c.pos) << ") in " << to_string(c.state);
}

// Thread-safe record of valve commands; outlives the controller.
class ValveLog {
 public:
    void Add(const std::string& valve, uint8_t pos, RefuelingState_t state) {
        {
            std::lock_guard<std::mutex> lock(mtx_);
            commands_.push_back({valve, pos, state});
        }
        cv_.notify_all();
    }

    std::vector<ValveCommand> Commands() {
        std::lock_guard<std::mutex> lock(mtx_);
        return commands_;
    }

    // Watchdog wait (not a timing assumption): true once `valve` was commanded to `pos`
    // `count` times in total.
    bool WaitFor(const std::string& valve, uint8_t pos, size_t count = 1) {
        std::unique_lock<std::mutex> lock(mtx_);
        return cv_.wait_for(lock, kWatchdog, [&] {
            size_t n = 0;
            for (const auto& c : commands_) {
                if (c.valve == valve && c.pos == pos) ++n;
            }
            return n >= count;
        });
    }

 private:
    std::mutex mtx_;
    std::condition_variable cv_;
    std::vector<ValveCommand> commands_;
};

class RefuelControllerCloseOnShutdownTest : public ::testing::Test {
 protected:
    ValveLog log;
    std::unique_ptr<RefuelController> controller = std::make_unique<RefuelController>();
    // Stays valid inside the destructor (unique_ptr::reset() clears get() before deleting).
    RefuelController* raw = controller.get();

    void SetUp() override {
        Config config;
        config.tank_name = "UT_TANK";
        config.min_gs_pressure = 4000;
        config.max_gs_pressure = 6000;
        config.test_pressure = 400;
        config.test_max_drop_percent = 10;
        config.max_safe_pressure = 6500;
        config.max_tanking_time_s = 60;

        ASSERT_TRUE(controller->Initialize(
            config,
            [this](uint8_t pos) { log.Add("main", pos, raw->GetState()); },
            [this](uint8_t pos) { log.Add("vent", pos, raw->GetState()); },
            [this](uint8_t pos) { log.Add("dump", pos, raw->GetState()); }));

        controller->timeouts.pressure_test_time_s = 0;
        controller->timeouts.pressure_stabilization_time_ms = 3;
        controller->timeouts.flow_check_interval_ms = 5;
        controller->timeouts.valve_delay_ms = 1;
    }

    // GS pressure in range; tank pressure passes the pressure test, PRESSURE target not reached.
    void StartUntilRefuelling() {
        controller->OnGSPressureReceived(5000);
        controller->OnTankPressureReceived(500);
        controller->StartRefueling(RefuelingType_t::PRESSURE, 1000);
        ASSERT_TRUE(log.WaitFor("main", kMainOpen100));
    }

    // Destroys the controller; returns the commands issued by the destructor.
    std::vector<ValveCommand> DestroyAndCollect() {
        const size_t before = log.Commands().size();
        controller.reset();
        const auto all = log.Commands();
        return {all.begin() + static_cast<std::ptrdiff_t>(before), all.end()};
    }
};

}  // namespace

TEST_F(RefuelControllerCloseOnShutdownTest, DestructionInPressureTestClosesOnlyGsMain) {
    controller->OnGSPressureReceived(5000);  // tank pressure stays 0: test pressure never reached
    controller->StartRefueling(RefuelingType_t::PRESSURE, 1000);
    ASSERT_TRUE(log.WaitFor("main", kMainOpen50));

    const std::vector<ValveCommand> expected{{"main", kMainClosed, RefuelingState_t::PRESSURE_TEST}};
    EXPECT_EQ(DestroyAndCollect(), expected) << "GS main left open50 or another valve moved on shutdown";
}

TEST_F(RefuelControllerCloseOnShutdownTest, DestructionInRefuellingClosesOnlyGsMain) {
    StartUntilRefuelling();

    const std::vector<ValveCommand> expected{{"main", kMainClosed, RefuelingState_t::REFUELING}};
    EXPECT_EQ(DestroyAndCollect(), expected) << "GS main left open100 or another valve moved on shutdown";
}

TEST_F(RefuelControllerCloseOnShutdownTest, DestructionInTankingCompleteClosesOnlyGsMain) {
    StartUntilRefuelling();
    controller->OnTankPressureReceived(2000);  // target reached, below max_safe_pressure
    // handleTankingComplete closes GS main on entry (second close: the first one ended the pressure test).
    ASSERT_TRUE(log.WaitFor("main", kMainClosed, 2));
    ASSERT_EQ(controller->GetState(), RefuelingState_t::TANKING_COMPLETE);

    const std::vector<ValveCommand> expected{{"main", kMainClosed, RefuelingState_t::TANKING_COMPLETE}};
    EXPECT_EQ(DestroyAndCollect(), expected) << "shutdown in TANKING_COMPLETE must not dump or vent";
}

TEST_F(RefuelControllerCloseOnShutdownTest, DestructionInIdleSendsNoValveCommand) {
    ASSERT_EQ(controller->GetState(), RefuelingState_t::IDLE);

    EXPECT_TRUE(DestroyAndCollect().empty());
}

}  // namespace srp::apps
