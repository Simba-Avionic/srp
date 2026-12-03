/**
 * @file fuel_app_shutdown_test.cc
 * @brief FuelApp shutdown must destroy the refuelling controllers (which close the GS main valve
 *        via gsValveCmdEvent) before it stops offering the service (audit 2026-12, S-A3-02).
 *
 * @copyright Copyright (c) 2026
 *
 */

#include <gtest/gtest.h>

// Standard headers first: the access override below must only reach the FuelApp headers.
#include <atomic>
#include <chrono>  // NOLINT
#include <condition_variable>  // NOLINT
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <mutex>  // NOLINT
#include <optional>
#include <stop_token>  // NOLINT
#include <string>
#include <thread>  // NOLINT
#include <unordered_map>
#include <utility>
#include <vector>

#include "ara/com/someip/bindings/i_bindings.h"

#define private public
#define protected public
#include "apps/ec/fuel_service/fuel_app.hpp"
#undef protected
#undef private

namespace srp::apps {
namespace {

constexpr uint16_t kGsValveCmdEventId = 0x8002;
constexpr uint8_t kOxidizerTankId = 0;
// gsValveCmdEvent payload: (valve_id << 4) | position; oxidizer GS main = valve 1.
constexpr uint8_t kOxGsMainClosed = 0x10;
constexpr uint8_t kOxGsMainOpen100 = 0x11;
constexpr auto kWatchdog = std::chrono::seconds(5);

// Thread-safe, ordered record of everything both service bindings saw.
class EventLog {
 public:
    void Add(const std::string& e) {
        {
            std::lock_guard<std::mutex> lock(mtx_);
            events_.push_back(e);
        }
        cv_.notify_all();
    }

    std::vector<std::string> Events() {
        std::lock_guard<std::mutex> lock(mtx_);
        return events_;
    }

    // Watchdog wait (not a timing assumption).
    bool WaitFor(const std::string& e) {
        std::unique_lock<std::mutex> lock(mtx_);
        return cv_.wait_for(lock, kWatchdog, [&] {
            for (const auto& x : events_) {
                if (x == e) return true;
            }
            return false;
        });
    }

 private:
    std::mutex mtx_;
    std::condition_variable cv_;
    std::vector<std::string> events_;
};

std::string GsValveCmd(const std::string& binding, uint8_t payload) {
    char buf[8];
    std::snprintf(buf, sizeof(buf), "0x%02x", payload);
    return binding + ":gsValveCmd=" + buf;
}

// Stand-in for the SOME/IP/IPC bindings of one service instance: records event
// notifications and StopOffer() in the shared log.
class RecordingBindings : public ara::com::someip::bindings::IBindings {
 public:
    RecordingBindings(EventLog* log, std::string name) : log_{log}, name_{std::move(name)} {}

    void Start(std::stop_token) override {}
    void Stop() override { log_->Add(name_ + ":StopOffer"); }
    ara::core::Result<std::vector<uint8_t>> HandleMethod(const uint16_t&,
                                                        const std::vector<uint8_t>&) override {
        return std::vector<uint8_t>{};
    }
    void HandleEvent(const uint16_t& event_id, const std::vector<uint8_t>& payload) override {
        if (event_id == kGsValveCmdEventId && payload.size() == 1) {
            log_->Add(GsValveCmd(name_, payload[0]));
        }
    }
    void SubscribeToEvent(const uint16_t&) override {}
    void SetSkeletonCallback(MethodReqWithResponse) override {}
    void SetProxyCallback(EventNotification, SubscribeNewStatus) override {}
    void SetServiceData(const uint16_t&, const ara::core::model::ModelSomeIp&) override {}

 private:
    EventLog* log_;
    std::string name_;
};

class FuelAppShutdownTest : public ::testing::Test {
 protected:
    EventLog log;
    FuelApp app;
    std::shared_ptr<RefuelController> controller = std::make_shared<RefuelController>();

    void SetUp() override {
        auto no_start = [](uint8_t, uint16_t) { return false; };
        auto no_abort = [](uint8_t) { return false; };
        app.service_ipc_ = std::make_unique<MyFuelServiceSkeleton>(
            ara::core::InstanceSpecifier("srp/apps/FuelService/FuelService_ipc"), no_start, no_abort);
        app.service_udp_ = std::make_unique<MyFuelServiceSkeleton>(
            ara::core::InstanceSpecifier("srp/apps/FuelService/FuelService_udp"), no_start, no_abort);
        app.service_ipc_->bindings_ = std::make_shared<RecordingBindings>(&log, "ipc");
        app.service_udp_->bindings_ = std::make_shared<RecordingBindings>(&log, "udp");

        TankConfig cfg{};
        cfg.tank_name = "UT_OX";
        cfg.min_gs_pressure = 4000;
        cfg.max_gs_pressure = 6000;
        cfg.test_pressure = 400;
        cfg.test_max_drop_percent = 10;
        cfg.max_safe_pressure = 6500;
        cfg.max_tanking_time_s = 60;
        cfg.tank_id = kOxidizerTankId;
        cfg.refueling_type = RefuelingType_t::PRESSURE;
        app.configs_[kOxidizerTankId] = cfg;
        app.controllers_[kOxidizerTankId] = controller;
        app.BindControllerValves(kOxidizerTankId, controller);

        controller->timeouts.pressure_test_time_s = 0;
        controller->timeouts.pressure_stabilization_time_ms = 3;
        controller->timeouts.flow_check_interval_ms = 5;
        controller->timeouts.valve_delay_ms = 1;
    }

    // Runs FuelApp::Run with a stop already requested (only the shutdown path executes) and
    // returns what the bindings saw during it.
    std::vector<std::string> RunShutdownAndCollect() {
        const size_t before = log.Events().size();
        controller.reset();  // FuelApp holds the only owner, as in production
        std::stop_source stop;
        stop.request_stop();
        EXPECT_EQ(app.Run(stop.get_token()), 0);
        const auto all = log.Events();
        return {all.begin() + static_cast<std::ptrdiff_t>(before), all.end()};
    }
};

}  // namespace

TEST_F(FuelAppShutdownTest, GsMainCloseIsSentBeforeStopOfferWhenStoppedMidRefuelling) {
    controller->OnGSPressureReceived(5000);
    controller->OnTankPressureReceived(500);  // passes the pressure test, target 1000 not reached
    controller->StartRefueling(RefuelingType_t::PRESSURE, 1000);
    ASSERT_TRUE(log.WaitFor(GsValveCmd("ipc", kOxGsMainOpen100)));
    ASSERT_EQ(controller->GetState(), RefuelingState_t::REFUELING);

    const std::vector<std::string> expected{
        GsValveCmd("ipc", kOxGsMainClosed), GsValveCmd("udp", kOxGsMainClosed),
        "ipc:StopOffer", "udp:StopOffer"};
    EXPECT_EQ(RunShutdownAndCollect(), expected)
        << "GS main close must reach the service before StopOffer()";
}

TEST_F(FuelAppShutdownTest, ShutdownInIdleOnlyStopsOffering) {
    ASSERT_EQ(controller->GetState(), RefuelingState_t::IDLE);

    const std::vector<std::string> expected{"ipc:StopOffer", "udp:StopOffer"};
    EXPECT_EQ(RunShutdownAndCollect(), expected);
    EXPECT_TRUE(app.controllers_.empty());
}

}  // namespace srp::apps
