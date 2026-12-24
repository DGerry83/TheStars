#include "CatalogColorizer.h"

#include "IntegerHash.h"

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

float Clamp01(float value) noexcept
{
    return std::max(0.0F, std::min(1.0F, value));
}
}

Result<Color3> CatalogColorizer::Apply(const Color3& baseColor, float sliderValue, std::uint32_t starIndex, std::uint32_t seed)
{
    if (!baseColor.IsFinite())
    {
        return InvalidColor("baseColor", "Base color components must be finite.");
    }
    if (!std::isfinite(sliderValue))
    {
        return InvalidColor("sliderValue", "Saturation slider value must be finite.");
    }

    const float variationHash = HashToUnitFloat(HashIndex(starIndex, kSaturationVariationChannel, seed));

    float maxT = 100.0F;
    if (baseColor.R < 0.999F)
    {
        maxT = std::min(maxT, 1.0F / (1.0F - baseColor.R));
    }
    if (baseColor.G < 0.999F)
    {
        maxT = std::min(maxT, 1.0F / (1.0F - baseColor.G));
    }
    if (baseColor.B < 0.999F)
    {
        maxT = std::min(maxT, 1.0F / (1.0F - baseColor.B));
    }
    maxT = std::min(maxT, 10.0F);
    maxT *= (0.85F + variationHash * 0.3F);
    maxT *= 1.5F;

    const float slider = std::max(0.5F, std::min(4.0F, sliderValue));
    float t = slider;
    if (slider > 1.0F)
    {
        float normalized = (slider - 1.0F) / 3.0F;
        normalized = normalized * normalized * (3.0F - 2.0F * normalized);
        t = 1.0F + normalized * (maxT - 1.0F);
    }

    const float r = Clamp01(1.0F + (baseColor.R - 1.0F) * t);
    const float g = Clamp01(1.0F + (baseColor.G - 1.0F) * t);
    const float b = Clamp01(1.0F + (baseColor.B - 1.0F) * t);
    return Result<Color3>::Success(Color3{r, g, b});
}
}
