/**
 * @file int16_saturate_test.cc
 * @brief SaturateToInt16 never wraps around and flags out-of-range input (S-A2-04)
 *
 * @copyright Copyright (c) 2026
 *
 */
#include <gtest/gtest.h>

#include <cstdint>
#include <limits>

#include "apps/ec/env_service/int16_saturate.hpp"

namespace srp {
namespace envService {
namespace {

constexpr int16_t kMax = std::numeric_limits<int16_t>::max();
constexpr int16_t kMin = std::numeric_limits<int16_t>::min();

TEST(SaturateToInt16, InRangeValuesAreTruncatedAndNotFlagged) {
  bool sat = true;
  EXPECT_EQ(SaturateToInt16(0.0F, &sat), 0);
  EXPECT_FALSE(sat);
  EXPECT_EQ(SaturateToInt16(215.7F, &sat), 215);
  EXPECT_FALSE(sat);
  EXPECT_EQ(SaturateToInt16(-12.9F, &sat), -12);
  EXPECT_FALSE(sat);
  EXPECT_EQ(SaturateToInt16(32767.0F, &sat), kMax);
  EXPECT_FALSE(sat);
  EXPECT_EQ(SaturateToInt16(-32768.0F, &sat), kMin);
  EXPECT_FALSE(sat);
}

TEST(SaturateToInt16, TooLargeSaturatesToMax) {
  bool sat = false;
  EXPECT_EQ(SaturateToInt16(32768.0F, &sat), kMax);
  EXPECT_TRUE(sat);
  sat = false;
  EXPECT_EQ(SaturateToInt16(40100.0F, &sat), kMax);
  EXPECT_TRUE(sat);
  sat = false;
  EXPECT_EQ(SaturateToInt16(std::numeric_limits<float>::infinity(), &sat), kMax);
  EXPECT_TRUE(sat);
}

TEST(SaturateToInt16, TooSmallSaturatesToMin) {
  bool sat = false;
  EXPECT_EQ(SaturateToInt16(-32769.0F, &sat), kMin);
  EXPECT_TRUE(sat);
  sat = false;
  EXPECT_EQ(SaturateToInt16(-76568.0F, &sat), kMin);
  EXPECT_TRUE(sat);
  sat = false;
  EXPECT_EQ(SaturateToInt16(-std::numeric_limits<float>::infinity(), &sat), kMin);
  EXPECT_TRUE(sat);
}

TEST(SaturateToInt16, NanGivesMinAndIsFlagged) {
  bool sat = false;
  EXPECT_EQ(SaturateToInt16(std::numeric_limits<float>::quiet_NaN(), &sat), kMin);
  EXPECT_TRUE(sat);
}

}  // namespace
}  // namespace envService
}  // namespace srp
