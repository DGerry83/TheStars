#pragma once

#include "TheStars/Core/Color.h"
#include "TheStars/Core/Result.h"

namespace TheStars
{
class BlackbodyColorMap
{
public:
    static constexpr float MinTemperatureK = 1000.0F;
    static constexpr float MaxTemperatureK = 40000.0F;

    // Tanner Helland RGB in [0, 1] without extra gamma curve; finite temperatures clamped to [1000, 40000] K.
    static Result<Color3> FromTemperatureK(float temperatureK);
};
}
