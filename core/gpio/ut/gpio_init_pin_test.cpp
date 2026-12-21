/**
 * @file gpio_init_pin_test.cpp
 * @brief GpioDriver::initializePin for an already exported pin keeps the state of the pin (audit S-A6-04).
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
using ::testing::_;
using ::testing::AnyNumber;
using ::testing::InSequence;
using ::testing::Return;
using srp::core::FileMode;
using srp::core::gpio::direction_t;
constexpr auto kExport = "/sys/class/gpio/export";
constexpr auto kDirection = "/sys/class/gpio/gpio12/direction";
constexpr auto kValue = "/sys/class/gpio/gpio12/value";

std::unique_ptr<MockFileHandler> MakeFile() {
  auto file = std::make_unique<MockFileHandler>();
  EXPECT_CALL(*file, close()).Times(AnyNumber());
  return file;
}

// export fails with EBUSY: the pin is already exported
void ExpectExportBusy(MockFileHandler* file) {
  EXPECT_CALL(*file, open(kExport, FileMode::WRITE)).WillOnce(Return(true));
  EXPECT_CALL(*file, write("12", _)).WillOnce(Return(false));
}

void ExpectRead(MockFileHandler* file, const char* path, const char* text) {
  EXPECT_CALL(*file, open(path, FileMode::READ)).WillOnce(Return(true));
  EXPECT_CALL(*file, read()).WillOnce(Return(std::optional<std::string>{text}));
}
}  // namespace

// First configuration of a pin: export succeeds, the direction is written as before.
TEST(GpioInitPin, FirstConfigurationExportsAndSetsDirection) {
  auto file = MakeFile();
  EXPECT_CALL(*file, open(kExport, FileMode::WRITE)).WillOnce(Return(true));
  EXPECT_CALL(*file, write("12", _)).WillOnce(Return(true));
  EXPECT_CALL(*file, open(kDirection, FileMode::WRITE)).WillOnce(Return(true));
  EXPECT_CALL(*file, write("out", _)).WillOnce(Return(true));
  srp::core::gpio::GpioDriver drv(std::move(file));
  EXPECT_EQ(drv.initializePin(12, direction_t::OUT), srp::core::ErrorCode::kOk);
}

TEST(GpioInitPin, FirstConfigurationDirectionFailureIsAnError) {
  auto file = MakeFile();
  EXPECT_CALL(*file, open(kExport, FileMode::WRITE)).WillOnce(Return(true));
  EXPECT_CALL(*file, write("12", _)).WillOnce(Return(true));
  EXPECT_CALL(*file, open(kDirection, FileMode::WRITE)).WillOnce(Return(false));
  srp::core::gpio::GpioDriver drv(std::move(file));
  EXPECT_EQ(drv.initializePin(12, direction_t::OUT), srp::core::ErrorCode::kError);
}

// S-A6-04: an output that is already exported as an output (restart of the service) is not touched at all,
// so a level of 1 (armed valve, ...) survives; nothing is written to direction or value.
TEST(GpioInitPin, ExportedOutputIsLeftUntouched) {
  auto file = MakeFile();
  ExpectExportBusy(file.get());
  ExpectRead(file.get(), kDirection, "out\n");
  EXPECT_CALL(*file, open(kDirection, FileMode::WRITE)).Times(0);
  EXPECT_CALL(*file, open(kValue, FileMode::WRITE)).Times(0);
  srp::core::gpio::GpioDriver drv(std::move(file));
  EXPECT_EQ(drv.initializePin(12, direction_t::OUT), srp::core::ErrorCode::kOk);
}

// an exported input that becomes an output keeps the level that was read before ("high"/"low" set both)
TEST(GpioInitPin, ExportedInputBecomesOutputWithItsCurrentLevel) {
  for (const auto& [level, keyword] : {std::make_pair("1\n", "high"), std::make_pair("0\n", "low")}) {
    auto file = MakeFile();
    InSequence seq;
    ExpectExportBusy(file.get());
    ExpectRead(file.get(), kDirection, "in\n");
    ExpectRead(file.get(), kValue, level);
    EXPECT_CALL(*file, open(kDirection, FileMode::WRITE)).WillOnce(Return(true));
    EXPECT_CALL(*file, write(keyword, _)).WillOnce(Return(true));
    srp::core::gpio::GpioDriver drv(std::move(file));
    EXPECT_EQ(drv.initializePin(12, direction_t::OUT), srp::core::ErrorCode::kOk) << keyword;
  }
}

// the level to preserve can not be read: the pin is not changed (a plain "out" would drive it low)
TEST(GpioInitPin, UnknownLevelLeavesInputUntouched) {
  auto file = MakeFile();
  InSequence seq;
  ExpectExportBusy(file.get());
  ExpectRead(file.get(), kDirection, "in\n");
  EXPECT_CALL(*file, open(kValue, FileMode::READ)).WillOnce(Return(false));
  EXPECT_CALL(*file, open(kDirection, FileMode::WRITE)).Times(0);
  srp::core::gpio::GpioDriver drv(std::move(file));
  EXPECT_EQ(drv.initializePin(12, direction_t::OUT), srp::core::ErrorCode::kError);
}

// pin that does not exist at all: export fails and nothing can be read
TEST(GpioInitPin, MissingPinIsAnError) {
  auto file = MakeFile();
  ExpectExportBusy(file.get());
  EXPECT_CALL(*file, open(kDirection, FileMode::READ)).WillOnce(Return(false));
  EXPECT_CALL(*file, open(kValue, FileMode::READ)).WillOnce(Return(false));
  srp::core::gpio::GpioDriver drv(std::move(file));
  EXPECT_EQ(drv.initializePin(12, direction_t::OUT), srp::core::ErrorCode::kError);
}

TEST(GpioInitPin, ExportedInputStaysInput) {
  auto file = MakeFile();
  ExpectExportBusy(file.get());
  ExpectRead(file.get(), kDirection, "in\n");
  EXPECT_CALL(*file, open(kDirection, FileMode::WRITE)).Times(0);
  srp::core::gpio::GpioDriver drv(std::move(file));
  EXPECT_EQ(drv.initializePin(12, direction_t::IN), srp::core::ErrorCode::kOk);
}

TEST(GpioInitPin, ExportedOutputConfiguredAsInputBecomesInput) {
  auto file = MakeFile();
  InSequence seq;
  ExpectExportBusy(file.get());
  ExpectRead(file.get(), kDirection, "out\n");
  EXPECT_CALL(*file, open(kDirection, FileMode::WRITE)).WillOnce(Return(true));
  EXPECT_CALL(*file, write("in", _)).WillOnce(Return(true));
  srp::core::gpio::GpioDriver drv(std::move(file));
  EXPECT_EQ(drv.initializePin(12, direction_t::IN), srp::core::ErrorCode::kOk);
}
