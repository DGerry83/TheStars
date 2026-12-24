#pragma once

#include <cstdint>

namespace TheStars
{
std::uint32_t HashUInt32(std::uint32_t value) noexcept;
std::uint32_t HashCombine(std::uint32_t seed, std::uint32_t value) noexcept;
std::uint32_t Hash2D(std::int32_t x, std::int32_t y, std::uint32_t seed) noexcept;
std::uint32_t Hash3D(std::int32_t x, std::int32_t y, std::int32_t z, std::uint32_t seed) noexcept;
std::uint32_t HashIndex(std::uint32_t index, std::uint32_t channel, std::uint32_t seed) noexcept;
// Uses the same closed [0, 1] uint32-to-float rule as PcgStream::NextFloat.
float HashToUnitFloat(std::uint32_t hash) noexcept;
}
