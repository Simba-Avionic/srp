/**
 * @file timestamp_driver.cpp
 * @author Mateusz Krajewski (matikrajek42@gmail.com)
 * @brief 
 * @version 0.1
 * @date 2024-11-22
 * 
 * @copyright Copyright (c) 2024
 * 
 */

#include "core/timestamp/timestamp_driver.hpp"

#include <string>
#include <utility>

#include "ara/log/log.h"
#include "core/clock/timer_driver.hpp"

namespace srp {
namespace core {
namespace timestamp {

namespace {
  constexpr auto kMax_Wait = 5;
}
int64_t GetNow() {
  return std::chrono::duration_cast<clock::Milliseconds>(
    clock::TimerDriver::Now().time_since_epoch())
    .count();
}

bool TimestampController::Init() {
  uint8_t i = 0;
  bool found = false;
  do {
    std::this_thread::sleep_for(std::chrono::seconds(1));
    i += 1;
    std::lock_guard<std::mutex> lock(mtx_);
    found = AttachLocked();
  } while (!found && i <= kMax_Wait);
  if (!found) {
    logger_.LogError() << "TimestampController::Init: timestamp service not found after "
                       << static_cast<int>(i) << " s, retrying on read";
  }
  return found;
}
TimestampController::TimestampController(std::chrono::milliseconds retry_period, Clock clock,
                                         const std::string& instance):
    instance_(instance),
    proxy_(this->instance_),
    logger_(ara::log::LoggingMenager::GetInstance()->CreateLogger(
        "tsct", "", ara::log::LogLevel::kWarn)),
    retry_period_(retry_period),
    clock_(std::move(clock)) {
}
int64_t TimestampController::GetDeltaTime(const int64_t now, const int64_t previous) {
  return now - previous;
}

bool TimestampController::TryAttach() {
  return proxy_.FindService().HasValue();
}

bool TimestampController::AttachLocked() {
  if (!attached_) {
    last_attempt_ = clock_();
    attached_ = TryAttach();
  }
  return attached_;
}

std::optional<int64_t> TimestampController::GetNewTimeStamp() {
    std::lock_guard<std::mutex> lock(mtx_);
    if (!attached_) {
      // Init() may have given up before the timestamp service started: retry, at most once per period
      if (last_attempt_.has_value() && clock_() - last_attempt_.value() < retry_period_) {
        return std::nullopt;
      }
      if (!AttachLocked()) {
        return std::nullopt;
      }
    }
    auto res = proxy_.GetNewSamples();
    if (!res.HasValue()) {
      return std::nullopt;
    }
    return GetNow() - res.Value();
}

TimestampMaster::TimestampMaster():
    instance_(TimestampController::kInstanceName),
    skeleton_(instance_),
    start(0),
    logger_(ara::log::LoggingMenager::GetInstance()->CreateLogger(
        "tsms", "", ara::log::LogLevel::kWarn)) {
}

bool TimestampMaster::Init() {
  if (!skeleton_.OfferService().HasValue()) {
    return false;
  }
  start = GetNow();
  skeleton_.Send(start);
  return true;
}

void TimestampMaster::CorrectStartPoint(const int64_t offset) {
  start -= offset;
  skeleton_.Send(start);
}

int64_t TimestampMaster::GetNewTimeStamp() {
  return GetNow() - start;
}


}  // namespace timestamp
}  // namespace core
}  // namespace srp
