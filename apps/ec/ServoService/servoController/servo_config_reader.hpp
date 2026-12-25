/**
 * @file servo_config_reader.hpp
 * @author Mateusz Krajewski (matikrajek42@gmail.com)
 * @brief 
 * @version 0.1
 * @date 2026-04-23
 * 
 * @copyright Copyright (c) 2026
 * 
 */
#ifndef APPS_EC_SERVOSERVICE_SERVOCONTROLLER_SERVO_CONFIG_READER_HPP_
#define APPS_EC_SERVOSERVICE_SERVOCONTROLLER_SERVO_CONFIG_READER_HPP_

#include <cstdint>
#include <optional>
#include <unordered_map>
#include <utility>
#include <mutex>  // NOLINT
#include <vector>
#include <algorithm>
#include <string>

#include "core/clock/timer_driver.hpp"
#include "core/json/json_parser.h"
#include "ara/log/log.h"
#include "apps/ec/ServoService/servoController/servo_state.hpp"

namespace srp {
namespace service {
using Clock = core::clock::Clock;

struct ServoRuntimeConfig {
  using timepoint = Clock::time_point;
  uint16_t on_pos{0};
  uint16_t off_pos{0};
  uint8_t channel{0};
  uint8_t mosfet_id{0};
  uint8_t ina219_i2c_address{0};
  uint16_t auto_closing{0};
  timepoint open_time_end{Clock::time_point::min()};
  uint8_t position{0};
  uint16_t pulsing_time{0};


  ServoRuntimeConfig(const uint16_t on_pos_, const uint16_t off_pos_, const uint8_t channel_):
                        on_pos(on_pos_), off_pos(off_pos_), channel(channel_) {}
};

struct servo_cfg {
    ServoRuntimeConfig cfg;
    uint16_t actuator_id;
};

class ConfigReader {
 private:
    // number of PCA9685 outputs (PCA9685::kChannel_count; not included here to keep this header light)
    static constexpr int64_t kPca9685_channel_count = 16;
    std::unordered_map<uint8_t, ServoRuntimeConfig> db;
    mutable std::mutex db_mtx_;

    std::optional<servo_cfg> ReadServoConfig(core::json::JsonParser entry) const {
        auto actuator_id = entry.GetNumber<uint8_t>("actuator_id");
        // read wider than uint8_t: GetNumber<uint8_t> wraps (e.g. 257 -> 1) and would hide a wrong channel
        auto channel = entry.GetNumber<int64_t>("channel");
        auto on_pos = entry.GetNumber<uint16_t>("on_pos");
        auto off_pos = entry.GetNumber<uint16_t>("off_pos");
        if (!(actuator_id.has_value() && channel.has_value() && on_pos.has_value() &&
            off_pos.has_value())) {
            ara::log::LogWarn() << "ServoController.LoadConfig: incomplete servo description";
            return std::nullopt;
        }
        if (channel.value() < 0 || channel.value() >= kPca9685_channel_count) {
            ara::log::LogError() << "ServoController.LoadConfig: actuator " << actuator_id.value()
                                 << " has channel out of range (0-" << (kPca9685_channel_count - 1)
                                 << "): " << channel.value();
            return std::nullopt;
        }
        ServoRuntimeConfig cfg{on_pos.value(), off_pos.value(), static_cast<uint8_t>(channel.value())};

        cfg.mosfet_id = entry.GetNumber<uint8_t>("mosfet_id").value_or(0);
        cfg.ina219_i2c_address = entry.GetNumber<uint8_t>("ina219_address").value_or(0);
        cfg.auto_closing = entry.GetNumber<uint16_t>("auto_closing_time").value_or(0);
        cfg.pulsing_time = entry.GetNumber<uint16_t>("pulsing_time_ms").value_or(0);

        ara::log::LogDebug() << "ServoController.LoadConfig: parsed actuator "
                             << actuator_id.value() << ", channel " << cfg.channel;
        return servo_cfg{cfg, actuator_id.value()};
    }

