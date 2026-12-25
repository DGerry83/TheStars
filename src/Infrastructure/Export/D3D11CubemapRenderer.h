#pragma once

#include "Application/Export/ICubemapRenderer.h"

namespace TheStars
{
class D3D11Renderer;

class D3D11CubemapRenderer final : public ICubemapRenderer
{
public:
    explicit D3D11CubemapRenderer(D3D11Renderer& renderer) noexcept;

    Result<ImagePixels> RenderFace(
        CubemapFace face,
        std::uint32_t size,
        const RenderSettings& settings) const override;

private:
    D3D11Renderer* Renderer_ = nullptr;
};
} // namespace TheStars
