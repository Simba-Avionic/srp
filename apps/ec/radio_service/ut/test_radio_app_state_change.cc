/**
 * @file test_radio_app_state_change.cc
 * @brief (S-A1-03) "4 messages to change state" counter restarts after every approval
 *
 * @copyright Copyright (c) 2026
 *
 */
#include <gtest/gtest.h>

#include <cstring>
#include <new>

// Test-only access to the private IsStateChangeApproved()/req_rocket_state.
#define private public
#include "apps/ec/radio_service/radio_app.h"
#undef private

namespace srp {
namespace apps {

namespace {
// RadioApp's constructor builds SomeIPController, whose service handlers start async
// SubscribeEvent tasks that segfault without a deployed ara model. IsStateChangeApproved()
// touches only req_rocket_state, so the object is used as zeroed raw storage (constructor
// and destructor deliberately skipped).
RadioApp& ZeroedApp() {
  alignas(RadioApp) static unsigned char storage[sizeof(RadioApp)];
  std::memset(storage, 0, sizeof(storage));
  return *reinterpret_cast<RadioApp*>(storage);
}
}  // namespace

TEST(RadioAppStateChange, FourthConsecutiveMessageApprovesChange) {
  RadioApp& app = ZeroedApp();
  EXPECT_FALSE(app.IsStateChangeApproved(RocketState_t::ARM));
  EXPECT_FALSE(app.IsStateChangeApproved(RocketState_t::ARM));
  EXPECT_FALSE(app.IsStateChangeApproved(RocketState_t::ARM));
  EXPECT_TRUE(app.IsStateChangeApproved(RocketState_t::ARM));
}

TEST(RadioAppStateChange, DifferentStateRestartsCounting) {
  RadioApp& app = ZeroedApp();
  EXPECT_FALSE(app.IsStateChangeApproved(RocketState_t::ARM));
  EXPECT_FALSE(app.IsStateChangeApproved(RocketState_t::ARM));
  EXPECT_FALSE(app.IsStateChangeApproved(RocketState_t::DISARM));
  EXPECT_FALSE(app.IsStateChangeApproved(RocketState_t::ARM));
  EXPECT_FALSE(app.IsStateChangeApproved(RocketState_t::ARM));
  EXPECT_FALSE(app.IsStateChangeApproved(RocketState_t::ARM));
  EXPECT_TRUE(app.IsStateChangeApproved(RocketState_t::ARM));
}

// S-A1-03: IsStateChangeApproved() used to zero the counter only when a *different* state
// was requested; after returning true the pair stayed {ARM, >=4}. If the state then left ARM
// through another path (GSHeartbeatGuard CONNECTION_LOST/ABORT), a single ARM heartbeat was
// approved at once, violating the rule that 4 consecutive matching messages are required
// for every change.
TEST(RadioAppStateChange, SingleMessageAfterApprovedChangeDoesNotChangeStateAgain) {
  RadioApp& app = ZeroedApp();
  EXPECT_FALSE(app.IsStateChangeApproved(RocketState_t::ARM));
  EXPECT_FALSE(app.IsStateChangeApproved(RocketState_t::ARM));
  EXPECT_FALSE(app.IsStateChangeApproved(RocketState_t::ARM));
  EXPECT_TRUE(app.IsStateChangeApproved(RocketState_t::ARM));  // 4th -> approved

  // State left ARM through another path; GS sends ONE new ARM heartbeat.
  EXPECT_FALSE(app.IsStateChangeApproved(RocketState_t::ARM))
      << "a single heartbeat re-approved the change (counter not reset)";
}

TEST(RadioAppStateChange, EveryApprovalNeedsFourFreshMessages) {
  RadioApp& app = ZeroedApp();
  for (int round = 0; round < 3; ++round) {
    EXPECT_FALSE(app.IsStateChangeApproved(RocketState_t::ARM));
    EXPECT_FALSE(app.IsStateChangeApproved(RocketState_t::ARM));
    EXPECT_FALSE(app.IsStateChangeApproved(RocketState_t::ARM));
    EXPECT_TRUE(app.IsStateChangeApproved(RocketState_t::ARM));
  }
}

}  // namespace apps
}  // namespace srp