 public:
    std::optional<ServoRuntimeConfig> GetServoConfig(const uint8_t& actuator_id) {
        std::lock_guard<std::mutex> lock(db_mtx_);
        auto it = db.find(actuator_id);
        if (it == db.end()) {
            ara::log::LogWarn() << "ConfigReader.GetServoConfig: actuator not found "
                                << actuator_id;
            return std::nullopt;
        }
        ara::log::LogDebug() << "ConfigReader.GetServoConfig: returned actuator "
                             << actuator_id;
        return it->second;
    }

    std::vector<uint8_t> GetServosID() const {
        std::vector<uint8_t> res;
        std::lock_guard<std::mutex> lock(db_mtx_);
        for (const auto& servo : db) {
            res.push_back(servo.first);
        }
        return res;
    }

    bool ChangeServoConfigPosition(const uint8_t actuator_id, uint16_t new_open_val,
                                           uint16_t new_close_val) {
        std::lock_guard<std::mutex> lock(db_mtx_);
        auto it = db.find(actuator_id);
        if (it == db.end()) {
            ara::log::LogWarn() << "ConfigReader.ChangeServoConfigPosition: actuator not found "
                                << actuator_id;
            return false;
        }
        it->second.on_pos = new_open_val;
        it->second.off_pos = new_close_val;
        ara::log::LogInfo() << "ConfigReader.ChangeServoConfigPosition: actuator "
            << actuator_id << " open=" << new_open_val << " close=" << new_close_val;
        return true;
    }

    bool SetServoPosition(const uint8_t& actuator_id, const uint8_t& state) {
        std::lock_guard<std::mutex> lock(db_mtx_);
        auto it = db.find(actuator_id);
        if (it == db.end()) {
            ara::log::LogWarn() << "ConfigReader.SetServoPosition: actuator not found "
                                << actuator_id;
            return false;
        }
        it->second.position = state;
        ara::log::LogDebug() << "ConfigReader.SetServoPosition: actuator "
                        << actuator_id << " state=" << static_cast<int>(state);
        if (state == ToRaw(ServoState::kOpenPermanent)) {
            // otwarcie na stale: anuluj termin auto-zamkniecia z wczesniejszego stanu 1
            it->second.open_time_end = Clock::time_point::min();
            return true;
        }
        if (it->second.auto_closing == 0) {
            return true;
        }

        if (state == ToRaw(ServoState::kOpen)) {
            const auto new_closing_time = core::clock::TimerDriver::DeadlineFromNow(
                core::clock::Milliseconds(it->second.auto_closing));
            it->second.open_time_end = std::max(it->second.open_time_end, new_closing_time);
        }
        return true;
    }

    void LoadServoConfig(const std::string& path) {
        ara::log::LogInfo() << "ServoController.LoadConfig: start loading from " << path;
        auto parser = core::json::JsonParser::Parser(path);
        if (!parser.has_value()) {
            ara::log::LogError() << "ServoController.LoadConfig: missing config file at " << path;
            return;
        }
        auto array = parser.value().GetArray<nlohmann::json>("servos");
        if (!array.has_value()) {
            ara::log::LogError() << "ServoController.LoadConfig: missing 'servos' array in config";
            return;
        }
        for (auto& entry : array.value()) {
            auto servo_parser_opt = core::json::JsonParser::Parser(entry);
            if (!servo_parser_opt.has_value()) {
                ara::log::LogWarn() << "ServoController.LoadConfig: invalid servo entry";
                continue;
            }
            auto cfg = ReadServoConfig(servo_parser_opt.value());
            if (cfg.has_value()) {
                {
                    std::unique_lock<std::mutex> lock(db_mtx_);
                    db.emplace(cfg.value().actuator_id, cfg.value().cfg);
                }
                ara::log::LogInfo() << "ServoController.LoadConfig: registered actuator " <<
                                    cfg.value().actuator_id;
            }
        }
        ara::log::LogInfo() << "ServoController.LoadConfig: loaded " << db.size() << " actuators";
    }
};

}  // namespace service
}  // namespace srp
#endif  // APPS_EC_SERVOSERVICE_SERVOCONTROLLER_SERVO_CONFIG_READER_HPP_
