/**
 * @file log_filename.hpp
 * @brief Builds a portable, collision-free name for the flight log CSV file
 *
 * @copyright Copyright (c) 2026
 *
 */
#ifndef APPS_EC_LOGGER_SERVICE_SERVICE_LOG_FILENAME_HPP_
#define APPS_EC_LOGGER_SERVICE_SERVICE_LOG_FILENAME_HPP_

#include <functional>
#include <optional>
#include <string>

#include "core/time/sys_time.hpp"

namespace srp {
namespace logger {

/**
 * @brief Name of the log file: `<dir>YYYYMMDD_HHMMSS_log.csv`
 *
 * The name contains only characters valid on every common file system (no ':').
 * When a file with that name already exists (e.g. restart within the same second)
 * a `_<N>` suffix is added before `_log.csv`, so an existing log is never reused.
 * Without a system time `unknown_time` replaces the timestamp.
 *
 * @param dir directory with a trailing separator
 * @param date system time, nullopt when it could not be read
 * @param exists returns true when the given path is already taken
 * @return the free path, nullopt when no free name was found
 */
std::optional<std::string> MakeLogFilename(const std::string& dir,
                                           const std::optional<core::time::Date_t>& date,
                                           const std::function<bool(const std::string&)>& exists);

}  // namespace logger
}  // namespace srp

#endif  // APPS_EC_LOGGER_SERVICE_SERVICE_LOG_FILENAME_HPP_
