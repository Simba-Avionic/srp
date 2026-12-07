# Clock (`core/clock`)

Statyczna nakładka (`TimerDriver`) na `std::chrono::steady_clock` — bez instancji i bez `Init()`.

## API (`srp::core::clock`)

- Aliasy: `Clock`, `TimePoint`, `Duration`, `Milliseconds`, `Microseconds`, `Seconds`.
- `TimerDriver::Now()` — bieżący `TimePoint`.
- `TimerDriver::ElapsedSince(start)` / `TimerDriver::ElapsedMsSince(start)` — czas od `start`.
- `TimerDriver::HasElapsed(start, timeout)` — sprawdza, czy minęło co najmniej `timeout`.
- `TimerDriver::DeadlineFromNow(timeout)` / `IsExpired(deadline)` / `Remaining(deadline)` / `RemainingMs(deadline)` — obsługa deadline'ów.
- `TimerDriver::WaitRemaining(start, period, stop_token)` — dosypia brakujący czas w pętli okresowej.

## Przykład użycia

```cpp
#include "core/clock/timer_driver.hpp"

using srp::core::clock::TimerDriver;

while (!token.stop_requested()) {
  const auto start = TimerDriver::Now();
  // ...
  ara::log::LogDebug() << "loop taken: " << TimerDriver::ElapsedMsSince(start) << "ms";
  TimerDriver::WaitRemaining(start, delay, token);
}
```

## BUILD

- `//core/clock:clock`
