#pragma once

#include "TheStars/Core/Image.h"
#include "TheStars/Core/RenderSettings.h"
#include "TheStars/Core/Result.h"

#include <cstdint>

namespace TheStars
{
class ICubemapRenderer
{
public:
    virtual ~ICubemapRenderer() = default;

    virtual Result<ImagePixels> RenderFace(
        CubemapFace face,
        std::uint32_t size,
        const RenderSettings& settings) const = 0;
};
} // namespace TheStars
