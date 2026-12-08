/**
 * @file gps_app.hpp
 * @author Mateusz Krajewski (matikrajek42@gmail.com)
 * @brief 
 * @version 0.1
 * @date 2024-12-19
 * 
 * @copyright Copyright (c) 2024
 * 
 */
#ifndef APPS_FC_GPS_SERVICE_GPS_APP_HPP_
#define APPS_FC_GPS_SERVICE_GPS_APP_HPP_

#include <string>
#include <unordered_map>
#include <vector>
#include <variant>
#include <map>
#include <memory>
#include <mutex>  // NOLINT
#include <chrono>  // NOLINT

#include "ara/exec/adaptive_application.h"
#include "srp/apps/GPSServiceSkeleton.h"

#include "core/clock/timer_driver.hpp"
#include "core/uart/uart_driver.hpp"
#include "core/gps/nmea.hpp"
#include "mw/gpio_server/controller/gpio_controller.hpp"

namespace srp {
namespace apps {
using timepoint = core::clock::TimePoint;
using GPSDataVariant = std::variant<GPSDataStructure, GPSRMCDataStructure, GPSVTGDataStructure>;

class GPSApp final : public ara::exec::AdaptiveApplication {
 private:
  apps::GPSServiceSkeleton service_ipc;
  apps::GPSServiceSkeleton service_udp;
  std::unique_ptr<core::uart::IUartDriver> uart_;
  gpio::GPIOController gpio_;

  int64_t GetTimeDelata(const timepoint last_frame_time) const;

  timepoint last_frame;
  uint32_t warn_num;
  bool first_frame_detected;
  std::mutex mtx_;

 public:
  static std::optional<GPSDataVariant> ParseGPSData(const std::vector<uint8_t>& data);
  void Init(std::unique_ptr<core::uart::IUartDriver> uart);
  static GPSDataStructure GetSomeIPData(const core::GPS_DATA_T& data);
  static GPSRMCDataStructure GetSomeIPData(const core::GPS_DATA_RMC_T& data);
  static GPSVTGDataStructure GetSomeIPData(const core::GPS_DATA_VTG_T& data);
  /**
   * @brief This function is called to launch the application
   *
   * @param token stop token
   */
  int Run(const std::stop_token& token) override;
  /**
   * @brief This function is called to initialiaze the application
   *
   * @param parms map with parms
   */
  int Initialize(const std::map<ara::core::StringView, ara::core::StringView>
                      parms) override;
  ~GPSApp();
  GPSApp();
};

}  // namespace apps
}  // namespace srp


#endif  // APPS_FC_GPS_SERVICE_GPS_APP_HPP_
