/**
 * @file int16_saturate.hpp
 * @brief Float -> int16 conversion with saturation (no undefined behaviour out of range)
 *
 * @copyright Copyright (c) 2026
 *
 */
#ifndef APPS_EC_ENV_SERVICE_INT16_SATURATE_HPP_
#define APPS_EC_ENV_SERVICE_INT16_SATURATE_HPP_

#include <cmath>
#include <cstdint>
#include <limits>

namespace srp {
namespace envService {

/**
 * @brief Converts an already scaled sensor value to int16_t
 *
 * Values above/below the int16 range saturate to INT16_MAX/INT16_MIN. NaN gives INT16_MIN, which is
 * clearly not a plausible reading (a 0 would look like a real measurement).
 *
 * @param value scaled value
 * @param saturated set to true when the value was out of range or NaN, false otherwise
 */
inline int16_t SaturateToInt16(const float value, bool* saturated) {
  constexpr float kMax = static_cast<float>(std::numeric_limits<int16_t>::max());
  constexpr float kMin = static_cast<float>(std::numeric_limits<int16_t>::min());
  if (std::isnan(value)) {
    *saturated = true;
    return std::numeric_limits<int16_t>::min();
  }
  if (value >= kMax + 1.0F) {
    *saturated = true;
    return std::numeric_limits<int16_t>::max();
  }
  if (value <= kMin - 1.0F) {
    *saturated = true;
    return std::numeric_limits<int16_t>::min();
  }
  *saturated = false;
  return static_cast<int16_t>(value);
}

}  // namespace envService
}  // namespace srp

#endif  // APPS_EC_ENV_SERVICE_INT16_SATURATE_HPP_
