/**
 * @file engine_app.hpp
 * @author Mateusz Krajewski (matikrajek42@gmail.com)
 * @brief 
 * @version 0.1
 * @date 2024-10-30
 * 
 * @copyright Copyright (c) 2024
 * 
 */
#ifndef APPS_EC_ENGINE_SERVICE_ENGINE_APP_HPP_
#define APPS_EC_ENGINE_SERVICE_ENGINE_APP_HPP_

#include <atomic>
#include <string>
#include <unordered_map>
#include <vector>
#include <map>
#include <memory>

#include "ara/exec/adaptive_application.h"
#include "srp/apps/PrimerService/PrimerServiceHandler.h"
#include "srp/apps/ServoService/ServoServiceHandler.h"
#include "apps/ec/engine_service/service.hpp"
#include "core/rocket_machine_state/rocket_state.hpp"
#include "mw/gpio_server/controller/gpio_controller.hpp"
#include "srp/apps/MainService/MainServiceHandler.h"
#include "srp/apps/FileLoggerApp/FileLoggerAppHandler.h"
#include "srp/apps/SecServoService/SecServoServiceHandler.h"


namespace srp {
namespace apps {

struct ArmPinConfig_t {
    uint8_t pin_id;
    std::string name;
    std::string func;
};

class EngineApp final : public ara::exec::AdaptiveApplication {
 private:
  gpio::GPIOController gpio_;
  std::vector<ArmPinConfig_t> arm_pins_id;
  std::shared_ptr<PrimerServiceHandler> primer_handler_;
  // last primeStatusEvent value (primer::PrimerState_t); kUNKNOWN (0) until the first event
  std::atomic<uint8_t> primer_status_{0};
  std::shared_ptr<ServoServiceHandler> servo_handler_;
  std::shared_ptr<FileLoggerAppHandler> logger_handler_;
  FileLoggerAppProxy logger_proxy;
  PrimerServiceProxy primer_proxy;
  ServoServiceProxy servo_proxy;
  std::shared_ptr<core::rocketState::RocketStateController> state_ctr;

  std::shared_ptr<SecServoServiceHandler> sec_servo_handler_;
  SecServoServiceProxy sec_servo_proxy;

  MainServiceProxy main_proxy;
  std::shared_ptr<MainServiceHandler> main_handler;

  service::MyEngineServiceSkeleton service_ipc;
  service::MyEngineServiceSkeleton service_udp;

 protected:
  static constexpr int8_t kPin_off = 0;
  static constexpr int8_t kPin_on = 1;

  // reakcje na zmiany stanu (zalezne od rakiety): engine_reactions_<Rakieta>.cpp (//rockets:rocket.bzl)
  void OnLaunch();
  void OnArm();
  void OnDisarm();
  void OnApogee();
  void OnAbort();
  void OnConnectionLost();
  // stany bez reakcji EC - puste callbacki
  void OnInit();
  void OnFlight();
  void OnFirstParachute();
  void OnSecondParachute();
  void OnDrop();
  void OnTouchdown();

  /**
   * @brief Close the oxidizer main, PF vent and PF main valves (used by OnAbort and by the launch sequence safeguard, blocking ~0.4 s)
   */
  void CloseValves();

  /**
   * @brief Requirements for entering a state; LAUNCH needs the primer reported as kCONNECTED (S-A4-02)
   */
  bool StateRequirementsMet(core::rocketState::RocketState_t state);

  /**
   * @brief Update IPC and UDP state of State
   * 
   */
  void OnStateChange(core::rocketState::RocketState_t new_state);
    std::optional<std::vector<ArmPinConfig_t>> LoadArmPinConfig(const std::string& path);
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

 public:
    EngineApp();
};

}  // namespace apps
}  // namespace srp


#endif  // APPS_EC_ENGINE_SERVICE_ENGINE_APP_HPP_
