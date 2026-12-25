# Clock (`core/clock`)

Statyczna, header-only nakładka (`BasicTimerDriver<ClockT>`, alias `TimerDriver = BasicTimerDriver<Clock>`) na `std::chrono::steady_clock` — bez instancji i bez `Init()`. Wstrzykiwanie zegara przez parametr szablonu `ClockT` pozwala testować logikę czasu deterministycznie (np. z `FakeClock`).

## API (`srp::core::clock`)

- Aliasy: `Clock`, `TimePoint`, `Duration`, `Milliseconds`, `Microseconds`, `Seconds`, `TimerDriver`.
- `TimerDriver::Now()` — bieżący `TimePoint`.
- `TimerDriver::ElapsedSince(start)` — czas od `start` (zclampowany do `Duration::zero()` dla `start` w przyszłości).
- `TimerDriver::HasElapsed(start, timeout)` — sprawdza, czy minęło co najmniej `timeout`.
- `TimerDriver::DeadlineFromNow(timeout)` — wyznacza deadline z saturacją do `TimePoint::max()` i zabezpieczeniem dla `timeout <= 0`.
- `TimerDriver::IsExpired(deadline)` / `Remaining(deadline)` / `RemainingMs(deadline)` (zwraca `Milliseconds`, zaokrąglone w górę przez `std::chrono::ceil`) — obsługa deadline'ów.
- `TimerDriver::WaitRemaining(start, period, stop_token)` — dosypia brakujący czas w pętli okresowej.

## Przykład użycia

```cpp
#include "core/clock/timer_driver.hpp"

using srp::core::clock::Milliseconds;
using srp::core::clock::TimerDriver;

while (!token.stop_requested()) {
  const auto start = TimerDriver::Now();
  // ...
  const auto elapsed_ms = std::chrono::duration_cast<Milliseconds>(
      TimerDriver::ElapsedSince(start)).count();
  ara::log::LogDebug() << "loop taken: " << elapsed_ms << "ms";
  TimerDriver::WaitRemaining(start, delay, token);
}
```

## BUILD

- `//core/clock:clock`
