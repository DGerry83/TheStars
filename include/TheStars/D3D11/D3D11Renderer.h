#pragma once

#include "TheStars/Core/Camera.h"
#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/RenderSettings.h"
#include "TheStars/Core/Result.h"
#include "RenderStatistics.h"
#include "RenderTarget.h"

#include <cstdint>
#include <memory>

struct ID3D11Device;
struct ID3D11DeviceContext;

namespace TheStars
{
class D3D11Renderer
{
public:
    // Owner-thread only on the caller's immediate context. Device/context/target
    // remain caller-owned and must outlive this renderer (device/context lifetime).
    // Catalog rotation uses Metadata().Rotation (Euler degrees, X tilt then Y yaw
    // then Z roll); camera uses its right-handed basis and VerticalFovRadians.
    static Result<std::unique_ptr<D3D11Renderer>> Create(
        ID3D11Device* device,
        ID3D11DeviceContext* immediateContext);

    ~D3D11Renderer();

    D3D11Renderer(const D3D11Renderer&) = delete;
    D3D11Renderer& operator=(const D3D11Renderer&) = delete;
    D3D11Renderer(D3D11Renderer&&) = delete;
    D3D11Renderer& operator=(D3D11Renderer&&) = delete;

    // C21 linear additive path: call ResizeTarget before Render with matching RTV
    // dimensions; SetCatalog validates/uploads explicitly (empty catalog supported,
    // Render before SetCatalog draws zero stars). C21 requires ToneMapping::Off,
    // OutputTransform::Linear, and BloomMode::Classic (bloom pass itself arrives in
    // later chunks). Render never clears the target and restores touched D3D11 state.
    Result<None> SetCatalog(const Catalog& catalog);
    Result<None> ResizeTarget(std::uint32_t width, std::uint32_t height);
    Result<None> Render(
        const Camera& camera,
        const RenderSettings& settings,
        const RenderTarget& target);

    RenderStatistics GetStatistics() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> Impl_;

    explicit D3D11Renderer(std::unique_ptr<Impl> impl) noexcept;
};
}
