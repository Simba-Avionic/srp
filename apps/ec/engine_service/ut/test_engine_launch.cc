/**
 * @file test_engine_launch.cc
 * @brief EngineApp: ARM -> LAUNCH needs a CONNECTED primer, the launch sequence depends on the StartPrime result
 *
 * @copyright Copyright (c) 2026
 */
// Audit S-A4-02: OnLaunch (engine_reactions_R8.cpp / engine_reactions_Rurku.cpp) ignored the StartPrime result, so
// the PF vent (1 s) and oxidizer main (1.45 s) valves were opened and FLIGHT entered (8.45 s) without ignition.
// User decision: LAUNCH is rejected unless primeStatusEvent reports kCONNECTED; a failed StartPrime closes the valves
// and goes back to ARM (not ABORT).
// The private-access override below is needed because EngineApp only gets its handlers and state controller from
// Initialize() (config file, 5 s sleep, SOME/IP discovery); the test injects mocked handlers instead.
#include <gtest/gtest.h>
#include <atomic>
#include <chrono>  // NOLINT
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <thread>  // NOLINT
#include <vector>
// Pre-include everything engine_app.hpp pulls in, so that the access override below hits only EngineApp.
#include "ara/exec/adaptive_application.h"
#include "srp/apps/PrimerService/PrimerServiceHandler.h"
#include "srp/apps/ServoService/ServoServiceHandler.h"
#include "apps/ec/engine_service/service.hpp"
#include "core/rocket_machine_state/rocket_state.hpp"
#include "mw/gpio_server/controller/gpio_controller.hpp"
#include "srp/apps/MainService/MainServiceHandler.h"
#include "srp/apps/FileLoggerApp/FileLoggerAppHandler.h"
#include "srp/apps/SecServoService/SecServoServiceHandler.h"
#define protected public  // NOLINT
#define private public  // NOLINT
#include "apps/ec/engine_service/engine_app.hpp"
#undef private
#undef protected

