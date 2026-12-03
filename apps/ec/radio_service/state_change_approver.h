/**
 * @file state_change_approver.h
 * @brief Requires several consecutive requests for the same state before approving it
 *
 * Fulfils the FAROUT requirement: a single MAVLink message must not change the
 * rocket state.
 *
 * @copyright Copyright (c) 2026
 *
 */
#ifndef APPS_EC_RADIO_SERVICE_STATE_CHANGE_APPROVER_H_
#define APPS_EC_RADIO_SERVICE_STATE_CHANGE_APPROVER_H_

#include <cstdint>

#include "core/rocket_machine_state/rocket_state.hpp"

namespace srp {
namespace apps {
namespace radio {

class StateChangeApprover {
 public:
  static constexpr uint8_t kRequiredRequests = 4;

  /**
   * @brief Registers one request for @p requested.
   * @return true when this is the kRequiredRequests-th consecutive request for
   *         the same state; the counter is then restarted.
   */
  bool Approve(const core::rocketState::RocketState_t requested) {
    if (requested != requested_) {
      requested_ = requested;
      count_ = 1;
      return false;
    }
    if (count_ < kRequiredRequests) {  // saturating, never overflows
      ++count_;
    }
    if (count_ >= kRequiredRequests) {
      count_ = 0;
      return true;
    }
    return false;
  }

  /// Interrupts the current series (a message that does not request a change).
  void Reset() { count_ = 0; }

 private:
  core::rocketState::RocketState_t requested_{core::rocketState::RocketState_t::INIT};
  uint8_t count_{0};
};

}  // namespace radio
}  // namespace apps
}  // namespace srp

#endif  // APPS_EC_RADIO_SERVICE_STATE_CHANGE_APPROVER_H_
