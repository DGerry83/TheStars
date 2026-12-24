#pragma once

#include <cstdint>

namespace TheStars
{
// 32-bit PCG RXS-M-XS stream for algorithm version 1. Seeding rule: state = seed * 0x9E3779B9U (uint32 wrap).
class PcgStream
{
public:
    explicit PcgStream(std::uint32_t seed = 0U) noexcept;

    std::uint32_t NextUInt32() noexcept;
    std::uint64_t NextUInt64() noexcept;
    // Returns floats in closed [0, 1] via static_cast<float>(value) / 4294967295.0F (1.0F is reachable).
    float NextFloat() noexcept;

private:
    std::uint32_t state_ = 0U;
};
}
