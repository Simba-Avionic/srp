/**
 * @file gpio_mw.cpp
 * @author Mateusz Krajewski (matikrajek42@gmail.com)
 * @brief 
 * @version 0.1
 * @date 2024-03-08
 * 
 * @copyright Copyright (c) 2024
 * 
 */
#include <cstdint>
#include <string>
#include <vector>
#include <map>
#include <unordered_map>
#include <iostream>
#include <utility>
#include <sstream>
#include <algorithm>
#include <mutex>  // NOLINT

#include "gpio_mw.hpp"
#include "mw/gpio_server/data/enums.hpp"
#include "core/json/json_parser.h"
#include "core/common/condition.h"
#include "core/gpio/Igpio_driver.hpp"
#include "ara/log/log.h"
using json = nlohmann::json;

namespace srp {
namespace mw {

namespace {
    static constexpr auto SOCKET_PATH = "SRP.GPIO";
    static constexpr auto CALLBACK_PATH_PREFIX = "SRP.GPIO.";
    static constexpr auto STATE_POLL_DELAY = std::chrono::milliseconds(100);
    static constexpr auto kDID_instance_name = "/srp/mw/gpio_service/gpio_pin_did";
    static constexpr auto kMin_auto_disable_sleep_ms = std::chrono::milliseconds(5);
}

int GPIOMWService::Init(std::unique_ptr<srp::com::soc::ISocketStream> socket,
                              std::shared_ptr<core::gpio::IGpioDriver> gpio) {
  if (!socket || !gpio) {
    ara::log::LogError() << "GPIOMWService::Init failed: invalid socket or gpio driver";
    return 1;
  }
  this->sock_ = std::move(socket);
  this->gpio_driver_ = std::move(gpio);
  ara::log::LogInfo() << "GPIOMWService::Init complete";
  return 0;
}
GPIOMWService::GPIOMWService():did_instance(kDID_instance_name) {
}

std::vector<uint8_t> GPIOMWService::RxCallback(const std::string& ip, const std::uint16_t& port,
  const std::vector<std::uint8_t> data) {
    std::optional<srp::mw::gpio::GpioHdr> hdr = srp::data::Convert<srp::mw::gpio::GpioHdr>::Conv(data);
    if (!hdr.has_value()) {
        ara::log::LogWarn() << "RxCallback: failed to parse GPIO header";
        // F-08: 0 == kOk, the client would read a garbled frame as success
        return {core::ErrorCode::kError};
    }
    auto it = this->config.find(hdr.value().pin_id);
    if (it == this->config.end()) {
        ara::log::LogWarn() << "Unknown pin with ID: " << hdr.value().pin_id;
        // F-08: SET/GET answers are error codes (0 == kOk), so an unknown pin must not answer 0 there.
        // SUBSCRIBE/UNSUBSCRIBE keep their own convention: 0 == failure (any other byte is a controller ID / success).
        if (hdr.value().action == srp::gpio::ACTION::SUBSCRIBE ||
            hdr.value().action == srp::gpio::ACTION::UNSUBSCRIBE) {
            return {0};
        }
        return {core::ErrorCode::kNotDefine};
    }
    auto action = hdr.value().action;
    switch (action) {
        case srp::gpio::ACTION::SET: {
            if (it->second.direction != core::gpio::direction_t::OUT) {
                ara::log::LogWarn() << "Try to set IN pin value, ID: " << hdr.value().pin_id;
                return {core::ErrorCode::kError};
            }
            if (this->gpio_driver_->setValue(it->second.pinNum, hdr.value().value) != core::ErrorCode::kOk) {
                ara::log::LogError() << "SET failed for pin ID: " << hdr.value().pin_id;
                return {core::ErrorCode::kError};
            }
            ara::log::LogInfo() << "SET pin ID: " << it->first
                                << " value: " << hdr.value().value
                                << " active_ms: " << hdr.value().time_period;
            if (hdr.value().value == 0) {
                // the pin is off: forget the pending auto-disable (an old "infinite" entry would otherwise
                // survive and make the next timed SET never expire)
                std::lock_guard<std::mutex> lock(pin_expire_mutex);
                pin_expire.erase(hdr.value().pin_id);
                return {core::ErrorCode::kOk};
            }
            {
                std::lock_guard<std::mutex> lock(pin_expire_mutex);
                auto expire_it = pin_expire.find(hdr.value().pin_id);
                if (expire_it == pin_expire.end()) {
                    ExpiredPinCB cfg;
                    cfg.disable_tp = std::chrono::steady_clock::now()
                                            + std::chrono::milliseconds(hdr.value().time_period);
                    cfg.infinite_active = (hdr.value().time_period == 0);
                    pin_expire[hdr.value().pin_id] = cfg;
                    return {core::ErrorCode::kOk};
                }
                auto new_time = std::chrono::steady_clock::now()
                                        + std::chrono::milliseconds(hdr.value().time_period);
                expire_it->second.disable_tp = std::max(expire_it->second.disable_tp, new_time);
                if (hdr.value().time_period == 0) {
                    expire_it->second.infinite_active = true;
                } else if (hdr.value().force_time_period) {
                    expire_it->second.infinite_active = false;
                }
            }
            return {core::ErrorCode::kOk};
        }
        case srp::gpio::ACTION::GET: {
            auto val = this->gpio_driver_->getValue(it->second.pinNum);
            if (!val.has_value()) {
                // S-A6-02: a failed read must not be answered with a pin value (answer is an error code, like F-08)
                ara::log::LogError() << "GET failed for pin ID: " << hdr.value().pin_id;
                return {core::ErrorCode::kError};
            }
            ara::log::LogDebug() << "GET pin ID: " << hdr.value().pin_id
                                 << " returned value: " << static_cast<uint16_t>(val.value());
            srp::mw::gpio::GpioHdr hdr2{srp::gpio::ACTION::RES, hdr.value().pin_id, val.value()};
            return srp::data::Convert2Vector<srp::mw::gpio::GpioHdr>::Conv(hdr2);
        }

        case srp::gpio::ACTION::SUBSCRIBE: {
            std::lock_guard<std::mutex> lock(subscription_mutex_);
            auto controller_id = hdr.value().value;
            auto pin_id = hdr.value().pin_id;
            ara::log::LogDebug() << "subscription request from controller ID: " << controller_id
                                 << " for pin ID: " << pin_id;
            if (config.find(pin_id) == config.end()) {
                ara::log::LogWarn() << "subscription failed, unknown pin with ID: " << pin_id;
                return {0};  // cannot return any other value, as it would be interpreted as a controller ID
            }
            if (controller_id == 0) {
                controller_id = next_controller_id++;
            }
            if (subscribed_pins_states.find(pin_id) == subscribed_pins_states.end()) {
                subscribed_pins_states[pin_id] = 0;
            }
            callbacks[pin_id].push_back(controller_id);
            ara::log::LogInfo() << "controller ID: " << controller_id
                                << " successfully subscribed to pin ID: " << pin_id;
            return {controller_id};
        }

        case srp::gpio::ACTION::UNSUBSCRIBE: {
            std::lock_guard<std::mutex> lock(subscription_mutex_);
            auto controller_id = hdr.value().value;
            auto pin_id = hdr.value().pin_id;
            if (subscribed_pins_states.find(pin_id) == subscribed_pins_states.end() ||
                callbacks.find(pin_id) == callbacks.end()) {
                ara::log::LogWarn() << "unsubscription failed, unknown pin ID: " << pin_id;
                return {0};
            }
            auto pin_callbacks = callbacks[pin_id];
            auto find = std::find(pin_callbacks.begin(), pin_callbacks.end(), controller_id);
            if (find == pin_callbacks.end()) {
                ara::log::LogWarn() << "unsubscription failed, unknown controller ID: "
                                    << controller_id;
                return {0};
            }
            pin_callbacks.erase(find);
            if (pin_callbacks.empty()) {
                subscribed_pins_states.erase(pin_id);
            }
            callbacks[pin_id] = pin_callbacks;
            ara::log::LogDebug() << "controller ID: " << controller_id
                                 << " successfully unsubscribed from pin ID: " << pin_id;
            return {1};
        }

        default:
            ara::log::LogWarn() << "RxCallback: unsupported action: "
                                << action;
            return {};
    }
}

void GPIOMWService::PollSubscribedPinsLoop(const std::stop_token& token) {
    ara::log::LogInfo() << "Starting subscribed pins polling loop";
    {
        std::lock_guard<std::mutex> lock(subscription_mutex_);
        for (auto& pair : subscribed_pins_states) {
            // subscribed pins are checked for existence before being added to the set
            const auto initial = this->gpio_driver_->getValue(config[pair.first].pinNum);
            if (initial.has_value()) {
                pair.second = initial.value();
            }
        }
    }
    struct Notification {
        PinId pin_id;
        uint8_t state;
        std::vector<CallbackId> controllers;
    };
    while (!token.stop_requested()) {
        std::vector<Notification> to_notify;
        {
            // the RX thread (RxCallback) changes the subscriptions: look for the changes under the lock, but
            // transmit the callbacks outside of it (a slow receiver must not block (un)subscribing)
            std::lock_guard<std::mutex> lock(subscription_mutex_);
            for (auto& pair : subscribed_pins_states) {
                const auto read = this->gpio_driver_->getValue(config[pair.first].pinNum);
                if (!read.has_value()) {
                    continue;  // S-A6-02: failed read is not a state change, keep the last known state
                }
                const uint8_t state = read.value();
                if (state == pair.second) {
                    continue;
                }
                ara::log::LogDebug() << "subscribed pin ID: " << pair.first
                                     << " changed state to: " << static_cast<uint16_t>(state);
                pair.second = state;
                auto it = callbacks.find(pair.first);
                if (it != callbacks.end()) {
                    to_notify.push_back({pair.first, state, it->second});
                }
            }
        }
        for (const auto& notification : to_notify) {
            for (auto controller_id : notification.controllers) {
                srp::mw::gpio::GpioHdr hdr{srp::gpio::ACTION::CALLBACK, notification.pin_id, notification.state};
                auto buf = srp::data::Convert2Vector<srp::mw::gpio::GpioHdr>::Conv(hdr);
                std::string callback_path = CALLBACK_PATH_PREFIX + std::to_string(controller_id);
                auto res = this->sock_->Transmit(callback_path, 0, buf);
                if (!res.has_value()) {
                    ara::log::LogWarn() << "callback to controller ID: " << controller_id << " failed";
                }
            }
        }
        core::condition::wait_for(STATE_POLL_DELAY, token);
    }
}

// sock_ (unique_ptr) destroys the socket itself; destroying it by hand here made it die twice
GPIOMWService::~GPIOMWService() {}

std::chrono::milliseconds GPIOMWService::CheckPinsExpired() {
    auto allowed_sleep = std::chrono::milliseconds(1000);
    auto now = std::chrono::steady_clock::now();
    std::vector<uint8_t> pins_to_disable;
    {
        std::lock_guard<std::mutex> lock(pin_expire_mutex);
        for (auto it = pin_expire.begin(); it != pin_expire.end(); ) {
            if (it->second.infinite_active) {
                ++it;
                continue;
            }
            if (now < it->second.disable_tp) {
                auto can_sleep_for = std::chrono::duration_cast<
                            std::chrono::milliseconds>(it->second.disable_tp - now);
                allowed_sleep = std::min(allowed_sleep, can_sleep_for);
                ++it;
                continue;
            }

            const uint8_t pin_id = it->first;
            if (config.find(pin_id) == config.end()) {
                ++it;
                continue;
            }
            pins_to_disable.push_back(pin_id);
            it = pin_expire.erase(it);
        }
    }

    for (const uint8_t pin_id : pins_to_disable) {
        {
            std::lock_guard<std::mutex> lock(pin_expire_mutex);
            if (pin_expire.find(pin_id) != pin_expire.end()) {
                continue;
            }
        }
        auto pin_config = config.find(pin_id);
        if (pin_config == config.end()) {
            continue;
        }
        const auto disable_res = gpio_driver_->setValue(pin_config->second.pinNum, 0);
        if (disable_res != core::ErrorCode::kOk) {
            ara::log::LogWarn() << "Auto-disable failed for pin ID: " << pin_id;
        } else {
            ara::log::LogInfo() << "Auto-disabled pin ID: " << pin_id;
        }
        bool reactivated = false;
        {
            std::lock_guard<std::mutex> lock(pin_expire_mutex);
            reactivated = pin_expire.find(pin_id) != pin_expire.end();
        }
        if (reactivated) {
            gpio_driver_->setValue(pin_config->second.pinNum, 1);
        }
    }
    return allowed_sleep;
}

int GPIOMWService::Run(const std::stop_token& token) {
    ara::log::LogInfo() << "GPIOMWService::Run started";
    pin_expire_thread = std::jthread([this](const std::stop_token& token){
        while (!token.stop_requested()){
            auto allowed_sleep_time = CheckPinsExpired();
            allowed_sleep_time = std::max(allowed_sleep_time, kMin_auto_disable_sleep_ms);
            core::condition::wait_for(allowed_sleep_time, token);
        }
    });
    pin_did_ = std::make_unique<GpioMWDID>(this->did_instance, this->gpio_driver_, config);
    pin_did_->Offer();
    this->sock_->StartRXThread();
    PollSubscribedPinsLoop(token);
    ara::log::LogInfo() << "GPIOMWService::Run stopping";
    this->sock_->StopRXThread();
    this->pin_did_->StopOffer();
    ara::log::LogInfo() << "GPIOMWService::Run stopped cleanly";
    return core::ErrorCode::kOk;
}

int GPIOMWService::Initialize(const std::map<ara::core::StringView,
    ara::core::StringView> parms) {
    ara::log::LogInfo() << "GPIOMWService::Initialize started";
    this->Init(std::make_unique<com::soc::StreamIpcSocket>(),
            std::make_shared<core::gpio::GpioDriver>(std::make_unique<core::FileHandler>()));
    if (this->sock_->Init({SOCKET_PATH, 0, 0}) != core::ErrorCode::kOk) {
        ara::log::LogError() << "Initialize failed: cannot bind GPIO IPC socket";
        return core::ErrorCode::kInitializeError;
    }
    this->sock_->SetRXCallback(std::bind(&GPIOMWService::RxCallback, this, std::placeholders::_1,
            std::placeholders::_2, std::placeholders::_3));
    const std::string path = parms.at("app_path") + "etc/config.json";
    auto config_opt = ReadConfig(path);
    if (!config_opt.has_value()) {
        ara::log::LogError() << "Initialize failed: cannot read config from " << path;
        exit(1);
        return core::ErrorCode::kError;
    }
    config = config_opt.value();
    this->InitPins();
    ara::log::LogInfo() << "GPIOMWService::Initialize complete, configured pins: " << config.size();
    return 0;
}
std::optional<std::unordered_map<uint8_t, GpioConf>> GPIOMWService::ReadConfig(
      const std::string& path) const {
    auto parser_opt = core::json::JsonParser::Parser(path);
    if (!parser_opt.has_value()) {
        ara::log::LogError() << "ReadConfig failed: cannot parse json file " << path;
        return std::nullopt;
    }
    std::unordered_map<uint8_t, GpioConf> db;
    auto parser = parser_opt.value();
    auto gpio_opt = parser.GetArray<nlohmann::json>("gpio");
    if (!gpio_opt.has_value()) {
        ara::log::LogError() << "ReadConfig failed: missing 'gpio' array in " << path;
        return std::nullopt;
    }
    for (const auto & data : gpio_opt.value()) {
        auto parser_opt = core::json::JsonParser::Parser(data);
        if (!parser_opt.has_value()) {
            continue;
        }
        auto parser = parser_opt.value();

        auto pin_id_opt = parser.GetNumber<uint8_t>("id");
        auto pin_num_opt = parser.GetNumber<uint16_t>("num");
        auto str_direction_opt = parser.GetString("direction");
        if (!(pin_id_opt.has_value() && pin_num_opt.has_value() && str_direction_opt.has_value())) {
            continue;
        }
        auto direction = str_direction_opt.value() == "out" ?
                                    core::gpio::direction_t::OUT : core::gpio::direction_t::IN;
        db.insert({pin_id_opt.value(), {pin_num_opt.value(), direction}});
    }
    return db;
}

int GPIOMWService::InitPins() {
    auto res = 0;
    for (auto pin : this->config) {
        auto r = this->gpio_driver_->initializePin(pin.second.pinNum, pin.second.direction);
        if (r != 0) {
            ara::log::LogWarn() << "Cant Initialize pin with actuator_ID" << pin.first;
            res = r;
        } else {
            ara::log::LogDebug() << "Initialized pin actuator_ID: " << pin.first
                                 << ", pin num: " << pin.second.pinNum;
        }
    }
    return res;
}

}  // namespace mw
}  // namespace srp
