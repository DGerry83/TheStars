#pragma once

#include "Application/Performance/IClock.h"

namespace TheStars
{
// Stateless monotonic clock adapter backed by std::chrono::steady_clock.
class SystemClock final : public IClock
{
public:
    MonotonicTimestamp Now() noexcept override;
};
} // namespace TheStars
