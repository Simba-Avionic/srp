/**
 * @file test_engine_disarm.cc
 * @brief EngineApp::OnDisarm: behaviour with and without a discovered ServoService handler
 *
 * @copyright Copyright (c) 2026
 */
// Audit S-A4-01: Initialize() registers the DISARM callback and starts the offer before servo_handler_ is discovered,
// and INIT->DISARM is allowed, so an external SetMode(DISARM) in that window used to dereference a null
// servo_handler_ in OnDisarm (engine_reactions_R8.cpp / engine_reactions_Rurku.cpp).
#include <gtest/gtest.h>
#include <atomic>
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

// EngineApp instances are intentionally leaked: ~GPIOController -> StreamIpcSocket::StopRXThread() dereferences a
// null thread when the app was never initialized.

TEST(EngineDisarmTest, OnDisarmWithoutServoHandlerDoesNotCrash) {
  auto* app = new EngineApp();
  ASSERT_EQ(app->servo_handler_, nullptr);
  EXPECT_EXIT({ app->OnDisarm(); std::exit(0); }, ::testing::ExitedWithCode(0), "")
      << "OnDisarm dereferenced a null servo_handler_ (S-A4-01)";
}

TEST(EngineDisarmTest, OnDisarmClosesVentAndDumpValves) {
  auto* app = new EngineApp();
  app->servo_handler_ = std::make_shared<ServoServiceHandler>(ara::core::InstanceSpecifier{"/test/ServoService"});
  std::atomic<int> vent_close{0};
  std::atomic<int> dump_close{0};
  auto count_close = [](std::atomic<int>* counter) {
    return [counter](const uint16_t&, const std::vector<uint8_t>& data) -> ara::core::Result<std::vector<uint8_t>> {
      if (!data.empty() && data[0] == 0) {
        ++*counter;
      }
      return std::vector<uint8_t>{1};
    };
  };
  app->servo_handler_->SetOxidizerVentValve._SetCallCallback(count_close(&vent_close));
  app->servo_handler_->SetOxidizerDumpValve._SetCallCallback(count_close(&dump_close));

  app->OnDisarm();

  EXPECT_EQ(vent_close.load(), 1);
  EXPECT_EQ(dump_close.load(), 1);
}

}  // namespace
}  // namespace apps
}  // namespace srp
