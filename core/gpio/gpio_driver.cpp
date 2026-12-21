/**
 * @file gpio_driver.cpp
 * @author Mateusz Krajewski (matikrajek42@gmail.com)
 * @brief 
 * @version 0.1
 * @date 2024-11-07
 * 
 * @copyright Copyright (c) 2024
 * 
 */

#include <fstream>
#include <mutex>  // NOLINT
#include <optional>
#include <string>
#include <utility>
#include "gpio_driver.hpp"
#include "ara/log/log.h"
namespace srp {
namespace core {
namespace gpio {

namespace {
    constexpr std::string kGpioPath = "/sys/class/gpio";
}

GpioDriver::GpioDriver(std::unique_ptr<IFileHandler> file): file_(std::move(file))
, gpio_logger_{ara::log::LoggingMenager::GetInstance()->CreateLogger("gpio", "", ara::log::LogLevel::kInfo)}
{}

GpioDriver::~GpioDriver() {}

std::unique_lock<std::mutex> GpioDriver::maybeLock(bool use_lock) {
    if (use_lock) {
        return std::unique_lock<std::mutex>(file_mutex_);
    }
    return std::unique_lock<std::mutex>(file_mutex_, std::defer_lock);
}

core::ErrorCode GpioDriver::unregisterPin(const uint16_t& pinNumber, bool use_lock) {
    auto lock = maybeLock(use_lock);
    if (!file_->open(kGpioPath + "/unexport", FileMode::WRITE)) {
        return core::ErrorCode::kConnectionError;
    }
    if (!file_->write(std::to_string(pinNumber))) {
        return core::ErrorCode::kError;
    }
    file_->close();
    return core::ErrorCode::kOk;
}

core::ErrorCode GpioDriver::initializePin(const uint16_t& pinNumber, const direction_t& direction,
                                          bool use_lock) {
    auto lock = maybeLock(use_lock);
    const bool exported = file_->open(kGpioPath + "/export", FileMode::WRITE) &&
                          file_->write(std::to_string(pinNumber));
    file_->close();
    if (exported) {
        // first configuration of the pin: as before
        if (this->setDirection(pinNumber, direction, false) != core::ErrorCode::kOk) {
            return core::ErrorCode::kError;
        }
        return core::ErrorCode::kOk;
    }
    // S-A6-04: a failed export is not fatal - the pin is typically already exported (EBUSY, e.g. after a restart of
    // the service; nothing unexports pins). Its state must survive that restart: writing "out" to the direction of
    // an input drives it low, so an output that is already an output is left alone and an input becomes an output
    // with its current value ("high"/"low" set direction and level together, without a low glitch).
    const auto read_text = [this, pinNumber](const std::string& endpoint) -> std::optional<std::string> {
        if (!file_->open(getEndpointPath(pinNumber, endpoint), FileMode::READ)) {
            return std::nullopt;
        }
        auto text = file_->read();
        file_->close();
        if (!text.has_value()) {
            return std::nullopt;
        }
        const auto end = text->find_last_not_of(" \t\r\n");
        return end == std::string::npos ? std::string() : text->substr(0, end + 1);
    };
    const auto current = read_text("direction");
    if (direction == direction_t::IN) {
        if (current == "in") {
            return core::ErrorCode::kOk;
        }
        return this->setDirection(pinNumber, direction, false) == core::ErrorCode::kOk ? core::ErrorCode::kOk
                                                                                       : core::ErrorCode::kError;
    }
    if (current == "out") {
        return core::ErrorCode::kOk;  // keep the level the output already has
    }
    const auto level = read_text("value");
    if (!level.has_value() || (*level != "0" && *level != "1")) {
        return core::ErrorCode::kError;  // the level to preserve is unknown: do not touch the pin
    }
    const bool ok = file_->open(getEndpointPath(pinNumber, "direction"), FileMode::WRITE) &&
                    file_->write(*level == "1" ? "high" : "low");
    file_->close();
    return ok ? core::ErrorCode::kOk : core::ErrorCode::kError;
}


std::string GpioDriver::getEndpointPath(const uint16_t& pinNumber, const std::string& endpoint) {
    return kGpioPath + "/gpio" + std::to_string(pinNumber) + "/" + endpoint;
}

core::ErrorCode GpioDriver::setValue(const uint16_t& pinNumber , const uint8_t& value,
                                     bool use_lock) {
    auto lock = maybeLock(use_lock);
    if (!file_->open(this->getEndpointPath(pinNumber, "value"), FileMode::WRITE)) {
        return core::ErrorCode::kError;
    }
    bool result = file_->write(std::to_string(value), false);
    file_->close();
    return result ? core::ErrorCode::kOk : core::ErrorCode::kError;
}

core::ErrorCode GpioDriver::setDirection(const uint16_t& pinNumber , const direction_t& direction,
                                         bool use_lock) {
    auto lock = maybeLock(use_lock);
    if (!file_->open(this->getEndpointPath(pinNumber, "direction"), FileMode::WRITE)) {
        return core::ErrorCode::kError;
    }
    if (!file_->write((direction == direction_t::IN ? "in" : "out"))) {
        return core::ErrorCode::kError;
    }
    file_->close();
    return ErrorCode::kOk;
}

std::optional<uint8_t> GpioDriver::getValue(const uint16_t& pinNumber, bool use_lock) {
    auto lock = maybeLock(use_lock);
    if (!file_->open(this->getEndpointPath(pinNumber, "value"), FileMode::READ)) {
        return std::nullopt;
    }
    auto val = file_->read();
    file_->close();
    if (!val.has_value()) {
        return std::nullopt;
    }
    return static_cast<uint8_t>(atoi(val.value().c_str()));
}

direction_t GpioDriver::getDirection(const uint16_t& pinNumber, bool use_lock) {
    auto lock = maybeLock(use_lock);
    if (!file_->open(this->getEndpointPath(pinNumber, "direction"), FileMode::READ)) {
        return direction_t::ERROR;
    }
    auto val = file_->read();
    file_->close();
    if (!val.has_value()) {
        return direction_t::ERROR;
    }
    return static_cast<direction_t>(atoi(val.value().c_str()));
}

}  // namespace gpio
}  // namespace core
}  // namespace srp
