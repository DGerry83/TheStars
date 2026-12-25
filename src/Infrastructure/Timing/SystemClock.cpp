#include "Infrastructure/Timing/SystemClock.h"

#include <chrono>

namespace TheStars
{
MonotonicTimestamp SystemClock::Now() noexcept
{
    return std::chrono::duration_cast<MonotonicTimestamp>(
        std::chrono::steady_clock::now().time_since_epoch());
}
} // namespace TheStars
