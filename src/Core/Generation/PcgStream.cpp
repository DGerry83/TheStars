#include "PcgStream.h"

namespace TheStars
{
static_assert(sizeof(std::uint32_t) == 4);

PcgStream::PcgStream(std::uint32_t seed) noexcept
    : state_(seed * 0x9E3779B9U)
{
}

std::uint32_t PcgStream::NextUInt32() noexcept
{
    state_ = state_ * 747796405U + 2891336453U;
    std::uint32_t word = ((state_ >> ((state_ >> 28U) + 4U)) ^ state_) * 277803737U;
    word = (word >> 22U) ^ word;
    return word;
}

std::uint64_t PcgStream::NextUInt64() noexcept
{
    const std::uint64_t high = static_cast<std::uint64_t>(NextUInt32());
    const std::uint64_t low = static_cast<std::uint64_t>(NextUInt32());
    return (high << 32U) | low;
}

float PcgStream::NextFloat() noexcept
{
    return static_cast<float>(NextUInt32()) / 4294967295.0F;
}
}
