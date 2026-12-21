/**
 * @file handler_guard.h
 * @brief Thread-safe holder of a service handler shared between SOME/IP find
 *        callbacks (writer) and the RX/heartbeat threads (readers).
 *
 * @copyright Copyright (c) 2026
 */
#ifndef APPS_EC_RADIO_SERVICE_HANDLER_GUARD_H_
#define APPS_EC_RADIO_SERVICE_HANDLER_GUARD_H_
#include <memory>
#include <mutex>  // NOLINT
#include <utility>

namespace srp {
namespace apps {
namespace radio {

/// Mutex-protected std::shared_ptr<T>. Get() returns a copy (snapshot), so the
/// pointee stays alive for the caller even if Set() runs concurrently.
template <typename T>
class GuardedHandler {
 public:
  GuardedHandler() = default;
  GuardedHandler(const GuardedHandler&) = delete;
  GuardedHandler& operator=(const GuardedHandler&) = delete;

  void Set(std::shared_ptr<T> handler) {
    std::lock_guard<std::mutex> lock(mutex_);
    handler_ = std::move(handler);
  }

  std::shared_ptr<T> Get() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return handler_;
  }

 private:
  mutable std::mutex mutex_;
  std::shared_ptr<T> handler_;
};

}  // namespace radio
}  // namespace apps
}  // namespace srp

#endif  // APPS_EC_RADIO_SERVICE_HANDLER_GUARD_H_
