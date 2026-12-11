/**
 * @file gpio_get_value_test.cpp
 * @brief GpioDriver::getValue signals a failed read separately from the pin value (audit S-A6-02).
 *
 * @copyright Copyright (c) 2025
 */
#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "core/file/mock_file.hpp"
#include "core/gpio/gpio_driver.hpp"

namespace {
using ::testing::Return;
constexpr auto kValuePath = "/sys/class/gpio/gpio5/value";
}  // namespace

// S-A6-02: open() failure used to be returned as the pin value 2 (ErrorCode::kError).
TEST(GpioGetValue, OpenFailureIsNullopt) {
  auto file = std::make_unique<MockFileHandler>();
  EXPECT_CALL(*file, open(kValuePath, srp::core::FileMode::READ)).WillOnce(Return(false));
  srp::core::gpio::GpioDriver drv(std::move(file));
  EXPECT_FALSE(drv.getValue(5).has_value());
}

// S-A6-02: read() failure likewise; the file is closed on that path too.
TEST(GpioGetValue, ReadFailureIsNulloptAndClosesFile) {
  auto file = std::make_unique<MockFileHandler>();
  EXPECT_CALL(*file, open(kValuePath, srp::core::FileMode::READ)).WillOnce(Return(true));
  EXPECT_CALL(*file, read()).WillOnce(Return(std::nullopt));
  EXPECT_CALL(*file, close()).Times(1);
  srp::core::gpio::GpioDriver drv(std::move(file));
  EXPECT_FALSE(drv.getValue(5).has_value());
}

TEST(GpioGetValue, ReadsZeroAndOne) {
  for (const std::string raw : {"0\n", "1\n"}) {
    auto file = std::make_unique<MockFileHandler>();
    EXPECT_CALL(*file, open(kValuePath, srp::core::FileMode::READ)).WillOnce(Return(true));
    EXPECT_CALL(*file, read()).WillOnce(Return(std::optional<std::string>{raw}));
    EXPECT_CALL(*file, close()).Times(1);
    srp::core::gpio::GpioDriver drv(std::move(file));
    const auto v = drv.getValue(5);
    ASSERT_TRUE(v.has_value());
    EXPECT_EQ(v.value(), raw[0] - '0');
  }
}
