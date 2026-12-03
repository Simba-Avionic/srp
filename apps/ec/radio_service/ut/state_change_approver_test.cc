/**
 * @file state_change_approver_test.cc
 * @brief (S-A1-03) a state change needs 4 consecutive requests for the same state
 *
 * @copyright Copyright (c) 2026
 *
 */
#include <gtest/gtest.h>

#include "apps/ec/radio_service/state_change_approver.h"

namespace srp {
namespace apps {
namespace radio {

using core::rocketState::RocketState_t;

TEST(StateChangeApproverTest, ApprovesOnFourthConsecutiveRequest) {
  StateChangeApprover approver;
  EXPECT_FALSE(approver.Approve(RocketState_t::ARM));
  EXPECT_FALSE(approver.Approve(RocketState_t::ARM));
  EXPECT_FALSE(approver.Approve(RocketState_t::ARM));
  EXPECT_TRUE(approver.Approve(RocketState_t::ARM));
}

TEST(StateChangeApproverTest, DifferentStateRestartsCounting) {
  StateChangeApprover approver;
  EXPECT_FALSE(approver.Approve(RocketState_t::ARM));
  EXPECT_FALSE(approver.Approve(RocketState_t::ARM));
  EXPECT_FALSE(approver.Approve(RocketState_t::ARM));
  EXPECT_FALSE(approver.Approve(RocketState_t::LAUNCH));  // restarts at 1
  EXPECT_FALSE(approver.Approve(RocketState_t::LAUNCH));
  EXPECT_FALSE(approver.Approve(RocketState_t::LAUNCH));
  EXPECT_TRUE(approver.Approve(RocketState_t::LAUNCH));
}

TEST(StateChangeApproverTest, SingleRequestAfterApprovalIsNotApproved) {
  StateChangeApprover approver;
  for (int i = 0; i < 3; ++i) {
    EXPECT_FALSE(approver.Approve(RocketState_t::ARM));
  }
  ASSERT_TRUE(approver.Approve(RocketState_t::ARM));
  // e.g. the state was left by another path and the GS still sends ARM
  EXPECT_FALSE(approver.Approve(RocketState_t::ARM));
  EXPECT_FALSE(approver.Approve(RocketState_t::ARM));
  EXPECT_FALSE(approver.Approve(RocketState_t::ARM));
  EXPECT_TRUE(approver.Approve(RocketState_t::ARM));
}

TEST(StateChangeApproverTest, ResetInterruptsTheSeries) {
  StateChangeApprover approver;
  EXPECT_FALSE(approver.Approve(RocketState_t::ARM));
  EXPECT_FALSE(approver.Approve(RocketState_t::ARM));
  EXPECT_FALSE(approver.Approve(RocketState_t::ARM));
  approver.Reset();  // heartbeat without a state request
  EXPECT_FALSE(approver.Approve(RocketState_t::ARM));
  EXPECT_FALSE(approver.Approve(RocketState_t::ARM));
  EXPECT_FALSE(approver.Approve(RocketState_t::ARM));
  EXPECT_TRUE(approver.Approve(RocketState_t::ARM));
}

TEST(StateChangeApproverTest, CounterSaturatesWithoutWrapping) {
  StateChangeApprover approver;
  int approvals = 0;
  for (int i = 0; i < 300; ++i) {
    if (approver.Approve(RocketState_t::LAUNCH)) {
      ++approvals;
      // after every approval a full new series is required
      EXPECT_EQ(0, (i + 1) % StateChangeApprover::kRequiredRequests);
    }
  }
  EXPECT_EQ(300 / StateChangeApprover::kRequiredRequests, approvals);
}

}  // namespace radio
}  // namespace apps
}  // namespace srp
