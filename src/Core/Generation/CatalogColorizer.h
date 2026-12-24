#pragma once

#include "TheStars/Core/Color.h"
#include "TheStars/Core/Result.h"

#include <cstdint>

namespace TheStars
{
inline constexpr std::uint32_t kSaturationVariationChannel = 3U;

class CatalogColorizer
{
public:
    // Applies source white-referenced saturation with per-star C14 variation and [0, 1] clipping guards.
    // Finite slider values are clamped to the [0.5, 4.0] domain; non-finite inputs return InvalidInput failures.
    static Result<Color3> Apply(const Color3& baseColor, float sliderValue, std::uint32_t starIndex, std::uint32_t seed = 0U);
};
}
