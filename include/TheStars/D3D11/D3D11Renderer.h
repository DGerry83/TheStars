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
class IGpuTimerQueryBackend;
struct D3D11FaultContext;

// Internal test-only fault-injection seams. They are not part of the supported consumer API,
// are not thread-safe with concurrent Render calls, and must not be called by external clients.
namespace Testing
{
void SetSimulatedRenderFailureForTesting(D3D11Renderer* renderer, long failureHresult);
Result<std::unique_ptr<D3D11Renderer>> CreateWithGpuTimerBackendForTesting(
    ID3D11Device* device,
    ID3D11DeviceContext* immediateContext,
    IGpuTimerQueryBackend* timerBackend);
Result<std::unique_ptr<D3D11Renderer>> CreateWithFaultContextForTesting(
    ID3D11Device* device,
    ID3D11DeviceContext* immediateContext,
    D3D11FaultContext* faultContext,
    IGpuTimerQueryBackend* timerBackend = nullptr);
void SetResourceFaultContextForTesting(D3D11Renderer* renderer, D3D11FaultContext* faultContext);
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
    // (half-res prefilter/blur bloom sampled directly in SoftComposite; Upscale folded; BloomIntensity == 0 skips
    // prefilter/blur passes and uses StarSplat + Composite active pass mask with bloom passes invalid/zero), ToneMapping Off/ACES,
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

    // Visible-count refresh policy in milliseconds (default 0.0). 0.0 preserves every-change
    // recomputation on camera/settings/target changes. Positive values rate-limit camera-only
    // recomputations to at most one per interval using monotonic std::chrono::steady_clock with
    // zero steady allocation; first/discrete changes (SetCatalog, ResizeTarget, RenderSettings
    // change) always produce a fresh count on the next Render regardless of elapsed interval.
    // Within the interval, camera-only changes reuse CachedVisibleCount with CountsValid=true and
    // VisibleCountValid=false (VisibleStarCount holds the last computed value, not a fabricated one);
    // if camera returns to the last counted camera, the cached count is exact and VisibleCountValid=true.
    // intervalMs must be finite and >= 0.0, else fails InvalidInput field
    // "minimumVisibleCountRefreshIntervalMs" with no policy or state change. Changing policy to a
    // different value marks cached visible count dirty/stale until the next successful Render.
    // RenderCubemapFace suppresses internal visible-count work and preserves count/timer state.
    Result<None> SetMinimumVisibleCountRefreshInterval(double intervalMs);
    double GetMinimumVisibleCountRefreshInterval() const noexcept;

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

    // Owner thread only. Returns the latest published statistics value (trivially copied,
    // zero heap allocation). Renderer populates FrameSequence, counts, and target dimensions
    // after successful Render; CpuGenerationTimeMs/CpuGenerationTimeValid remain 0/false on
    // the renderer (generator maps presenter latency through RendererStatisticsSource).
    // FrameTimeMs measures the CPU-observed monotonic interval between the start-of-GPU-
    // submission clock samples of consecutive successful Render calls (including caller
    // work between Render calls such as present/vsync wait, UI, and catalog sync — not GPU
    // frame time and not isolated Render-call duration); first Render after create/reset and
    // intervals with non-finite or <= 0 dt leave FrameTimeValid=false and FramesPerSecond=0.
    // FrameTime/FPS continue updating when GPU timing is disabled. GPU total/per-pass values
    // come from deferred nonblocking timestamp/disjoint queries: only complete non-disjoint
    // sets publish (GpuTotalTimeValid, per-pass PassGpuTimeValid, and GpuTimingsFrameSequence
    // identifying the source FrameSequence of the retained GPU set). Classic marks inactive
    // Soft passes invalid/0.0; SoftHdr marks folded Upscale pass invalid/0.0 (other 5 passes valid);
    // GPU disable/unsupported/reset clears GPU values to 0/invalid.
    // Internal RenderCubemapFace calls never alter statistics or timer/clock state.
    RenderStatistics GetStatistics() const noexcept;

    // Enable/disable GPU timestamp query collection on the owner thread (default enabled).
    // Disabling is nonblocking, drops in-flight readback tracking without draining, and
    // clears GPU timing fields immediately; frame time/FPS and rendering continue.
    void SetGpuTimingEnabled(bool enabled) noexcept;
    bool IsGpuTimingEnabled() const noexcept;
    // Nonblocking reset of timing state and statistics: GetStatistics() immediately equals
    // RenderStatistics{} (next Render increments FrameSequence from 0, forces a fresh visible
    // count regardless of refresh interval, refreshes counts and target dimensions with
    // VisibleCountValid=true; next successful Render is first-frame invalid for frame time).
    void ResetStatistics() noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> Impl_;

    explicit D3D11Renderer(std::unique_ptr<Impl> impl) noexcept;
    static Result<std::unique_ptr<D3D11Renderer>> CreateInternal(
        ID3D11Device* device,
        ID3D11DeviceContext* immediateContext,
        IGpuTimerQueryBackend* timerBackend,
        D3D11FaultContext* faultContext = nullptr);

    friend void Testing::SetSimulatedRenderFailureForTesting(D3D11Renderer* renderer, long failureHresult);
    friend Result<std::unique_ptr<D3D11Renderer>> Testing::CreateWithGpuTimerBackendForTesting(
        ID3D11Device* device,
        ID3D11DeviceContext* immediateContext,
        IGpuTimerQueryBackend* timerBackend);
    friend Result<std::unique_ptr<D3D11Renderer>> Testing::CreateWithFaultContextForTesting(
        ID3D11Device* device,
        ID3D11DeviceContext* immediateContext,
        D3D11FaultContext* faultContext,
        IGpuTimerQueryBackend* timerBackend);
    friend void Testing::SetResourceFaultContextForTesting(D3D11Renderer* renderer, D3D11FaultContext* faultContext);
};
}
