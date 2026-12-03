/**
 * @file service.hpp
 * @author Mateusz Krajewski (matikrajek42@gmail.com)
 * @brief 
 * @version 0.1
 * @date 2024-10-29
 * 
 * @copyright Copyright (c) 2024
 * 
 */
#ifndef APPS_EC_PRIMER_SERVICE_SERVICE_HPP_
#define APPS_EC_PRIMER_SERVICE_SERVICE_HPP_

#include <memory>
#include <utility>
#include <vector>
#include "srp/apps/PrimerServiceSkeleton.h"
#include "apps/ec/primer_service/controller/primer_controller.hpp"

namespace srp {
namespace apps {

class MyPrimerServiceSkeleton: public PrimerServiceSkeleton {
 private:
    std::shared_ptr<primer::PrimerController> controller_;
 public:
  MyPrimerServiceSkeleton(const ara::core::InstanceSpecifier& instance,
        std::shared_ptr<primer::PrimerController> controller):
                PrimerServiceSkeleton{instance}, controller_(controller) {
  }
 protected:
  ara::core::Result<bool> StartPrime() override {
    return ara::core::Result<bool>(controller_->EnablePrimer());
  }
  ara::core::Result<bool> ClearFired() override {
    return ara::core::Result<bool>(controller_->ClearFired());
  }
};
}  // namespace apps
}  // namespace srp

#endif  // APPS_EC_PRIMER_SERVICE_SERVICE_HPP_
