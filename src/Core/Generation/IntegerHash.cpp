#include "IntegerHash.h"

namespace TheStars
{
namespace
{
std::uint32_t Permute(std::uint32_t value) noexcept
{
    std::uint32_t word = ((value >> ((value >> 28U) + 4U)) ^ value) * 277803737U;
    return (word >> 22U) ^ word;
}
}

std::uint32_t HashUInt32(std::uint32_t value) noexcept
{
    return Permute(value);
}

std::uint32_t HashCombine(std::uint32_t seed, std::uint32_t value) noexcept
{
    return HashUInt32(value + seed * 747796405U + 2891336453U);
}

std::uint32_t Hash2D(std::int32_t x, std::int32_t y, std::uint32_t seed) noexcept
{
    return HashCombine(HashCombine(seed, static_cast<std::uint32_t>(x)), static_cast<std::uint32_t>(y));
}

std::uint32_t Hash3D(std::int32_t x, std::int32_t y, std::int32_t z, std::uint32_t seed) noexcept
{
    return HashCombine(Hash2D(x, y, seed), static_cast<std::uint32_t>(z));
}

std::uint32_t HashIndex(std::uint32_t index, std::uint32_t channel, std::uint32_t seed) noexcept
{
    return HashCombine(HashCombine(seed, index), channel);
}

float HashToUnitFloat(std::uint32_t hash) noexcept
{
    return static_cast<float>(hash) / 4294967295.0F;
}
}
