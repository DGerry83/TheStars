#pragma once

#include <chrono>

namespace TheStars
{
// Monotonic timestamp with explicit units: milliseconds relative to clock epoch.
using MonotonicTimestamp = std::chrono::duration<double, std::milli>;

class IClock
{
public:
    virtual ~IClock() = default;
    virtual MonotonicTimestamp Now() noexcept = 0;
};
} // namespace TheStars
