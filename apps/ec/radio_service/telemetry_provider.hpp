/**
 * @file telemetry_provider.hpp
 * @author Mateusz Krajewski (matikrajek42@gmail.com)
 * @brief 
 * @version 0.1
 * @date 2026-04-17
 * 
 * @copyright Copyright (c) 2026
 * 
 */
#ifndef APPS_EC_RADIO_SERVICE_TELEMETRY_PROVIDER_HPP_
#define APPS_EC_RADIO_SERVICE_TELEMETRY_PROVIDER_HPP_

#include <memory>
#include <vector>
#include <optional>
#include "simba/mavlink.h"
#include "simba/simba.h"
#include "apps/ec/radio_service/event_data.h"
#include "core/clock/timer_driver.hpp"
#include "core/timestamp/timestamp_driver.hpp"
#include "apps/ec/primer_service/controller/primer_controller.hpp"


namespace srp {
namespace apps {
namespace radio {
using RocketState_t = core::rocketState::RocketState_t;
using PrimerState_t = srp::primer::PrimerState_t;
using timepoint = core::clock::TimePoint;

class TelemetryProvider {
 public:
  TelemetryProvider();

  template <typename PackFunc>
  std::vector<uint8_t> Pack(PackFunc&& pack_func) {
    mavlink_message_t msg;
    pack_func(&msg);

    std::vector<uint8_t> buffer(MAVLINK_MAX_PACKET_LEN);
    uint16_t len = mavlink_msg_to_send_buffer(buffer.data(), &msg);

    buffer.resize(len);
    return buffer;
  }

  std::optional<std::vector<uint8_t>> GetHeartbeatMsg();
  std::vector<uint8_t> GetMaxAltitudeMsg();
  std::vector<uint8_t> GetTankSensorsMsg();
  std::vector<uint8_t> GetGpsMsg();
  std::vector<uint8_t> GetComputersTelemetryMsg();
  std::vector<uint8_t> GetRefuelingStatusMsg();

  std::optional<RocketState_t> GetReqRocketStateFromGSFlags(const uint8_t flags);

  std::vector<uint8_t> GetGSValveCmdMsg(uint8_t valve_id, uint8_t position);

 private:
  std::shared_ptr<EventData> event_data;
  core::timestamp::TimestampController timestamp_;

  uint8_t MapState(core::rocketState::RocketState_t s);
  uint8_t MapPrimer(srp::primer::PrimerState_t p);
};

}  // namespace radio
}  // namespace apps
}  // namespace srp
#endif  // APPS_EC_RADIO_SERVICE_TELEMETRY_PROVIDER_HPP_