namespace srp {
namespace apps {
namespace {

using RocketState_t = core::rocketState::RocketState_t;
using MethodResult = ara::core::Result<std::vector<uint8_t>>;

constexpr uint8_t kPrimerUnknown = 0;       // primer::PrimerState_t::kUNKNOWN
constexpr uint8_t kPrimerNotConnected = 1;  // kNOT_CONNECTED
constexpr uint8_t kPrimerConnected = 2;     // kCONNECTED
constexpr uint8_t kPrimerShortCircuit = 3;  // kSHORT_CIRCUIT

struct ValveCounters {
  std::atomic<int> servo_calls{0};
  std::atomic<int> pfs_vent_open{0};
  std::atomic<int> oxidizer_main_open{0};
  std::atomic<int> oxidizer_main_close{0};
  std::atomic<int> prime_calls{0};
  std::atomic<int> abort_calls{0};
};

// Moves the shared state machine to ARM from any state reachable in this test binary.
void GoToArm(const std::shared_ptr<core::rocketState::RocketStateController>& ctr) {
  switch (ctr->GetState()) {
    case RocketState_t::INIT:
      ASSERT_TRUE(ctr->SetState(RocketState_t::DISARM));
      [[fallthrough]];
    case RocketState_t::DISARM:
    case RocketState_t::FLIGHT:
      ASSERT_TRUE(ctr->SetState(RocketState_t::ARM));
      break;
    default:
      break;
  }
  ASSERT_EQ(ctr->GetState(), RocketState_t::ARM);
}

// The app is intentionally leaked: the detached launch thread keeps `this`, and ~GPIOController dereferences a null
// thread when the app was never initialized.
EngineApp* MakeApp(ValveCounters* counters, uint8_t primer_status, std::function<MethodResult()> prime_result) {
  auto* app = new EngineApp();
  app->state_ctr = core::rocketState::RocketStateController::GetInstance();
  app->primer_status_ = primer_status;
  app->primer_handler_ =
      std::make_shared<PrimerServiceHandler>(ara::core::InstanceSpecifier{"/test/PrimerService"});
  app->servo_handler_ = std::make_shared<ServoServiceHandler>(ara::core::InstanceSpecifier{"/test/ServoService"});
  app->primer_handler_->StartPrime._SetCallCallback(
      [counters, prime_result](const uint16_t&, const std::vector<uint8_t>&) -> MethodResult {
        ++counters->prime_calls;
        return prime_result();
      });
  auto servo = [counters](std::atomic<int>* open, std::atomic<int>* close) {
    return [counters, open, close](const uint16_t&, const std::vector<uint8_t>& data) -> MethodResult {
      ++counters->servo_calls;
      if (!data.empty() && data[0] == 1 && open != nullptr) {
        ++*open;
      }
      if (!data.empty() && data[0] == 0 && close != nullptr) {
        ++*close;
      }
      return std::vector<uint8_t>{1};
    };
  };
  app->servo_handler_->SetPressureFeedVentValve._SetCallCallback(servo(&counters->pfs_vent_open, nullptr));
  app->servo_handler_->SetOxidizerMainValve._SetCallCallback(
      servo(&counters->oxidizer_main_open, &counters->oxidizer_main_close));
  app->servo_handler_->SetPressureFeedMainValve._SetCallCallback(servo(nullptr, nullptr));
  // wire the app to the shared state machine the way Initialize() does (only the parts used here)
  app->state_ctr->RegisterRequirementsCallback([app](RocketState_t state) { return app->StateRequirementsMet(state); });
  app->state_ctr->RegisterCallback(RocketState_t::LAUNCH, [app]() { app->OnLaunch(); });
  app->state_ctr->RegisterCallback(RocketState_t::ABORT, [counters]() { ++counters->abort_calls; });
  app->state_ctr->RegisterCallback(RocketState_t::ARM, []() {});
  return app;
}

constexpr auto kAfterValvesOpen = std::chrono::milliseconds(2500);  // PF vent at 1 s, oxidizer main at 1.45 s

class LaunchRejectedTest : public ::testing::TestWithParam<uint8_t> {};

// (a) ARM -> LAUNCH is rejected while the primer is not CONNECTED: the state stays ARM, nothing is commanded.
TEST_P(LaunchRejectedTest, PrimerNotConnectedKeepsArm) {
  auto ctr = core::rocketState::RocketStateController::GetInstance();
  ValveCounters counters;
  MakeApp(&counters, GetParam(), [] { return MethodResult{std::vector<uint8_t>{1}}; });
  GoToArm(ctr);
  EXPECT_FALSE(ctr->SetState(RocketState_t::LAUNCH));
  EXPECT_EQ(ctr->GetState(), RocketState_t::ARM);
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  EXPECT_EQ(counters.prime_calls.load(), 0) << "StartPrime called although LAUNCH was rejected";
  EXPECT_EQ(counters.servo_calls.load(), 0) << "valves commanded although LAUNCH was rejected";
  EXPECT_EQ(counters.abort_calls.load(), 0);
}

INSTANTIATE_TEST_SUITE_P(PrimerStates, LaunchRejectedTest,
                         ::testing::Values(kPrimerUnknown, kPrimerNotConnected, kPrimerShortCircuit));

// (c) StartPrime fails in LAUNCH: the valves are closed and the state goes back to ARM, not ABORT.
void ExpectBackToArm(const ValveCounters& counters) {
  auto ctr = core::rocketState::RocketStateController::GetInstance();
  EXPECT_EQ(counters.prime_calls.load(), 1);
  EXPECT_EQ(counters.pfs_vent_open.load(), 0) << "PF vent valve opened although the primer did not fire";
  EXPECT_EQ(counters.oxidizer_main_open.load(), 0) << "oxidizer main valve opened although the primer did not fire";
  EXPECT_EQ(counters.oxidizer_main_close.load(), 1) << "valves not closed after the failed StartPrime";
  EXPECT_EQ(ctr->GetState(), RocketState_t::ARM) << "state not reverted to ARM after the failed StartPrime";
  EXPECT_EQ(counters.abort_calls.load(), 0) << "a failed StartPrime must not ABORT";
}

TEST(EngineLaunchTest, PrimerNotFiredClosesValvesAndRevertsToArm) {
  auto ctr = core::rocketState::RocketStateController::GetInstance();
  ValveCounters counters;
  MakeApp(&counters, kPrimerConnected, [] { return MethodResult{std::vector<uint8_t>{0}}; });  // StartPrime false
  GoToArm(ctr);
  ASSERT_TRUE(ctr->SetState(RocketState_t::LAUNCH));
  std::this_thread::sleep_for(kAfterValvesOpen);
  ExpectBackToArm(counters);
}

TEST(EngineLaunchTest, PrimerTransportErrorClosesValvesAndRevertsToArm) {
  auto ctr = core::rocketState::RocketStateController::GetInstance();
  ValveCounters counters;
  MakeApp(&counters, kPrimerConnected, [] {
    return MethodResult{ara::com::MakeErrorCode(ara::com::ComErrc::kCommunicationLinkError, "PrimerService down")};
  });
  GoToArm(ctr);
  ASSERT_TRUE(ctr->SetState(RocketState_t::LAUNCH));
  std::this_thread::sleep_for(kAfterValvesOpen);
  ExpectBackToArm(counters);
}

// (d) the revert path does not open LAUNCH -> ARM for anybody else
TEST(EngineLaunchTest, SetModeArmFromLaunchStillRejected) {
  auto ctr = core::rocketState::RocketStateController::GetInstance();
  static ValveCounters counters;  // outlives the test: the launch thread runs until FLIGHT
  MakeApp(&counters, kPrimerConnected, [] { return MethodResult{std::vector<uint8_t>{1}}; });
  GoToArm(ctr);
  ASSERT_TRUE(ctr->SetState(RocketState_t::LAUNCH));
  EXPECT_FALSE(ctr->SetState(RocketState_t::ARM));
  EXPECT_EQ(ctr->GetState(), RocketState_t::LAUNCH);
  // let the sequence finish so the next test starts from FLIGHT
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
  while (ctr->GetState() != RocketState_t::FLIGHT && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  EXPECT_EQ(ctr->GetState(), RocketState_t::FLIGHT);
}

// (b) ARM -> LAUNCH is accepted with a CONNECTED primer and a fired primer runs the full sequence.
TEST(EngineLaunchTest, PrimerConnectedAndFiredOpensValvesAndEntersFlight) {
  auto ctr = core::rocketState::RocketStateController::GetInstance();
  static ValveCounters counters;  // outlives the test: the launch thread runs until FLIGHT
  MakeApp(&counters, kPrimerConnected, [] { return MethodResult{std::vector<uint8_t>{1}}; });
  GoToArm(ctr);
  ASSERT_TRUE(ctr->SetState(RocketState_t::LAUNCH));
  std::this_thread::sleep_for(kAfterValvesOpen);
  EXPECT_EQ(counters.prime_calls.load(), 1);
  EXPECT_EQ(counters.pfs_vent_open.load(), 1);
  EXPECT_EQ(counters.oxidizer_main_open.load(), 1);
  EXPECT_EQ(counters.oxidizer_main_close.load(), 0);
  // the sequence ends with LAUNCH -> FLIGHT after ~8.45 s
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
  while (ctr->GetState() != RocketState_t::FLIGHT && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  EXPECT_EQ(ctr->GetState(), RocketState_t::FLIGHT);
  EXPECT_EQ(counters.abort_calls.load(), 0);
}

}  // namespace
}  // namespace apps
}  // namespace srp
