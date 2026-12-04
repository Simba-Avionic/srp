/**
 * @file test_primer_did_write.cc
 * @brief Primer DID write maps the fire result to the UDS response (audit 2026-12, S-A3-09).
 *
 * @copyright Copyright (c) 2026
 */
// S-A3-09: PrimerDID::Write used to ignore the result of EnablePrimer() and always return a positive
// UDS response (0x6E), even when the primer was not fired.
#include <gtest/gtest.h>
#include <memory>
#include <vector>
#include "ara/core/instance_specifier.h"
#include "apps/ec/primer_service/primer_did.hpp"

namespace srp {
namespace primer {
namespace {

constexpr uint8_t kWriteSid = 0x2E;
constexpr uint8_t kDidMsb = 0x12;
constexpr uint8_t kDidLsb = 0x34;
constexpr uint8_t kNrcConditionsNotCorrect = 0x22;
constexpr uint8_t kNrcProgrammingFailure = 0x72;

class FakePrimer : public IPrimerFire {
 public:
  explicit FakePrimer(PrimerFireResult_t result) : result_(result) {}
  PrimerFireResult_t EnablePrimer(bool auto_disable) override {
    ++calls_;
    auto_disable_ = auto_disable;
    return result_;
  }
  int calls_{0};
  bool auto_disable_{false};

 private:
  PrimerFireResult_t result_;
};

class PrimerDidWriteTest : public ::testing::Test {
 protected:
  ara::core::Result<ara::diag::OperationOutput> Write(PrimerFireResult_t result,
                                                      const std::vector<uint8_t>& payload = {}) {
    fake_ = std::make_shared<FakePrimer>(result);
    PrimerDID did{ara::core::InstanceSpecifier{"srp/apps/PrimerService/PrimerDID"}, fake_};
    std::vector<uint8_t> msg{kWriteSid, kDidMsb, kDidLsb};
    msg.insert(msg.end(), payload.begin(), payload.end());
    return did.HandleMessage(msg);
  }
  std::shared_ptr<FakePrimer> fake_;
};

TEST_F(PrimerDidWriteTest, FiredGivesPositiveResponse) {
  const auto res = Write(PrimerFireResult_t::kFired);
  EXPECT_TRUE(res.HasValue());
  EXPECT_EQ(fake_->calls_, 1);
  EXPECT_TRUE(fake_->auto_disable_);
}

TEST_F(PrimerDidWriteTest, RejectedGivesConditionsNotCorrect) {
  const auto res = Write(PrimerFireResult_t::kRejected);
  ASSERT_FALSE(res.HasValue()) << "UDS 0x2E confirmed a fire the controller refused";
  EXPECT_EQ(res.Error().Value(), kNrcConditionsNotCorrect);
}

TEST_F(PrimerDidWriteTest, GpioErrorGivesProgrammingFailure) {
  const auto res = Write(PrimerFireResult_t::kGpioError);
  ASSERT_FALSE(res.HasValue()) << "UDS 0x2E confirmed a fire whose GPIO write failed";
  EXPECT_EQ(res.Error().Value(), kNrcProgrammingFailure);
}

TEST_F(PrimerDidWriteTest, NonEmptyPayloadDoesNotFire) {
  const auto res = Write(PrimerFireResult_t::kFired, {0x01});
  EXPECT_FALSE(res.HasValue());
  EXPECT_EQ(fake_->calls_, 0);
}

}  // namespace
}  // namespace primer
}  // namespace srp
