/**
 * @file primer_fire.hpp
 * @brief Fire interface of the primer controller (used by the primer DID).
 *
 * @copyright Copyright (c) 2026
 *
 */
#ifndef APPS_EC_PRIMER_SERVICE_CONTROLLER_PRIMER_FIRE_HPP_
#define APPS_EC_PRIMER_SERVICE_CONTROLLER_PRIMER_FIRE_HPP_

#include <cstdint>

namespace srp {
namespace primer {

/// Result of a fire request (EnablePrimer): refused by the controller vs GPIO/hardware failure.
enum class PrimerFireResult_t : uint8_t {
  kFired,
  kRejected,
  kGpioError,
};

class IPrimerFire {
 public:
  virtual ~IPrimerFire() = default;
  virtual PrimerFireResult_t EnablePrimer(bool auto_disable) = 0;
};

}  // namespace primer
}  // namespace srp

#endif  // APPS_EC_PRIMER_SERVICE_CONTROLLER_PRIMER_FIRE_HPP_
