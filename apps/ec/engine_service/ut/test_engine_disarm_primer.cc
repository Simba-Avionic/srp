/**
 * @file test_engine_disarm_primer.cc
 * @brief EngineApp::OnDisarm must clear the primer FIRED state (audit 2026-12, S-A3-10).
 *
 * @copyright Copyright (c) 2026
 */
// S-A3-10 (user decision): the primer latches FIRED after a shot; the rocket returning to DISARM clears it by
// calling PrimerService::ClearFired through the already discovered primer_handler_. A missing handler (the offer
// starts before the handlers are discovered) must only be logged.
// EngineApp internals are reached with an access override because the class has no test seam (proxies, GPIO and
// the rocket state singleton are created in its constructor).
#include <gtest/gtest.h>
#include <atomic>
#include <cstdlib>
#include <map>
#include <memory>
#include <mutex>  // NOLINT
#include <optional>
#include <string>
#include <thread>  // NOLINT
#include <vector>
// Pre-include everything engine_app.hpp pulls in, so that the access override below hits only EngineApp.
#include "ara/com/com_error_domain.h"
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

// EngineApp instances are intentionally leaked: ~GPIOController -> StreamIpcSocket::StopRXThread() dereferences a
// null thread when the app was never initialized.

void SetServoHandler(EngineApp* app) {
  app->servo_handler_ = std::make_shared<ServoServiceHandler>(ara::core::InstanceSpecifier{"/test/ServoService"});
  auto ok = [](const uint16_t&, const std::vector<uint8_t>&) -> ara::core::Result<std::vector<uint8_t>> {
    return std::vector<uint8_t>{1};
  };
  app->servo_handler_->SetOxidizerVentValve._SetCallCallback(ok);
  app->servo_handler_->SetOxidizerDumpValve._SetCallCallback(ok);
}

TEST(EngineDisarmPrimerTest, OnDisarmCallsClearFiredOnPrimerHandler) {
  auto* app = new EngineApp();
  SetServoHandler(app);
  app->primer_handler_ = std::make_shared<PrimerServiceHandler>(ara::core::InstanceSpecifier{"/test/PrimerService"});
  std::atomic<int> clear_fired{0};
  std::atomic<int> start_prime{0};
  app->primer_handler_->ClearFired._SetCallCallback(
      [&clear_fired](const uint16_t&, const std::vector<uint8_t>&) -> ara::core::Result<std::vector<uint8_t>> {
        ++clear_fired;
        return std::vector<uint8_t>{1};
      });
  app->primer_handler_->StartPrime._SetCallCallback(
      [&start_prime](const uint16_t&, const std::vector<uint8_t>&) -> ara::core::Result<std::vector<uint8_t>> {
        ++start_prime;
        return std::vector<uint8_t>{1};
      });

  app->OnDisarm();

  EXPECT_EQ(clear_fired.load(), 1) << "OnDisarm must clear the primer FIRED state";
  EXPECT_EQ(start_prime.load(), 0) << "DISARM must not fire the primer";
}

TEST(EngineDisarmPrimerTest, OnDisarmCommandsValvesBeforeClearFiredEvenWhenItFails) {
  // ClearFired is a synchronous IPC call that can block up to its timeout (fire mutex held during a shot): the
  // valve commands must not wait for it and must be sent even when it fails.
  auto* app = new EngineApp();
  app->servo_handler_ = std::make_shared<ServoServiceHandler>(ara::core::InstanceSpecifier{"/test/ServoService"});
  app->primer_handler_ = std::make_shared<PrimerServiceHandler>(ara::core::InstanceSpecifier{"/test/PrimerService"});
  std::mutex calls_mutex;
  std::vector<std::string> calls;
  auto record = [&calls_mutex, &calls](const std::string& name, ara::core::Result<std::vector<uint8_t>> res) {
    return [&calls_mutex, &calls, name, res](const uint16_t&,
                                             const std::vector<uint8_t>&) -> ara::core::Result<std::vector<uint8_t>> {
      std::lock_guard<std::mutex> lock(calls_mutex);
      calls.push_back(name);
      return res;
    };
  };
  app->servo_handler_->SetOxidizerVentValve._SetCallCallback(record("vent", std::vector<uint8_t>{1}));
  app->servo_handler_->SetOxidizerDumpValve._SetCallCallback(record("dump", std::vector<uint8_t>{1}));
  app->primer_handler_->ClearFired._SetCallCallback(
      record("clear_fired", ara::com::MakeErrorCode(ara::com::ComErrc::kPeerIsUnreachable, "timeout")));

  app->OnDisarm();

  std::lock_guard<std::mutex> lock(calls_mutex);
  EXPECT_EQ(calls, (std::vector<std::string>{"vent", "dump", "clear_fired"}))
      << "both valves must be commanded before (and regardless of) the ClearFired call";
}

TEST(EngineDisarmPrimerTest, OnDisarmWithoutPrimerHandlerDoesNotCrash) {
  auto* app = new EngineApp();
  SetServoHandler(app);
  ASSERT_EQ(app->primer_handler_, nullptr);
  EXPECT_EXIT({ app->OnDisarm(); std::exit(0); }, ::testing::ExitedWithCode(0), "")
      << "OnDisarm dereferenced a null primer_handler_";
}

}  // namespace
}  // namespace apps
}  // namespace srp
