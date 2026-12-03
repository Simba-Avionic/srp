/**
 * @file wait_queue.h
 * @author Bartosz Snieg (snieg45@gmail.com)
 * @brief
 * @version 0.1
 * @date 2024-02-08
 *
 * @copyright Copyright (c) 2024
 *
 */
#ifndef CORE_COMMON_WAIT_QUEUE_H_
#define CORE_COMMON_WAIT_QUEUE_H_
#include <condition_variable>  // NOLINT
#include <mutex>               // NOLINT
#include <optional>
#include <queue>
#include <stop_token>  // NOLINT
#include <utility>
namespace srp {
namespace core {
template <typename T, uint16_t maxsize = 0>
class WaitQueue final {
 private:
  // m guards q in every method; the predicate is checked and the wait entered under the same mutex, so a Push
  // can not slip in between (no lost wake-up). condition_variable_any wakes the wait on stop_requested() itself.
  mutable std::mutex m;
  std::queue<T> q{};
  std::condition_variable_any cv;

 public:
  WaitQueue(/* args */) = default;
  WaitQueue(const WaitQueue&) = delete;
  WaitQueue(const WaitQueue&&) = delete;
  ~WaitQueue() = default;
  bool IsEmpty() const {
    std::lock_guard<std::mutex> guard(m);
    return q.empty();
  }
  bool Push(T obj) {
    bool flag = true;
    {
      std::lock_guard<std::mutex> guard(m);
      if (static_cast<uint16_t>(q.size()) >= maxsize && maxsize != 0) {
        q.pop();
        flag = false;
      }
      q.push(std::move(obj));
    }
    cv.notify_one();
    return flag;
  }
  std::optional<T> Get(const std::stop_token& stoken) noexcept {
    std::unique_lock lk(m);
    if (!cv.wait(lk, stoken, [this] { return !q.empty(); })) {
      return std::nullopt;
    }
    auto o = q.front();
    q.pop();
    return o;
  }
  std::optional<T> GetWithoutRemove(const std::stop_token& stoken) noexcept {
    std::unique_lock lk(m);
    if (!cv.wait(lk, stoken, [this] { return !q.empty(); })) {
      return std::nullopt;
    }
    return q.front();
  }

  T Get() noexcept {
    std::unique_lock lk(m);
    cv.wait(lk, [this] { return !q.empty(); });
    auto o = q.front();
    q.pop();
    return o;
  }
  T GetWithoutRemove() noexcept {
    std::unique_lock lk(m);
    cv.wait(lk, [this] { return !q.empty(); });
    return q.front();
  }

  void Remove() {
    std::lock_guard<std::mutex> guard(m);
    q.pop();
  }
};
}  // namespace core
}  // namespace srp
#endif  // CORE_COMMON_WAIT_QUEUE_H_"
