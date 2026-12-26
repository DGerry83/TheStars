#pragma once

#include "TheStars/Core/RenderSettings.h"
#include "TheStars/Core/RenderStatistics.h"
#include "TheStars/Core/Result.h"

#include <d3d11.h>
#include <wrl/client.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace TheStars
{
inline constexpr std::size_t kGpuTimerRingCapacity = 4;
inline constexpr std::size_t kGpuTimerTimestampsPerSlot = 16;
inline constexpr std::size_t kGpuTimerTotalStartIndex = 12;
inline constexpr std::size_t kGpuTimerTotalEndIndex = 13;

// Internal owner-thread query/clock backend seam. Production binds the real D3D11
// device/immediate context and steady_clock; deterministic tests supply fakes using
// real query handles from a WARP/device factory so COM ownership stays real.
class IGpuTimerQueryBackend
{
public:
    virtual ~IGpuTimerQueryBackend() = default;

    virtual HRESULT CreateQuery(const D3D11_QUERY_DESC& desc, ID3D11Query** outQuery) noexcept = 0;
    virtual void BeginQuery(ID3D11Query* query) noexcept = 0;
    virtual void EndQuery(ID3D11Query* query) noexcept = 0;
    virtual HRESULT GetData(
        ID3D11Query* query,
        void* data,
        std::uint32_t byteCount,
        std::uint32_t flags) noexcept = 0;
    virtual HRESULT GetDeviceRemovedReason() noexcept = 0;
    virtual double NowMonotonicMs() noexcept = 0;
};

// Instance-owned nonblocking D3D11 timestamp profiler for the six fixed render passes.
// Owner thread only; zero heap allocation outside Initialize. No Application dependency.
class D3D11GpuTimer final
{
public:
    D3D11GpuTimer() = default;
    ~D3D11GpuTimer() = default;

    D3D11GpuTimer(const D3D11GpuTimer&) = delete;
    D3D11GpuTimer& operator=(const D3D11GpuTimer&) = delete;
    D3D11GpuTimer(D3D11GpuTimer&&) = delete;
    D3D11GpuTimer& operator=(D3D11GpuTimer&&) = delete;

    // Preallocates kGpuTimerRingCapacity slots (1 disjoint + 16 timestamp queries each).
    // Non-removal query creation failure rolls back all created query COM objects, leaves
    // timer unsupported, and returns Success so rendering continues without GPU timings.
    // Device removal during creation returns Failure with ErrorCode::DeviceRemoved.
    Result<None> Initialize(
        ID3D11Device* device,
        ID3D11DeviceContext* immediateContext,
        IGpuTimerQueryBackend* backendOverride = nullptr);

    bool IsSupported() const noexcept { return Supported_; }
    bool IsEnabled() const noexcept { return Enabled_; }

    // Idempotent when value unchanged. Disabling drops pending tracking without reading
    // or blocking, closes any active disjoint query, and clears GPU timing fields to
    // invalid/zero while leaving the CPU frame-interval clock running.
    void SetEnabled(bool enabled) noexcept;
    // Clears timing fields, frame-clock history, and pending slot tracking nonblockingly.
    void Reset() noexcept;

    // Samples monotonic clock once, polls prior pending ring slots nonblockingly
    // (D3D11_ASYNC_GETDATA_DONOTFLUSH), and starts a disjoint bracketed frame if enabled,
    // supported, and a free ring slot exists. Issues zero queries when saturated/disabled.
    // softZeroBloom=true applies only to SoftHdr with BloomIntensity == 0: active pass mask is
    // StarSplat + Composite only (bloom passes inactive, invalid/zero in published stats). Default false.
    void BeginFrame(BloomMode bloomMode, std::uint64_t frameSequence, bool softZeroBloom = false) noexcept;
    void BeginPass(RenderPass pass) noexcept;
    void EndPass(RenderPass pass) noexcept;
    void EndGpuTimestamps() noexcept;
    // renderSucceeded=false closes any open disjoint and discards the frame without
    // committing frame-clock state or publishing timing results.
    void CommitFrame(bool renderSucceeded) noexcept;
    void AbortFrameIfActive() noexcept { CommitFrame(false); }

    // Writes frame time/FPS and GPU timing fields into stats (CPU generation, FrameSequence,
    // counts, and target dimensions untouched).
    void ApplyToStatistics(RenderStatistics& stats) const noexcept;
    RenderStatistics GetTimingSnapshot() const noexcept;

    bool HasDeviceRemovedError() const noexcept { return DeviceRemovedError_; }
    long DeviceRemovedPlatformCode() const noexcept { return DeviceRemovedPlatformCode_; }

    // Diagnostic/invariant count of currently owned non-null query COM objects.
    std::size_t LiveQueryObjectCount() const noexcept;

private:
    static constexpr std::size_t kNoActiveSlot = kGpuTimerRingCapacity;

    class RealBackend final : public IGpuTimerQueryBackend
    {
    public:
        ID3D11Device* Device = nullptr;
        ID3D11DeviceContext* Context = nullptr;

        HRESULT CreateQuery(const D3D11_QUERY_DESC& desc, ID3D11Query** outQuery) noexcept override;
        void BeginQuery(ID3D11Query* query) noexcept override;
        void EndQuery(ID3D11Query* query) noexcept override;
        HRESULT GetData(
            ID3D11Query* query,
            void* data,
            std::uint32_t byteCount,
            std::uint32_t flags) noexcept override;
        HRESULT GetDeviceRemovedReason() noexcept override;
        double NowMonotonicMs() noexcept override;
    };

    struct Slot
    {
        Microsoft::WRL::ComPtr<ID3D11Query> Disjoint;
        std::array<Microsoft::WRL::ComPtr<ID3D11Query>, kGpuTimerTimestampsPerSlot> Timestamps{};
        bool Pending = false;
        std::uint32_t IssuedTimestampMask = 0;
        std::uint32_t ActivePassMask = 0;
        std::uint64_t FrameSequence = 0;
        std::uint64_t SubmissionIndex = 0;
    };

    static std::uint32_t ActiveMaskForMode(BloomMode bloomMode, bool softZeroBloom = false) noexcept;
    static std::uint32_t RequiredMaskForActiveMask(std::uint32_t activeMask) noexcept;
    static bool IsRemovalHResult(HRESULT hr) noexcept;

    void PollPending() noexcept;
    void HandleQueryFailure(HRESULT failureHr) noexcept;
    void ClearPublishedGpu() noexcept;
    void DropPendingTracking() noexcept;
    void ResetAllComQueries() noexcept;

    RealBackend RealBackend_{};
    IGpuTimerQueryBackend* Backend_ = nullptr;
    std::array<Slot, kGpuTimerRingCapacity> Slots_{};

    bool Supported_ = false;
    bool Enabled_ = true;
    std::size_t NextSlotCursor_ = 0;
    std::uint64_t SubmissionCounter_ = 0;

    std::size_t ActiveSlot_ = kNoActiveSlot;
    bool DisjointOpen_ = false;
    bool TotalEndIssued_ = false;
    std::uint32_t ActivePassMask_ = 0;
    std::uint32_t RequiredIssuedMask_ = 0;
    std::uint32_t IssuedTimestampMask_ = 0;
    double CurrentSampleMs_ = 0.0;

    bool HasLastFrameSample_ = false;
    double LastFrameSampleMs_ = 0.0;
    double FrameTimeMs_ = 0.0;
    bool FrameTimeValid_ = false;
    double FramesPerSecond_ = 0.0;

    double GpuTotalTimeMs_ = 0.0;
    bool GpuTotalTimeValid_ = false;
    std::uint64_t GpuTimingsFrameSequence_ = 0;
    std::array<double, kRenderPassCount> PassGpuTimeMs_{};
    std::array<bool, kRenderPassCount> PassGpuTimeValid_{};

    bool DeviceRemovedError_ = false;
    long DeviceRemovedPlatformCode_ = 0;
};
} // namespace TheStars
