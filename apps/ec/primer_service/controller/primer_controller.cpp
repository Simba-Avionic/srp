/**
 * @file primer_controller.cpp
 * @author Mateusz Krajewski (matikrajek42@gmail.com)
 * @brief 
 * @version 0.1
 * @date 2024-10-30
 * 
 * @copyright Copyright (c) 2024
 * 
 */


#include <algorithm>
#include <string>
#include <vector>
#include <utility>
#include <memory>

#include "mw/gpio_server/controller/gpio_controller.hpp"
#include "core/common/error_code.h"
#include "ara/log/log.h"
#include "core/common/condition.h"
#include "core/json/json_parser.h"
#include "apps/ec/primer_service/controller/primer_controller.hpp"

namespace srp {
namespace primer {

namespace {
  static constexpr uint8_t kIgniter_pin_id = 13;
  static constexpr uint16_t kIgniter_active_time = 2500;
  static constexpr uint8_t kPrimer_on = 1;
  static constexpr uint8_t kPrimer_off = 0;
  static constexpr bool kRequire_primer_veryfication = true;
  static constexpr auto kIgniter_measureme_adc_channel = 3;
  static constexpr auto kIgniter_measurement_adc_samples = 5;
  static constexpr auto kIgniter_connected_treshold_mV = 1500;
  // F-05: a single failed ADC read does not change the state, this many consecutive ones do (-> kUNKNOWN)
  static constexpr uint8_t kMax_consecutive_read_errors = 3;

const std::string PrimerStateToString(const PrimerState_t state) {
    switch (state) {
        case PrimerState_t::kUNKNOWN:
            return "UNKNOWN";
        case PrimerState_t::kNOT_CONNECTED:
            return "NOT_CONNECTED";
        case PrimerState_t::kCONNECTED:
            return "CONNECTED";
        case PrimerState_t::kSHORT_CIRCUIT:
            return "SHORT_CIRCUIT";
        case PrimerState_t::kFIRED:
            return "FIRED";
        default:
            return "INVALID";
    }
}
}  // namespace

PrimerController::PrimerController():
            gpio_(std::make_unique<com::soc::StreamIpcSocket>()),
            prim_logger{ara::log::LoggingMenager::GetInstance()->CreateLogger(
          "CTRL", "", ara::log::LogLevel::kWarn)} {
    prim_logger.LogInfo() << "PrimerController initialized";
    // defaults until Initialize() reads config.json (an empty pin list would "fire" without lighting anything)
    config_ = PrimerConfig{{kIgniter_pin_id}, kIgniter_active_time};
}

void PrimerController::VerifyPrimerConection() {
    if (!kRequire_primer_veryfication) {
        return;
    }
    auto verify_required = [this]() {
        auto primer_state = primerState.load();
        return (primer_state == PrimerState_t::kUNKNOWN || primer_state == PrimerState_t::kNOT_CONNECTED ||
            primer_state == PrimerState_t::kCONNECTED || primer_state == PrimerState_t::kSHORT_CIRCUIT);
    };
    if (!verify_required()) {
        return;
    }
    auto voltage = adc_.GetAdcVoltage(kIgniter_measureme_adc_channel);
    if (!voltage.has_value()) {
        const auto errors = static_cast<uint8_t>(std::min<int>(consecutive_read_errors_.load() + 1,
                                                               kMax_consecutive_read_errors));
        consecutive_read_errors_.store(errors);
        prim_logger.LogWarn() << "Primer ADC read failed (" << static_cast<int>(errors) << " in a row)";
        if (errors >= kMax_consecutive_read_errors && primerState.load() != PrimerState_t::kUNKNOWN) {
            prim_logger.LogError() << "Primer state changed from " << PrimerStateToString(primerState.load())
                                   << " to UNKNOWN (" << static_cast<int>(kMax_consecutive_read_errors)
                                   << " consecutive ADC read errors)";
            primerState.store(PrimerState_t::kUNKNOWN);
        }
        return;
    }
    consecutive_read_errors_.store(0);
    const auto previous_state = primerState.load();
    auto next_state = previous_state;
    if (voltage.value() >= kIgniter_connected_treshold_mV / 1000.0f) {
        next_state = PrimerState_t::kCONNECTED;
    } else {
        next_state = PrimerState_t::kNOT_CONNECTED;
    }

    primerState.store(next_state);
    if (previous_state != next_state) {
        prim_logger.LogInfo() << "Primer state changed from " << PrimerStateToString(previous_state)
                              << " to " << PrimerStateToString(next_state)
                              << " (ADC voltage: " << voltage.value() * 1000.0f << " mV)";
    }
}

PrimerConfig PrimerController::ParseConfig(const std::optional<core::json::JsonParser>& parser) {
    PrimerConfig cfg{{kIgniter_pin_id}, kIgniter_active_time};
    if (!parser.has_value()) {
        ara::log::LogWarn() << "PrimerController: config not available, using defaults (pin 13, 2500 ms)";
        return cfg;
    }
    auto primer = parser->GetObject("primer");
    if (!primer.has_value()) {
        ara::log::LogWarn() << "PrimerController: no primer section in config, using defaults (pin 13, 2500 ms)";
        return cfg;
    }
    auto ids = primer->GetArray<int>("primer_ids");
    bool ids_ok = ids.has_value() && !ids->empty();
    if (ids_ok) {
        for (const int id : ids.value()) {
            if (id < 0 || id > 255) {
                ids_ok = false;
            }
        }
    }
    if (ids_ok) {
        cfg.pins.clear();
        for (const int id : ids.value()) {
            cfg.pins.push_back(static_cast<uint8_t>(id));
        }
    } else {
        ara::log::LogWarn() << "PrimerController: invalid or missing primer_ids, using default pin 13";
    }
    auto time = primer->GetNumber<int>("active_time");
    if (time.has_value() && time.value() > 0 && time.value() <= 65535) {
        cfg.active_time_ms = static_cast<uint16_t>(time.value());
    } else {
        ara::log::LogWarn() << "PrimerController: invalid or missing active_time, using default 2500 ms";
    }
    return cfg;
}

void PrimerController::Initialize(const std::string& app_path) {
    prim_logger.LogInfo() << "Initializing PrimerController";
    if (app_path.empty()) {
        this->config_ = ParseConfig(std::nullopt);
    } else {
        this->config_ = ParseConfig(core::json::JsonParser::Parser(app_path + "etc/config.json"));
    }
    this->primerState = PrimerState_t::kUNKNOWN;
    auto i2c = std::make_unique<srp::i2c::I2CController>();
    i2c->Init(std::make_unique<com::soc::StreamIpcSocket>());
    Initialize(std::move(i2c));
}

void PrimerController::Initialize(std::unique_ptr<i2c::II2CController> i2c) {
    prim_logger.LogInfo() << "Initializing PrimerController";
    this->primerState = PrimerState_t::kUNKNOWN;
    this->consecutive_read_errors_ = 0;
    this->adc_.Init(std::move(i2c));
    prim_logger.LogInfo() << "PrimerController initialization complete";
}

bool PrimerController::DisablePrimer() {
    if (primerState != PrimerState_t::kFIRED) {
        prim_logger.LogWarn() << "DisablePrimer rejected: primer is in state "
                              << PrimerStateToString(primerState.load());
        return false;
    }
    bool ok = true;
    for (const auto pin : config_.pins) {
        if (this->gpio_.SetPinValue(pin, kPrimer_off, 0) != core::ErrorCode::kOk) {
            prim_logger.LogError() << "Failed to disable primer pin " << static_cast<int>(pin);
            ok = false;
        }
    }
    if (!ok) {
        return false;
    }
    prim_logger.LogInfo() << "Primer output disabled";
    return true;
}

bool PrimerController::ClearFired() {
    std::lock_guard<std::mutex> lock(fire_mutex_);
    if (primerState != PrimerState_t::kFIRED) {
        prim_logger.LogDebug() << "ClearFired: nothing to clear, state is "
                               << PrimerStateToString(primerState.load());
        return true;
    }
    if (std::chrono::steady_clock::now() < fire_pulse_end_) {
        prim_logger.LogWarn() << "ClearFired rejected: igniter pulse still in progress";
        return false;
    }
    primerState = PrimerState_t::kUNKNOWN;  // continuity is re-measured by VerifyPrimerConection()
    prim_logger.LogInfo() << "FIRED state cleared";
    return true;
}

bool PrimerController::EnablePrimer(const bool auto_disable, PrimerFireResult_t* result) {
    PrimerFireResult_t unused_result;
    PrimerFireResult_t& res = (result != nullptr) ? *result : unused_result;
    res = PrimerFireResult_t::kRejected;
    prim_logger.LogInfo() << "EnablePrimer request received (auto_disable=" << auto_disable << ")";
    std::lock_guard<std::mutex> lock(fire_mutex_);
    if (primerState == PrimerState_t::kFIRED) {
        prim_logger.LogWarn() << "EnablePrimer rejected: primer already fired";
        return false;
    }
    if (kRequire_primer_veryfication && primerState != PrimerState_t::kCONNECTED) {
        prim_logger.LogWarn() << "EnablePrimer rejected: primer verification enabled and state is "
                              << PrimerStateToString(primerState.load());
        return false;
    }
    if (config_.pins.empty()) {
        prim_logger.LogError() << "EnablePrimer rejected: no primer pin configured";
        return false;
    }
    const auto shot_start = std::chrono::steady_clock::now();
    for (const auto pin : config_.pins) {
        if (this->gpio_.SetPinValue(pin, kPrimer_on, config_.active_time_ms) != core::ErrorCode::kOk) {
            prim_logger.LogError() << "Failed to enable primer pin " << static_cast<int>(pin);
            res = PrimerFireResult_t::kGpioError;
            return false;
        }
    }
    fire_pulse_end_ = shot_start + std::chrono::milliseconds(config_.active_time_ms);
    primerState = PrimerState_t::kFIRED;
    res = PrimerFireResult_t::kFired;
    prim_logger.LogInfo() << "Primer fired (active_time_ms=" << config_.active_time_ms << ")";
    return true;
}
PrimerState_t PrimerController::GetPrimerState() const noexcept {
    return primerState;
}

}  // namespace primer
}  // namespace srp

