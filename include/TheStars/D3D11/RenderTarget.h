#pragma once

#include "TheStars/Core/Image.h"

#include <cstdint>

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
}
