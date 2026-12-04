/**
 * @file log_filename.cpp
 * @brief Builds a portable, collision-free name for the flight log CSV file
 *
 * @copyright Copyright (c) 2026
 *
 */
#include "apps/ec/logger_service/service/log_filename.hpp"

#include <cstdio>
#include <string>

namespace srp {
namespace logger {

namespace {
constexpr auto kSuffix = "_log.csv";
constexpr auto kUnknownTime = "unknown_time";
constexpr unsigned kMaxCollisionSuffix = 9999;
}  // namespace

std::optional<std::string> MakeLogFilename(const std::string& dir,
                                           const std::optional<core::time::Date_t>& date,
                                           const std::function<bool(const std::string&)>& exists) {
  std::string stamp = kUnknownTime;
  if (date.has_value()) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04u%02u%02u_%02u%02u%02u",
                  static_cast<unsigned>(date->year), static_cast<unsigned>(date->month),
                  static_cast<unsigned>(date->day), static_cast<unsigned>(date->hour),
                  static_cast<unsigned>(date->minute), static_cast<unsigned>(date->seconds));
    stamp = buf;
  }
  std::string path = dir + stamp + kSuffix;
  for (unsigned n = 1; exists(path); ++n) {
    if (n > kMaxCollisionSuffix) {
      return std::nullopt;
    }
    path = dir + stamp + "_" + std::to_string(n) + kSuffix;
  }
  return path;
}

}  // namespace logger
}  // namespace srp
