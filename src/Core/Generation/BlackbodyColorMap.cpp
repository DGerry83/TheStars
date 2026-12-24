#include "BlackbodyColorMap.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

namespace TheStars
{
namespace
{
Result<Color3> InvalidColor(std::string_view field, std::string_view message)
{
    Error error{ErrorCode::InvalidInput, std::string(message)};
    error.Field = std::string(field);
    return Result<Color3>::Failure(error);
}

float ClampChannel255(float value) noexcept
{
    return std::max(0.0F, std::min(255.0F, value));
}
}

Result<Color3> BlackbodyColorMap::FromTemperatureK(float temperatureK)
{
    if (!std::isfinite(temperatureK))
    {
        return InvalidColor("temperatureK", "Temperature must be finite.");
    }

    const float t = std::max(MinTemperatureK, std::min(MaxTemperatureK, temperatureK));
    const float tmp = t / 100.0F;

    float r = 255.0F;
    if (tmp > 66.0F)
    {
        r = ClampChannel255(329.698727446F * std::pow(tmp - 60.0F, -0.1332047592F));
    }

    float g = 0.0F;
    if (tmp <= 66.0F)
    {
        g = ClampChannel255(99.4708025861F * std::log(tmp) - 161.1195681661F);
    }
    else
    {
        g = ClampChannel255(288.1221695283F * std::pow(tmp - 60.0F, -0.0755148492F));
    }

    float b = 0.0F;
    if (tmp >= 66.0F)
    {
        b = 255.0F;
    }
    else if (tmp <= 19.0F)
    {
        b = 0.0F;
    }
    else
    {
        b = ClampChannel255(138.5177312231F * std::log(tmp - 10.0F) - 305.0447927307F);
    }

    return Result<Color3>::Success(Color3{r / 255.0F, g / 255.0F, b / 255.0F});
}
}
