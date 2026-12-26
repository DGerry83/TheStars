#include "Infrastructure/Rendering/D3D11/D3D11GpuTimer.h"

#include <chrono>
#include <cmath>
#include <utility>

namespace TheStars
{
namespace
{
Error MakeTimerError(ErrorCode code, const char* field, const char* message, HRESULT hr)
{
    Error error(code, message);
    error.Field = field;
    if (FAILED(hr))
    {
        error.PlatformCode = static_cast<std::int64_t>(hr);
    }
    return error;
}
}

HRESULT D3D11GpuTimer::RealBackend::CreateQuery(const D3D11_QUERY_DESC& desc, ID3D11Query** outQuery) noexcept
{
    return Device->CreateQuery(&desc, outQuery);
}

void D3D11GpuTimer::RealBackend::BeginQuery(ID3D11Query* query) noexcept
{
    Context->Begin(query);
}

void D3D11GpuTimer::RealBackend::EndQuery(ID3D11Query* query) noexcept
{
    Context->End(query);
}

HRESULT D3D11GpuTimer::RealBackend::GetData(
    ID3D11Query* query,
    void* data,
    std::uint32_t byteCount,
    std::uint32_t flags) noexcept
{
    return Context->GetData(query, data, byteCount, flags);
}

HRESULT D3D11GpuTimer::RealBackend::GetDeviceRemovedReason() noexcept
{
    return Device->GetDeviceRemovedReason();
}

double D3D11GpuTimer::RealBackend::NowMonotonicMs() noexcept
{
    return std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::uint32_t D3D11GpuTimer::ActiveMaskForMode(BloomMode bloomMode, bool softZeroBloom) noexcept
{
    if (bloomMode == BloomMode::Classic || (bloomMode == BloomMode::SoftHdr && softZeroBloom))
    {
        return (1u << static_cast<std::uint32_t>(RenderPass::StarSplat))
            | (1u << static_cast<std::uint32_t>(RenderPass::Composite));
    }
    return (1u << static_cast<std::uint32_t>(RenderPass::StarSplat))
        | (1u << static_cast<std::uint32_t>(RenderPass::BloomPrefilter))
        | (1u << static_cast<std::uint32_t>(RenderPass::HorizontalBlur))
        | (1u << static_cast<std::uint32_t>(RenderPass::VerticalBlur))
        | (1u << static_cast<std::uint32_t>(RenderPass::Composite));
}

std::uint32_t D3D11GpuTimer::RequiredMaskForActiveMask(std::uint32_t activeMask) noexcept
{
    std::uint32_t mask = (1u << kGpuTimerTotalStartIndex) | (1u << kGpuTimerTotalEndIndex);
    for (std::size_t p = 0; p < kRenderPassCount; ++p)
    {
        if ((activeMask & (1u << p)) != 0)
        {
            mask |= (1u << (2u * p)) | (1u << (2u * p + 1u));
        }
    }
    return mask;
}

bool D3D11GpuTimer::IsRemovalHResult(HRESULT hr) noexcept
{
    return hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET
        || hr == DXGI_ERROR_DEVICE_HUNG;
}

Result<None> D3D11GpuTimer::Initialize(
    ID3D11Device* device,
    ID3D11DeviceContext* immediateContext,
    IGpuTimerQueryBackend* backendOverride)
{
    ResetAllComQueries();
    for (Slot& slot : Slots_)
    {
        slot.Pending = false;
        slot.IssuedTimestampMask = 0;
        slot.ActivePassMask = 0;
        slot.FrameSequence = 0;
        slot.SubmissionIndex = 0;
    }

    if (device == nullptr)
    {
        return Result<None>::Failure(
            MakeTimerError(ErrorCode::InvalidInput, "device", "D3D11GpuTimer requires a non-null device", S_OK));
    }
    if (immediateContext == nullptr)
    {
        return Result<None>::Failure(MakeTimerError(
            ErrorCode::InvalidInput, "immediateContext",
            "D3D11GpuTimer requires a non-null immediate context", S_OK));
    }

    RealBackend_.Device = device;
    RealBackend_.Context = immediateContext;
    Backend_ = backendOverride != nullptr ? backendOverride : &RealBackend_;

    Supported_ = false;
    Enabled_ = true;
    NextSlotCursor_ = 0;
    SubmissionCounter_ = 0;
    ActiveSlot_ = kNoActiveSlot;
    DisjointOpen_ = false;
    TotalEndIssued_ = false;
    ActivePassMask_ = 0;
    RequiredIssuedMask_ = 0;
    IssuedTimestampMask_ = 0;
    CurrentSampleMs_ = 0.0;
    HasLastFrameSample_ = false;
    LastFrameSampleMs_ = 0.0;
    FrameTimeMs_ = 0.0;
    FrameTimeValid_ = false;
    FramesPerSecond_ = 0.0;
    ClearPublishedGpu();
    DeviceRemovedError_ = false;
    DeviceRemovedPlatformCode_ = 0;

    auto failCreation = [&](HRESULT hr) -> Result<None>
    {
        const HRESULT reasonHr = Backend_->GetDeviceRemovedReason();
        if (IsRemovalHResult(hr) || FAILED(reasonHr))
        {
            const HRESULT resolvedHr = IsRemovalHResult(hr) ? hr : reasonHr;
            ResetAllComQueries();
            Supported_ = false;
            DeviceRemovedError_ = true;
            DeviceRemovedPlatformCode_ = static_cast<long>(resolvedHr);
            return Result<None>::Failure(MakeTimerError(
                ErrorCode::DeviceRemoved, "gpuTimer",
                "D3D11 GPU timer query creation failed because device was removed", resolvedHr));
        }
        ResetAllComQueries();
        Supported_ = false;
        return Result<None>::Success();
    };

    for (std::size_t s = 0; s < kGpuTimerRingCapacity; ++s)
    {
        Slot& slot = Slots_[s];
        D3D11_QUERY_DESC desc{};
        desc.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
        HRESULT hr = Backend_->CreateQuery(desc, slot.Disjoint.GetAddressOf());
        if (FAILED(hr) || slot.Disjoint == nullptr)
        {
            return failCreation(FAILED(hr) ? hr : static_cast<HRESULT>(E_FAIL));
        }
        desc.Query = D3D11_QUERY_TIMESTAMP;
        for (std::size_t j = 0; j < kGpuTimerTimestampsPerSlot; ++j)
        {
            hr = Backend_->CreateQuery(desc, slot.Timestamps[j].GetAddressOf());
            if (FAILED(hr) || slot.Timestamps[j] == nullptr)
            {
                return failCreation(FAILED(hr) ? hr : static_cast<HRESULT>(E_FAIL));
            }
        }
    }

    Supported_ = true;
    return Result<None>::Success();
}

void D3D11GpuTimer::SetEnabled(bool enabled) noexcept
{
    if (Enabled_ == enabled)
    {
        return;
    }
    if (!enabled)
    {
        AbortFrameIfActive();
        DropPendingTracking();
        ClearPublishedGpu();
    }
    Enabled_ = enabled;
}

void D3D11GpuTimer::Reset() noexcept
{
    AbortFrameIfActive();
    DropPendingTracking();
    ClearPublishedGpu();
    HasLastFrameSample_ = false;
    LastFrameSampleMs_ = 0.0;
    FrameTimeMs_ = 0.0;
    FrameTimeValid_ = false;
    FramesPerSecond_ = 0.0;
    NextSlotCursor_ = 0;
}

void D3D11GpuTimer::ClearPublishedGpu() noexcept
{
    GpuTotalTimeMs_ = 0.0;
    GpuTotalTimeValid_ = false;
    GpuTimingsFrameSequence_ = 0;
    for (std::size_t p = 0; p < kRenderPassCount; ++p)
    {
        PassGpuTimeMs_[p] = 0.0;
        PassGpuTimeValid_[p] = false;
    }
}

void D3D11GpuTimer::DropPendingTracking() noexcept
{
    for (Slot& slot : Slots_)
    {
        slot.Pending = false;
    }
}

void D3D11GpuTimer::ResetAllComQueries() noexcept
{
    for (Slot& slot : Slots_)
    {
        slot.Disjoint.Reset();
        for (auto& ts : slot.Timestamps)
        {
            ts.Reset();
        }
        slot.Pending = false;
        slot.IssuedTimestampMask = 0;
        slot.ActivePassMask = 0;
        slot.FrameSequence = 0;
        slot.SubmissionIndex = 0;
    }
}

void D3D11GpuTimer::HandleQueryFailure(HRESULT failureHr) noexcept
{
    const HRESULT reasonHr = Backend_->GetDeviceRemovedReason();
    DropPendingTracking();
    ClearPublishedGpu();
    Supported_ = false;
    if (IsRemovalHResult(failureHr) || FAILED(reasonHr))
    {
        const HRESULT resolvedHr = IsRemovalHResult(failureHr) ? failureHr : reasonHr;
        DeviceRemovedError_ = true;
        DeviceRemovedPlatformCode_ = static_cast<long>(resolvedHr);
    }
}

void D3D11GpuTimer::PollPending() noexcept
{
    if (!Enabled_ || !Supported_ || DeviceRemovedError_)
    {
        return;
    }

    std::array<double, kRenderPassCount> bestPassMs{};
    double bestTotalMs = 0.0;
    std::uint64_t bestFrameSeq = 0;
    std::uint32_t bestMask = 0;
    std::uint64_t bestSubIndex = 0;
    bool haveBest = false;

    for (std::size_t i = 0; i < kGpuTimerRingCapacity; ++i)
    {
        Slot& slot = Slots_[i];
        if (!slot.Pending)
        {
            continue;
        }

        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint{};
        const HRESULT disHr = Backend_->GetData(
            slot.Disjoint.Get(), &disjoint, static_cast<std::uint32_t>(sizeof(disjoint)),
            static_cast<std::uint32_t>(D3D11_ASYNC_GETDATA_DONOTFLUSH));
        if (disHr == S_FALSE)
        {
            continue;
        }
        if (FAILED(disHr))
        {
            HandleQueryFailure(disHr);
            return;
        }
        if (disjoint.Frequency == 0 || disjoint.Disjoint != FALSE)
        {
            slot.Pending = false;
            continue;
        }

        const std::uint32_t required = RequiredMaskForActiveMask(slot.ActivePassMask);
        if ((slot.IssuedTimestampMask & required) != required)
        {
            slot.Pending = false;
            continue;
        }

        std::uint64_t totalStart = 0;
        std::uint64_t totalEnd = 0;
        HRESULT hr = Backend_->GetData(
            slot.Timestamps[kGpuTimerTotalStartIndex].Get(), &totalStart,
            static_cast<std::uint32_t>(sizeof(totalStart)),
            static_cast<std::uint32_t>(D3D11_ASYNC_GETDATA_DONOTFLUSH));
        bool incomplete = (hr == S_FALSE);
        bool readFailed = FAILED(hr);
        if (readFailed)
        {
            HandleQueryFailure(hr);
            return;
        }

        std::array<std::uint64_t, kRenderPassCount> starts{};
        std::array<std::uint64_t, kRenderPassCount> ends{};
        if (!incomplete)
        {
            hr = Backend_->GetData(
                slot.Timestamps[kGpuTimerTotalEndIndex].Get(), &totalEnd,
                static_cast<std::uint32_t>(sizeof(totalEnd)),
                static_cast<std::uint32_t>(D3D11_ASYNC_GETDATA_DONOTFLUSH));
            incomplete = (hr == S_FALSE);
            readFailed = FAILED(hr);
        }
        if (readFailed)
        {
            HandleQueryFailure(hr);
            return;
        }

        for (std::size_t p = 0; p < kRenderPassCount && !incomplete && !readFailed; ++p)
        {
            if ((slot.ActivePassMask & (1u << p)) == 0)
            {
                continue;
            }
            hr = Backend_->GetData(
                slot.Timestamps[2u * p].Get(), &starts[p],
                static_cast<std::uint32_t>(sizeof(starts[p])),
                static_cast<std::uint32_t>(D3D11_ASYNC_GETDATA_DONOTFLUSH));
            if (hr == S_FALSE) { incomplete = true; break; }
            if (FAILED(hr)) { readFailed = true; break; }

            hr = Backend_->GetData(
                slot.Timestamps[2u * p + 1u].Get(), &ends[p],
                static_cast<std::uint32_t>(sizeof(ends[p])),
                static_cast<std::uint32_t>(D3D11_ASYNC_GETDATA_DONOTFLUSH));
            if (hr == S_FALSE) { incomplete = true; break; }
            if (FAILED(hr)) { readFailed = true; break; }
        }

        if (incomplete)
        {
            continue;
        }
        if (readFailed)
        {
            HandleQueryFailure(hr);
            return;
        }

        const double freq = static_cast<double>(disjoint.Frequency);
        const double totalMs = totalEnd >= totalStart
            ? static_cast<double>(totalEnd - totalStart) * 1000.0 / freq
            : -1.0;
        bool valid = (totalMs >= 0.0) && std::isfinite(totalMs);
        std::array<double, kRenderPassCount> candidateMs{};
        for (std::size_t p = 0; p < kRenderPassCount; ++p)
        {
            if ((slot.ActivePassMask & (1u << p)) == 0)
            {
                continue;
            }
            candidateMs[p] = ends[p] >= starts[p]
                ? static_cast<double>(ends[p] - starts[p]) * 1000.0 / freq
                : -1.0;
            if (!(candidateMs[p] >= 0.0) || !std::isfinite(candidateMs[p]))
            {
                valid = false;
            }
        }

        slot.Pending = false;
        if (!valid)
        {
            continue;
        }
        if (!haveBest || slot.SubmissionIndex > bestSubIndex)
        {
            haveBest = true;
            bestSubIndex = slot.SubmissionIndex;
            bestTotalMs = totalMs;
            bestPassMs = candidateMs;
            bestFrameSeq = slot.FrameSequence;
            bestMask = slot.ActivePassMask;
        }
    }

    if (haveBest)
    {
        GpuTotalTimeMs_ = bestTotalMs;
        GpuTotalTimeValid_ = true;
        GpuTimingsFrameSequence_ = bestFrameSeq;
        for (std::size_t p = 0; p < kRenderPassCount; ++p)
        {
            const bool active = (bestMask & (1u << p)) != 0;
            PassGpuTimeValid_[p] = active;
            PassGpuTimeMs_[p] = active ? bestPassMs[p] : 0.0;
        }
    }
}

void D3D11GpuTimer::BeginFrame(BloomMode bloomMode, std::uint64_t frameSequence, bool softZeroBloom) noexcept
{
    if (ActiveSlot_ != kNoActiveSlot)
    {
        AbortFrameIfActive();
    }
    CurrentSampleMs_ = Backend_->NowMonotonicMs();
    if (DeviceRemovedError_)
    {
        return;
    }

    PollPending();
    if (!Enabled_ || !Supported_)
    {
        return;
    }

    std::size_t chosen = kNoActiveSlot;
    for (std::size_t offset = 0; offset < kGpuTimerRingCapacity; ++offset)
    {
        const std::size_t idx = (NextSlotCursor_ + offset) % kGpuTimerRingCapacity;
        if (!Slots_[idx].Pending)
        {
            chosen = idx;
            break;
        }
    }
    if (chosen == kNoActiveSlot)
    {
        return; // Ring saturated: skip GPU timing collection without allocating or stalling.
    }

    NextSlotCursor_ = (chosen + 1u) % kGpuTimerRingCapacity;
    ActiveSlot_ = chosen;
    Slot& slot = Slots_[chosen];
    slot.SubmissionIndex = ++SubmissionCounter_;
    slot.ActivePassMask = ActiveMaskForMode(bloomMode, softZeroBloom);
    slot.FrameSequence = frameSequence;
    slot.IssuedTimestampMask = 0;

    ActivePassMask_ = slot.ActivePassMask;
    RequiredIssuedMask_ = RequiredMaskForActiveMask(ActivePassMask_);
    IssuedTimestampMask_ = 0;
    TotalEndIssued_ = false;

    DisjointOpen_ = true;
    Backend_->BeginQuery(slot.Disjoint.Get());
    Backend_->EndQuery(slot.Timestamps[kGpuTimerTotalStartIndex].Get());
    IssuedTimestampMask_ |= (1u << kGpuTimerTotalStartIndex);
}

void D3D11GpuTimer::BeginPass(RenderPass pass) noexcept
{
    const std::size_t p = static_cast<std::size_t>(pass);
    if (ActiveSlot_ == kNoActiveSlot || p >= kRenderPassCount || (ActivePassMask_ & (1u << p)) == 0)
    {
        return;
    }
    const std::size_t tsIndex = 2u * p;
    Backend_->EndQuery(Slots_[ActiveSlot_].Timestamps[tsIndex].Get());
    IssuedTimestampMask_ |= (1u << tsIndex);
}

void D3D11GpuTimer::EndPass(RenderPass pass) noexcept
{
    const std::size_t p = static_cast<std::size_t>(pass);
    if (ActiveSlot_ == kNoActiveSlot || p >= kRenderPassCount || (ActivePassMask_ & (1u << p)) == 0)
    {
        return;
    }
    const std::size_t tsIndex = 2u * p + 1u;
    Backend_->EndQuery(Slots_[ActiveSlot_].Timestamps[tsIndex].Get());
    IssuedTimestampMask_ |= (1u << tsIndex);
}

void D3D11GpuTimer::EndGpuTimestamps() noexcept
{
    if (ActiveSlot_ == kNoActiveSlot)
    {
        return;
    }
    Backend_->EndQuery(Slots_[ActiveSlot_].Timestamps[kGpuTimerTotalEndIndex].Get());
    IssuedTimestampMask_ |= (1u << kGpuTimerTotalEndIndex);
    TotalEndIssued_ = true;
}

void D3D11GpuTimer::CommitFrame(bool renderSucceeded) noexcept
{
    if (renderSucceeded)
    {
        if (HasLastFrameSample_)
        {
            const double dt = CurrentSampleMs_ - LastFrameSampleMs_;
            if (std::isfinite(dt) && dt > 0.0)
            {
                FrameTimeMs_ = dt;
                FrameTimeValid_ = true;
                const double fps = 1000.0 / dt;
                FramesPerSecond_ = (std::isfinite(fps) && fps > 0.0) ? fps : 0.0;
            }
            else
            {
                FrameTimeMs_ = 0.0;
                FrameTimeValid_ = false;
                FramesPerSecond_ = 0.0;
            }
        }
        else
        {
            FrameTimeMs_ = 0.0;
            FrameTimeValid_ = false;
            FramesPerSecond_ = 0.0;
        }
        LastFrameSampleMs_ = CurrentSampleMs_;
        HasLastFrameSample_ = true;
    }

    if (ActiveSlot_ != kNoActiveSlot)
    {
        Slot& slot = Slots_[ActiveSlot_];
        if (DisjointOpen_)
        {
            Backend_->EndQuery(slot.Disjoint.Get());
            DisjointOpen_ = false;
        }
        const bool completeSet = renderSucceeded && TotalEndIssued_
            && (IssuedTimestampMask_ & RequiredIssuedMask_) == RequiredIssuedMask_;
        slot.Pending = completeSet;
        slot.IssuedTimestampMask = completeSet ? IssuedTimestampMask_ : 0u;

        ActiveSlot_ = kNoActiveSlot;
        TotalEndIssued_ = false;
        ActivePassMask_ = 0;
        RequiredIssuedMask_ = 0;
        IssuedTimestampMask_ = 0;
    }
}

void D3D11GpuTimer::ApplyToStatistics(RenderStatistics& stats) const noexcept
{
    stats.FrameTimeMs = FrameTimeMs_;
    stats.FrameTimeValid = FrameTimeValid_;
    stats.FramesPerSecond = FramesPerSecond_;
    stats.GpuTotalTimeMs = GpuTotalTimeMs_;
    stats.GpuTotalTimeValid = GpuTotalTimeValid_;
    stats.GpuTimingsFrameSequence = GpuTimingsFrameSequence_;
    stats.PassGpuTimeMs = PassGpuTimeMs_;
    stats.PassGpuTimeValid = PassGpuTimeValid_;
}

RenderStatistics D3D11GpuTimer::GetTimingSnapshot() const noexcept
{
    RenderStatistics stats{};
    ApplyToStatistics(stats);
    return stats;
}

std::size_t D3D11GpuTimer::LiveQueryObjectCount() const noexcept
{
    std::size_t count = 0;
    for (const Slot& slot : Slots_)
    {
        if (slot.Disjoint != nullptr)
        {
            ++count;
        }
        for (const auto& ts : slot.Timestamps)
        {
            if (ts != nullptr)
            {
                ++count;
            }
        }
    }
    return count;
}
} // namespace TheStars
