#pragma once

#include "TheStars/Core/Camera.h"
#include "TheStars/Core/RenderSettings.h"

#include <cstdint>

namespace TheStars
{
struct StarProjectionResult
{
    bool IsVisible = false;
    float CenterXPixels = 0.0F;
    float CenterYPixels = 0.0F;
    float SigmaPixels = 0.5F;

    bool operator==(const StarProjectionResult&) const = default;
};

StarProjectionResult ProjectStar(
    const Vector3& rotatedDirection,
    const Camera& camera,
    const RenderSettings& settings,
    std::uint32_t targetWidth,
    std::uint32_t targetHeight) noexcept;
}
