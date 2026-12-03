/**
 * @file rocket_state.cpp
 * @author Mateusz Krajewski (matikrajek42@gmail.com)
 * @brief 
 * @version 0.1
 * @date 2026-02-28
 * 
 * @copyright Copyright (c) 2026
 * 
 */
#include "core/rocket_machine_state/rocket_state.hpp"
#include <unordered_map>
#include <algorithm>
#include <vector>
#include <string>
#include "ara/log/log.h"

namespace srp {
namespace core {
namespace rocketState {

namespace {
    static const std::unordered_map<RocketState_t, std::vector<RocketState_t>> allowed_transitions = {
        {RocketState_t::INIT,                     {RocketState_t::DISARM, RocketState_t::ABORT}},
        {RocketState_t::DISARM,                   {RocketState_t::ARM, RocketState_t::CONNECTION_LOST}},
        {RocketState_t::ARM,                      {RocketState_t::LAUNCH, RocketState_t::ABORT,
                                                    RocketState_t::DISARM, RocketState_t::CONNECTION_LOST}},
        {RocketState_t::ABORT,                    {RocketState_t::DISARM}},
        {RocketState_t::LAUNCH,                   {RocketState_t::FLIGHT}},
        // FLIGHT->ARM tylko debug na testach statycznych (hamownia); ABORT z LAUNCH/FLIGHT jest odrzucany (F-02)
        {RocketState_t::FLIGHT,                   {RocketState_t::APOGEE, RocketState_t::ARM}},
        {RocketState_t::APOGEE,                   {RocketState_t::FIRST_PARACHUTE}},
        {RocketState_t::FIRST_PARACHUTE,          {RocketState_t::SECOND_PARACHUTE}},
        {RocketState_t::SECOND_PARACHUTE,         {RocketState_t::DROP}},
        {RocketState_t::DROP,                     {RocketState_t::TOUCHDOWN}},
        {RocketState_t::CONNECTION_LOST,          {RocketState_t::DISARM, RocketState_t::ABORT}}
    };
// S-A4-02: transitions allowed only through RevertLaunchToArm() (failed ignition), never through SetState()
static const std::unordered_map<RocketState_t, std::vector<RocketState_t>> launch_fallback_transitions = {
    {RocketState_t::LAUNCH,                   {RocketState_t::ARM}}
};

bool Contains(const std::unordered_map<RocketState_t, std::vector<RocketState_t>>& transitions,
              const RocketState_t actual_state, const RocketState_t req_state) {
    auto it = transitions.find(actual_state);
    if (it == transitions.end()) {
        return false;
    }
    return std::find(it->second.begin(), it->second.end(), req_state) != it->second.end();
}
}  // namespace

void RocketStateController::RegisterCallback(RocketState_t state, StateCallback cb) {
    std::lock_guard<std::mutex> lock(mtx_);
    callbacks_[state] = cb;
}

std::shared_ptr<RocketStateController> RocketStateController::GetInstance() {
    static std::shared_ptr<RocketStateController> instance = std::make_shared<RocketStateController>();
    return instance;
}

RocketStateController::RocketStateController():
    actual_state{RocketState_t::INIT},
    prev_state{RocketState_t::INIT},
    logger_(ara::log::LoggingMenager::GetInstance()->CreateLogger(
        "rstm", "", ara::log::LogLevel::kWarn)) {
    RegisterOnStateChangeCallback([](RocketState_t new_state) {
    });
    RegisterRequirementsCallback([](RocketState_t new_state) {
        return true;
    });
}

bool RocketStateController::TransitionAllowed(const RocketState_t actual_state, const RocketState_t req_state) {
    return Contains(allowed_transitions, actual_state, req_state);
}

void RocketStateController::RegisterOnStateChangeCallback(OnStateChangeCallback cb) {
    std::lock_guard<std::mutex> lock(mtx_);
    on_change_callback_ = cb;
}

RocketState_t RocketStateController::GetState() {
    std::lock_guard<std::mutex> lock_(mtx_);
    return actual_state;
}

void RocketStateController::RegisterRequirementsCallback(ChangeRequestCallback cb) {
    std::lock_guard<std::mutex> lock(mtx_);
    requirements_callback_ = cb;
}

bool RocketStateController::SetState(const RocketState_t state) {
    return ChangeState(state, false);
}

bool RocketStateController::RevertLaunchToArm() {
    return ChangeState(RocketState_t::ARM, true);
}

bool RocketStateController::ChangeState(const RocketState_t state, const bool launch_fallback) {
    StateCallback state_cb;
    OnStateChangeCallback change_cb;
    {
        std::lock_guard<std::mutex> lock_(mtx_);
        if (state == actual_state) {
            logger_.LogInfo() << "Requested change to same state: " << core::rocketState::to_string(state);
            return false;
        }
        const bool allowed = launch_fallback ? Contains(launch_fallback_transitions, this->actual_state, state)
                                             : TransitionAllowed(this->actual_state, state);
        if (!allowed) {
            logger_.LogWarn() << "Transition from: " << core::rocketState::to_string(actual_state) <<
                                " To state: " << core::rocketState::to_string(state) << " rejected";
            return false;
        }
        if (!requirements_callback_(state)) {
            logger_.LogWarn() << "Requirements were not met to change state";
            return false;
        }

        this->prev_state = actual_state;
        this->actual_state = state;

        // F-04: the callbacks (blocking IPC in the apps) run after the lock is released, on copies, so GetState()
        // and SetState() (e.g. ABORT) from other threads, or from inside a callback, are not blocked/deadlocked.
        const auto it = callbacks_.find(state);
        if (it != callbacks_.end()) {
            state_cb = it->second;
        }
        change_cb = on_change_callback_;
    }

    if (state_cb) {
        state_cb();
    }
    // the publication always carries the state current at this moment: with two concurrent SetState calls the
    // older one may finish last, and a stale value would be the last one published
    change_cb(GetState());
    return true;
}

}  // namespace rocketState
}  // namespace core
}  // namespace srp
