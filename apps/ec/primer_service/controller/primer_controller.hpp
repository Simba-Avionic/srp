/**
 * @file primer_controller.hpp
 * @author Mateusz Krajewski (matikrajek42@gmail.com)
 * @brief 
 * @version 0.1
 * @date 2024-10-29
 * 
 * @copyright Copyright (c) 2024
 * 
 */
#ifndef APPS_EC_PRIMER_SERVICE_CONTROLLER_PRIMER_CONTROLLER_HPP_
#define APPS_EC_PRIMER_SERVICE_CONTROLLER_PRIMER_CONTROLLER_HPP_

#include <atomic>
#include <chrono>  // NOLINT
#include <mutex>  // NOLINT
#include <string>
#include <vector>
#include <utility>
#include <memory>
#include <optional>

#include "mw/gpio_server/controller/gpio_controller.hpp"
#include "ara/log/log.h"
#include "ara/log/logging_menager.h"
#include "core/common/condition.h"
#include "core/json/json_parser.h"
#include "mw/i2c_service/controller/ads7828/controller.hpp"

namespace srp {
namespace primer {

enum PrimerState_t {
  kUNKNOWN,
  kNOT_CONNECTED,
  kCONNECTED,
  kSHORT_CIRCUIT,
  kFIRED,
};

/// Result of a fire request (EnablePrimer): refused by the controller vs GPIO/hardware failure.
enum class PrimerFireResult_t : uint8_t {
  kFired,
  kRejected,
  kGpioError,
};

/// Konfiguracja zapalnika (deployment/apps/prim_service/config_<Plytka>.json, sekcja "primer").
struct PrimerConfig {
  std::vector<uint8_t> pins;
  uint16_t active_time_ms{0};
};

class PrimerController {
 private:
  PrimerConfig config_;
  const ara::log::Logger& prim_logger;
  gpio::GPIOController gpio_;
  std::atomic<PrimerState_t> primerState;
  i2c::ADS7828 adc_;
  // consecutive failed ADC reads (F-05); reset by the first successful read
  std::atomic<uint8_t> consecutive_read_errors_{0};
  // serializes the FIRED latch: EnablePrimer() (check + pulse + latch) vs ClearFired()
  std::mutex fire_mutex_;
  // end of the last igniter pulse (start of the shot + active_time_ms); guarded by fire_mutex_
  std::chrono::steady_clock::time_point fire_pulse_end_{};

 public:
  PrimerController();
  void Initialize(const std::string& app_path = "");
  /**
   * @brief Initialize with the given I2C controller (used by Initialize() and by unit tests)
   */
  void Initialize(std::unique_ptr<i2c::II2CController> i2c);
  /// Parsuje konfiguracje; brak/zly plik lub pole -> wartosci domyslne (13, 2500 ms) + LogWarn.
  static PrimerConfig ParseConfig(const std::optional<core::json::JsonParser>& parser);

  /// @param result optional, set to the reason when the primer was not fired
  bool EnablePrimer(const bool auto_disable = true, PrimerFireResult_t* result = nullptr);
  bool DisablePrimer();
  /**
   * @brief Clear the latched kFIRED state (rocket returned to DISARM). Sends no GPIO command.
   * @return true when the state is not FIRED afterwards (cleared or nothing to clear),
   *         false when the igniter pulse of the last shot is still in progress (state untouched)
   */
  bool ClearFired();
  PrimerState_t GetPrimerState() const noexcept;
  void VerifyPrimerConection();
};

}  // namespace primer
}  // namespace srp

#endif  // APPS_EC_PRIMER_SERVICE_CONTROLLER_PRIMER_CONTROLLER_HPP_
