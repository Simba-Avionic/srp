/**
 * @file radio_app.h
 * @author Michał Mańkowski (m.mankowski2004@gmail.com)
 * @brief 
 * @version 0.1
 * @date 2025-04-07
 * 
 * @copyright Copyright (c) 2025
 * 
 */

#ifndef APPS_EC_RADIO_SERVICE_RADIO_APP_H_
#define APPS_EC_RADIO_SERVICE_RADIO_APP_H_

#include <memory>
#include <mutex>  // NOLINT
#include <atomic>
#include <vector>
#include <map>
#include <utility>

#include "ara/exec/adaptive_application.h"
#include "apps/ec/radio_service/event_data.h"
#include "srp/apps/FcRadioServiceSkeleton.h"
#include "mw/gpio_server/controller/gpio_controller.hpp"
#include "apps/ec/radio_service/telemetry_provider.hpp"
#include "apps/ec/radio_service/someip_controller.hpp"
#include "apps/ec/radio_service/radio_controller.hpp"
#include "apps/ec/radio_service/gs_hb_guider.hpp"
#include "apps/ec/radio_service/state_change_approver.h"
#include "core/clock/timer_driver.hpp"
#include "core/onTimerCallback/onTimer.hpp"


namespace srp {
namespace apps {
using RocketState_t = core::rocketState::RocketState_t;
using timepoint = core::clock::TimePoint;

class RadioApp : public ara::exec::AdaptiveApplication {
 private:
  radio::TelemetryProvider telemetry_provider;
  radio::SomeIPController someip_controller;
  radio::MavRadioController radio_controller;
  radio::RadioUartConfig uart_cfg_{};
  gpio::GPIOController gpio_;
  radio::GSHeartbeatGuard heartbeat_controller;
  core::TimerController timer_ctr_;

  timepoint last_received_hb;

  bool IsStateChangeApproved(const RocketState_t req_state);

  radio::StateChangeApprover state_change_approver_;
  std::shared_ptr<EventData> event_data;

  apps::FcRadioServiceSkeleton service_ipc;
  apps::FcRadioServiceSkeleton service_udp;


  void OnActuatorCMD(const mavlink_message_t& msg);
  void HBHangleActuators(const uint8_t values);
  void HBHangleState(const uint8_t values);
  void OnGSHEARTBEAT(const mavlink_message_t& msg);
  void RxMsgCallback(const mavlink_message_t& msg);
  void OnRadioStatusMsg(const mavlink_message_t& msg);
  void OnRefuelingCMD(const mavlink_message_t& msg);
  void OnRocketMass(const mavlink_message_t& msg);
  void OnGSOxidizerTankPressure(const mavlink_message_t& msg);
  void OnGSPFSTankPressure(const mavlink_message_t& msg);

 public:
  int Run(const std::stop_token& token) override;
  int Initialize(const std::map<ara::core::StringView, ara::core::StringView>
                                                                parms) override;
  RadioApp();
};
}  // namespace apps
}  // namespace srp

#endif  // APPS_EC_RADIO_SERVICE_RADIO_APP_H_
