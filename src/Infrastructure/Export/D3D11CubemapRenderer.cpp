#include "D3D11CubemapRenderer.h"

#include "TheStars/D3D11/D3D11Renderer.h"

namespace TheStars
{
D3D11CubemapRenderer::D3D11CubemapRenderer(D3D11Renderer& renderer) noexcept : Renderer_(&renderer)
{
}

Result<ImagePixels> D3D11CubemapRenderer::RenderFace(
    CubemapFace face,
    std::uint32_t size,
    const RenderSettings& settings) const
{
    if (Renderer_ == nullptr)
    {
        Error error{ErrorCode::InvalidInput, "D3D11CubemapRenderer has a null D3D11Renderer"};
        error.Field = "renderer";
        return Result<ImagePixels>::Failure(std::move(error));
    }
    return Renderer_->RenderCubemapFace(face, size, settings);
}
} // namespace TheStars
