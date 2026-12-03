/**
 * @copyright Copyright (c) 2026
 */
// Regression tests for the allowed state transitions (F-02: ABORT is rejected from LAUNCH and FLIGHT,
// LAUNCH -> FLIGHT only, FLIGHT -> ARM allowed for static tests).
#include <gtest/gtest.h>
#include "core/rocket_machine_state/rocket_state.hpp"

using namespace srp::core::rocketState;  // NOLINT

namespace {
RocketStateController* MakeController(RocketStateController* c, int* abort_calls) {
  c->RegisterRequirementsCallback([](RocketState_t) { return true; });
  c->RegisterOnStateChangeCallback([](RocketState_t) {});
  c->RegisterCallback(RocketState_t::ABORT, [abort_calls] { ++*abort_calls; });
  return c;
}
}  // namespace

TEST(RocketStateTransitions, AbortRejectedInLaunch) {
  RocketStateController c;
  int aborts = 0;
  MakeController(&c, &aborts);
  ASSERT_TRUE(c.SetState(RocketState_t::DISARM));
  ASSERT_TRUE(c.SetState(RocketState_t::ARM));
  ASSERT_TRUE(c.SetState(RocketState_t::LAUNCH));
  EXPECT_FALSE(c.SetState(RocketState_t::ABORT));
  EXPECT_EQ(c.GetState(), RocketState_t::LAUNCH);
  EXPECT_EQ(aborts, 0) << "OnAbort callback must not run for a rejected transition";
}

TEST(RocketStateTransitions, AbortRejectedInFlight) {
  RocketStateController c;
  int aborts = 0;
  MakeController(&c, &aborts);
  ASSERT_TRUE(c.SetState(RocketState_t::DISARM));
  ASSERT_TRUE(c.SetState(RocketState_t::ARM));
  ASSERT_TRUE(c.SetState(RocketState_t::LAUNCH));
  ASSERT_TRUE(c.SetState(RocketState_t::FLIGHT));
  EXPECT_FALSE(c.SetState(RocketState_t::ABORT));
  EXPECT_EQ(c.GetState(), RocketState_t::FLIGHT);
  EXPECT_EQ(aborts, 0);
  EXPECT_TRUE(c.SetState(RocketState_t::APOGEE));
}

TEST(RocketStateTransitions, AbortStillAllowedBeforeLaunch) {
  RocketStateController c;
  int aborts = 0;
  MakeController(&c, &aborts);
  ASSERT_TRUE(c.SetState(RocketState_t::DISARM));
  ASSERT_TRUE(c.SetState(RocketState_t::ARM));
  EXPECT_TRUE(c.SetState(RocketState_t::ABORT));
  EXPECT_EQ(aborts, 1);
  EXPECT_TRUE(c.SetState(RocketState_t::DISARM));
}

TEST(RocketStateTransitions, LaunchAllowsOnlyFlight) {
  RocketStateController c;
  int aborts = 0;
  MakeController(&c, &aborts);
  ASSERT_TRUE(c.SetState(RocketState_t::DISARM));
  ASSERT_TRUE(c.SetState(RocketState_t::ARM));
  ASSERT_TRUE(c.SetState(RocketState_t::LAUNCH));
  EXPECT_FALSE(c.SetState(RocketState_t::ARM));
  EXPECT_FALSE(c.SetState(RocketState_t::DISARM));
  EXPECT_EQ(c.GetState(), RocketState_t::LAUNCH);
  EXPECT_TRUE(c.SetState(RocketState_t::FLIGHT));
}

TEST(RocketStateTransitions, FlightToArmAllowedForStaticTests) {
  RocketStateController c;
  int aborts = 0;
  MakeController(&c, &aborts);
  ASSERT_TRUE(c.SetState(RocketState_t::DISARM));
  ASSERT_TRUE(c.SetState(RocketState_t::ARM));
  ASSERT_TRUE(c.SetState(RocketState_t::LAUNCH));
  ASSERT_TRUE(c.SetState(RocketState_t::FLIGHT));
  EXPECT_TRUE(c.SetState(RocketState_t::ARM));
}

// S-A4-02 (user decision): after a failed ignition EngineApp leaves LAUNCH for ARM through RevertLaunchToArm();
// SetState(ARM) from LAUNCH stays rejected and no other state can use the fallback.
TEST(RocketStateTransitions, RevertLaunchToArmAfterFailedIgnition) {
  RocketStateController c;
  int aborts = 0;
  int arms = 0;
  MakeController(&c, &aborts);
  c.RegisterCallback(RocketState_t::ARM, [&arms] { ++arms; });
  ASSERT_TRUE(c.SetState(RocketState_t::DISARM));
  ASSERT_TRUE(c.SetState(RocketState_t::ARM));
  ASSERT_TRUE(c.SetState(RocketState_t::LAUNCH));
  ASSERT_EQ(arms, 1);
  EXPECT_TRUE(c.RevertLaunchToArm());
  EXPECT_EQ(c.GetState(), RocketState_t::ARM);
  EXPECT_EQ(arms, 2);
  EXPECT_EQ(aborts, 0);
  // the normal sequence works again from ARM
  EXPECT_TRUE(c.SetState(RocketState_t::LAUNCH));
  EXPECT_FALSE(c.SetState(RocketState_t::ARM)) << "LAUNCH -> ARM must stay closed for SetState";
  EXPECT_EQ(c.GetState(), RocketState_t::LAUNCH);
}

TEST(RocketStateTransitions, RevertLaunchToArmOnlyFromLaunch) {
  RocketStateController c;
  int aborts = 0;
  MakeController(&c, &aborts);
  EXPECT_FALSE(c.RevertLaunchToArm());  // INIT
  ASSERT_TRUE(c.SetState(RocketState_t::DISARM));
  EXPECT_FALSE(c.RevertLaunchToArm());
  EXPECT_EQ(c.GetState(), RocketState_t::DISARM);
  ASSERT_TRUE(c.SetState(RocketState_t::ARM));
  EXPECT_FALSE(c.RevertLaunchToArm());  // already ARM
  ASSERT_TRUE(c.SetState(RocketState_t::ABORT));
  EXPECT_FALSE(c.RevertLaunchToArm());
  EXPECT_EQ(c.GetState(), RocketState_t::ABORT);
  ASSERT_TRUE(c.SetState(RocketState_t::DISARM));
  ASSERT_TRUE(c.SetState(RocketState_t::ARM));
  ASSERT_TRUE(c.SetState(RocketState_t::LAUNCH));
  ASSERT_TRUE(c.SetState(RocketState_t::FLIGHT));
  ASSERT_TRUE(c.SetState(RocketState_t::APOGEE));
  EXPECT_FALSE(c.RevertLaunchToArm());
  EXPECT_EQ(c.GetState(), RocketState_t::APOGEE);
}

TEST(RocketStateTransitions, RevertLaunchToArmHonoursRequirements) {
  RocketStateController c;
  int aborts = 0;
  MakeController(&c, &aborts);
  ASSERT_TRUE(c.SetState(RocketState_t::DISARM));
  ASSERT_TRUE(c.SetState(RocketState_t::ARM));
  ASSERT_TRUE(c.SetState(RocketState_t::LAUNCH));
  c.RegisterRequirementsCallback([](RocketState_t s) { return s != RocketState_t::ARM; });
  EXPECT_FALSE(c.RevertLaunchToArm());
  EXPECT_EQ(c.GetState(), RocketState_t::LAUNCH);
}
