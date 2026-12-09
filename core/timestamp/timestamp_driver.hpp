/**
 * @file timestamp_driver.hpp
 * @author Mateusz Krajewski (matikrajek42@gmail.com)
 * @brief 
 * @version 0.1
 * @date 2024-11-21
 * 
 * @copyright Copyright (c) 2024
 * 
 */

#ifndef CORE_TIMESTAMP_TIMESTAMP_DRIVER_HPP_
#define CORE_TIMESTAMP_TIMESTAMP_DRIVER_HPP_

#include <chrono>  // NOLINT
#include <functional>
#include <mutex>  // NOLINT
#include <optional>
#include <string>
#include <thread>  // NOLINT
#include "bindings/common/shm/shm_skeleton.h"
#include "bindings/common/shm/shm_proxy.h"
#include "core/timestamp/Itimestamp_driver.h"
#include "ara/log/logging_menager.h"
namespace srp {
namespace core {
namespace timestamp {

class TimestampController : public ITimestampController {
 public:
  using Clock = std::function<std::chrono::steady_clock::time_point()>;
  static constexpr std::chrono::milliseconds kAttachRetryPeriod{5000};
  static constexpr auto kInstanceName = "TIMESTAMP";

 private:
  const ara::core::InstanceSpecifier instance_;
  bindings::com::shm::ShmProxy<int64_t> proxy_;
  const ara::log::Logger& logger_;
  const std::chrono::milliseconds retry_period_;
  const Clock clock_;
  std::mutex mtx_;  // guards proxy_, attached_ and last_attempt_ (reads from several threads)
  bool attached_{false};
  std::optional<std::chrono::steady_clock::time_point> last_attempt_;
  bool AttachLocked();

 protected:
  // one attempt to attach to the timestamp service; called with mtx_ held
  virtual bool TryAttach();

 public:
  std::optional<int64_t> GetNewTimeStamp() override;
  int64_t GetDeltaTime(const int64_t now, const int64_t previous) override;
  bool Init() override;
  explicit TimestampController(std::chrono::milliseconds retry_period = kAttachRetryPeriod,
                               Clock clock = std::chrono::steady_clock::now,
                               const std::string& instance = kInstanceName);
};


class TimestampMaster : public ITimestampMaster {
 private:
  const ara::core::InstanceSpecifier instance_;
  bindings::com::shm::ShmSkeleton<int64_t> skeleton_;
  int64_t start;
  const ara::log::Logger& logger_;
 public:
  TimestampMaster();
  int64_t GetNewTimeStamp() override;
  void CorrectStartPoint(const int64_t offset) override;
  bool Init() override;
};

}  // namespace timestamp
}  // namespace core
}  // namespace srp

#endif  // CORE_TIMESTAMP_TIMESTAMP_DRIVER_HPP_
