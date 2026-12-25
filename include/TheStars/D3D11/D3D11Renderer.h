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
class D3D11Renderer;

namespace Testing
{
void SetSimulatedRenderFailureForTesting(D3D11Renderer* renderer, long failureHresult);
}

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

    // Call ResizeTarget before Render with matching RTV dimensions (allocates internal
    // HDR and bloom intermediate targets on ResizeTarget only); SetCatalog validates/uploads
    // explicitly (empty catalog supported; Render before SetCatalog draws zero stars).
    // Supports BloomMode::Classic (incl. BloomIntensity == 0) and BloomMode::SoftHdr
    // (half-res prefilter/blur intermediates + full-res upscale bloom), ToneMapping Off/ACES,
    // and OutputTransform Linear/Srgb independently (Off + Linear preserves linear HDR).
    // ExtinctionPreview/DimmingPreview are manual multipliers 1/(1+strength) at strength > 0.
    // Exposure is applied once into the linear HDR target; Render additively composites onto
    // caller RTV without clearing it, preserving caller background and alpha, and restores state.
    Result<None> SetCatalog(const Catalog& catalog);
    Result<None> ResizeTarget(std::uint32_t width, std::uint32_t height);
    Result<None> Render(
        const Camera& camera,
        const RenderSettings& settings,
        const RenderTarget& target);

    // Explicit cubemap export on the current catalog (requires prior SetCatalog to draw stars).
    // face is PositiveX, NegativeX, PositiveY, NegativeY, PositiveZ, NegativeZ; faceSize must be
    // one of 256, 512, 1024, 2048, 4096. Uses a fixed 90-degree FOV square camera per face
    // (source +Y orientation correction included) and supplied settings (catalog rotation and
    // all presentation settings apply identically to Render). Returns top-left-origin tightly
    // packed float RGBA pixels with RGB composited on black and opaque alpha 1.0. Export-only
    // allocations/readback never alter current catalog, recorded viewport geometry, allocated
    // viewport intermediates, statistics, or caller D3D11 state. Failures return stable errors
    // with no partial image and latch DeviceRemoved like Render.
    Result<ImagePixels> RenderCubemapFace(
        CubemapFace face,
        std::uint32_t faceSize,
        const RenderSettings& settings);

    RenderStatistics GetStatistics() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> Impl_;

    explicit D3D11Renderer(std::unique_ptr<Impl> impl) noexcept;

    friend void Testing::SetSimulatedRenderFailureForTesting(D3D11Renderer* renderer, long failureHresult);
};
}
