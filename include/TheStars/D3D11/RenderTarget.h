#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

struct ID3D11RenderTargetView;

namespace TheStars
{
struct RenderTarget
{
    // Non-owned caller RTV; caller keeps RTV and its resource alive for Render.
    ID3D11RenderTargetView* Rtv = nullptr;
    std::uint32_t Width = 0;
    std::uint32_t Height = 0;

    bool IsValid() const noexcept
    {
        return Rtv != nullptr && Width != 0 && Height != 0;
    }

    bool operator==(const RenderTarget&) const = default;
};

enum class CubemapFace : std::uint32_t
{
    PositiveX = 0,
    NegativeX = 1,
    PositiveY = 2,
    NegativeY = 3,
    PositiveZ = 4,
    NegativeZ = 5
};

struct ImagePixels
{
    std::uint32_t Width = 0;
    std::uint32_t Height = 0;
    std::vector<float> Pixels;

    bool IsValid() const noexcept
    {
        return Width != 0U && Height != 0U
            && Pixels.size() == static_cast<std::size_t>(Width) * static_cast<std::size_t>(Height) * 4U;
    }

    bool operator==(const ImagePixels&) const = default;
};
}
