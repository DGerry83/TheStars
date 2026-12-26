#include "Application/Performance/IRenderStatisticsSource.h"

#include "TheStars/D3D11/D3D11Renderer.h"
#include "TheStars/D3D11/RenderTarget.h"
#include "TheStars/Core/Camera.h"
#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/StarRecord.h"
#include "Infrastructure/Rendering/D3D11/D3D11GpuTimer.h"

#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <memory>
#include <new>
#include <string>
#include <utility>
#include <vector>

namespace
{
thread_local bool TCountAllocations = false;
thread_local std::size_t TAllocationCount = 0;
}

void* operator new(std::size_t size)
{
    if (void* p = std::malloc(size == 0 ? 1 : size))
    {
        if (TCountAllocations)
        {
            ++TAllocationCount;
        }
        return p;
    }
    throw std::bad_alloc();
}

void* operator new[](std::size_t size)
{
    return operator new(size);
}

void operator delete(void* p) noexcept
{
    std::free(p);
}

void operator delete[](void* p) noexcept
{
    std::free(p);
}

void operator delete(void* p, std::size_t) noexcept
{
    std::free(p);
}

void operator delete[](void* p, std::size_t) noexcept
{
    std::free(p);
}

namespace
{
using Microsoft::WRL::ComPtr;
using namespace TheStars;

constexpr std::size_t kQueriesPerSlotTotal = kGpuTimerTimestampsPerSlot + 1u; // 17
constexpr std::size_t kTotalQueryCount = kGpuTimerRingCapacity * kQueriesPerSlotTotal; // 68
constexpr std::uint64_t kTestFreq = 10000000ULL; // 10 MHz -> 1 ms = 10,000 ticks

int Failures = 0;
std::uint64_t Checks = 0;

void Check(bool condition, const char* label)
{
    ++Checks;
    if (!condition)
    {
        ++Failures;
        std::cerr << "FAIL: " << label << '\n';
    }
}

void CheckVal(bool condition, const std::string& message)
{
    ++Checks;
    if (!condition)
    {
        ++Failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

void CheckPixelsEqual(const std::vector<float>& a, const std::vector<float>& b, const char* label)
{
    ++Checks;
    if (a == b && !a.empty())
    {
        return;
    }
    ++Failures;
    std::size_t diffCount = 0;
    std::size_t firstDiff = (std::numeric_limits<std::size_t>::max)();
    double maxAbsDiff = 0.0;
    for (std::size_t i = 0; i < (std::min)(a.size(), b.size()); ++i)
    {
        const double d = std::fabs(static_cast<double>(a[i]) - static_cast<double>(b[i]));
        if (!(a[i] == b[i]))
        {
            ++diffCount;
            if (firstDiff == (std::numeric_limits<std::size_t>::max)()) firstDiff = i;
            if (std::isfinite(d)) maxAbsDiff = (std::max)(maxAbsDiff, d);
            else maxAbsDiff = std::numeric_limits<double>::infinity();
        }
    }
    std::cerr << "FAIL: " << label << " sizeA=" << a.size() << " sizeB=" << b.size()
              << " diffFloats=" << diffCount << " firstDiff=" << firstDiff;
    if (firstDiff < a.size() && firstDiff < b.size())
    {
        std::cerr << " a=" << a[firstDiff] << " b=" << b[firstDiff];
    }
    std::cerr << " maxAbsDiff=" << maxAbsDiff << '\n';
}

void CheckNear(double actual, double expected, double tolerance, const char* label)
{
    ++Checks;
    if (!std::isfinite(actual) || std::fabs(actual - expected) > tolerance)
    {
        ++Failures;
        std::cerr << "FAIL: " << label << " actual=" << actual << " expected=" << expected
                  << " tol=" << tolerance << '\n';
    }
}

constexpr std::size_t DisjointKeyForSlot(std::size_t slot) noexcept { return slot * kQueriesPerSlotTotal; }
constexpr std::size_t TsKeyForSlot(std::size_t slot, std::size_t tsIndex) noexcept
{
    return slot * kQueriesPerSlotTotal + 1u + tsIndex;
}

class FakeTimerBackend final : public IGpuTimerQueryBackend
{
public:
    explicit FakeTimerBackend(ID3D11Device* factoryDevice) noexcept : FactoryDevice(factoryDevice)
    {
        GetHr.fill(S_FALSE);
    }

    ID3D11Device* FactoryDevice = nullptr;

    std::array<ID3D11Query*, kTotalQueryCount> KnownQueries{};
    std::array<HRESULT, kTotalQueryCount> GetHr{};
    std::array<std::uint64_t, kTotalQueryCount> TsValues{};
    std::array<D3D11_QUERY_DATA_TIMESTAMP_DISJOINT, kTotalQueryCount> DisjointValues{};
    std::array<std::size_t, kTotalQueryCount> GetDataCallsPerKey{};

    std::size_t createCalls = 0;
    std::size_t createdTimestampQueries = 0;
    std::size_t createdDisjointQueries = 0;
    long failCreateAtCall = -1; // 1-based call index
    HRESULT failCreateHr = E_FAIL;
    HRESULT removedReasonHr = S_OK;

    std::size_t beginCalls = 0;
    std::size_t endCalls = 0;
    std::size_t disjointBeginCount = 0;
    std::size_t disjointEndCount = 0;
    std::size_t timestampBeginCalls = 0;
    std::size_t timestampEndCalls = 0;
    std::size_t getDataCalls = 0;
    std::size_t nonDonotFlushGetDataCalls = 0;
    std::size_t badByteCountCalls = 0;
    std::size_t unknownQueryCalls = 0;
    std::size_t unbalancedBeginErrors = 0;
    std::size_t orphanDisjointEndErrors = 0;

    std::array<int, 512> IssuedSlotHistory{};
    std::size_t IssuedFrameCount = 0;
    std::ptrdiff_t OpenDisjointKey = -1;
    double NowMs = 1000.0;
    double ClockStepMs = 0.0;
    std::size_t ClockCalls = 0;

    HRESULT CreateQuery(const D3D11_QUERY_DESC& desc, ID3D11Query** outQuery) noexcept override
    {
        ++createCalls;
        if (desc.Query == D3D11_QUERY_TIMESTAMP_DISJOINT) ++createdDisjointQueries;
        else if (desc.Query == D3D11_QUERY_TIMESTAMP) ++createdTimestampQueries;

        const long thisCall = static_cast<long>(createCalls);
        if (failCreateAtCall > 0 && thisCall == failCreateAtCall)
        {
            if (outQuery != nullptr)
            {
                *outQuery = nullptr;
            }
            return failCreateHr;
        }
        const HRESULT hr = FactoryDevice->CreateQuery(&desc, outQuery);
        if (SUCCEEDED(hr) && outQuery != nullptr && *outQuery != nullptr
            && createCalls <= kTotalQueryCount)
        {
            KnownQueries[createCalls - 1u] = *outQuery;
        }
        return hr;
    }

    void BeginQuery(ID3D11Query* query) noexcept override
    {
        ++beginCalls;
        const int key = KeyOf(query);
        if (key < 0 || !IsDisjointKey(static_cast<std::size_t>(key)))
        {
            ++timestampBeginCalls;
            return;
        }
        if (OpenDisjointKey != -1)
        {
            ++unbalancedBeginErrors;
        }
        OpenDisjointKey = key;
        if (IssuedFrameCount < IssuedSlotHistory.size())
        {
            IssuedSlotHistory[IssuedFrameCount] = static_cast<int>(key / kQueriesPerSlotTotal);
        }
        ++IssuedFrameCount;
        ++disjointBeginCount;
    }

    void EndQuery(ID3D11Query* query) noexcept override
    {
        ++endCalls;
        const int key = KeyOf(query);
        if (key < 0)
        {
            ++unknownQueryCalls;
            return;
        }
        if (IsDisjointKey(static_cast<std::size_t>(key)))
        {
            if (OpenDisjointKey != key)
            {
                ++orphanDisjointEndErrors;
            }
            else
            {
                OpenDisjointKey = -1;
            }
            ++disjointEndCount;
        }
        else
        {
            ++timestampEndCalls;
        }
    }

    HRESULT GetData(
        ID3D11Query* query,
        void* data,
        std::uint32_t byteCount,
        std::uint32_t flags) noexcept override
    {
        ++getDataCalls;
        if (flags != static_cast<std::uint32_t>(D3D11_ASYNC_GETDATA_DONOTFLUSH))
        {
            ++nonDonotFlushGetDataCalls;
        }
        const int key = KeyOf(query);
        if (key < 0)
        {
            ++unknownQueryCalls;
            return E_INVALIDARG;
        }
        const auto k = static_cast<std::size_t>(key);
        const bool isDisjoint = IsDisjointKey(k);
        const std::uint32_t expectedBytes = isDisjoint
            ? static_cast<std::uint32_t>(sizeof(D3D11_QUERY_DATA_TIMESTAMP_DISJOINT))
            : static_cast<std::uint32_t>(sizeof(std::uint64_t));
        if (byteCount != expectedBytes)
        {
            ++badByteCountCalls;
        }
        ++GetDataCallsPerKey[k];
        const HRESULT hr = GetHr[k];
        if (hr == S_OK && data != nullptr && byteCount == expectedBytes)
        {
            if (isDisjoint)
            {
                std::memcpy(data, &DisjointValues[k], sizeof(D3D11_QUERY_DATA_TIMESTAMP_DISJOINT));
            }
            else
            {
                std::memcpy(data, &TsValues[k], sizeof(std::uint64_t));
            }
        }
        return hr;
    }

    HRESULT GetDeviceRemovedReason() noexcept override
    {
        return removedReasonHr;
    }

    double NowMonotonicMs() noexcept override
    {
        ++ClockCalls;
        const double current = NowMs;
        NowMs += ClockStepMs;
        return current;
    }

    void ResetCallCountersAndScripts() noexcept
    {
        // Preserve KnownQueries/COM ownership arrays; reset observation and scripted readback state.
        for (std::size_t k = 0; k < kTotalQueryCount; ++k)
        {
            GetHr[k] = S_FALSE;
            GetDataCallsPerKey[k] = 0;
            TsValues[k] = 0;
            DisjointValues[k] = D3D11_QUERY_DATA_TIMESTAMP_DISJOINT{};
        }
        GetDataCallsPerKey.fill(0);
        beginCalls = 0;
        endCalls = 0;
        disjointBeginCount = 0;
        disjointEndCount = 0;
        timestampBeginCalls = 0;
        timestampEndCalls = 0;
        getDataCalls = 0;
        nonDonotFlushGetDataCalls = 0;
        badByteCountCalls = 0;
        unknownQueryCalls = 0;
        unbalancedBeginErrors = 0;
        orphanDisjointEndErrors = 0;
        ClockCalls = 0;
    }

    int KeyOf(ID3D11Query* query) const noexcept
    {
        for (std::size_t k = 0; k < kTotalQueryCount; ++k)
        {
            if (KnownQueries[k] != nullptr && KnownQueries[k] == query)
            {
                return static_cast<int>(k);
            }
        }
        return -1;
    }

    static bool IsDisjointKey(std::size_t key) noexcept { return (key % kQueriesPerSlotTotal) == 0; }

    void ScriptSlotComplete(
        std::size_t slot,
        std::uint64_t baseTick,
        std::uint64_t totalSpanTicks,
        std::uint64_t freq,
        bool discrete,
        const std::array<std::uint64_t, kRenderPassCount>& passStartTicks,
        const std::array<std::uint64_t, kRenderPassCount>& passSpanTicks) noexcept
    {
        const std::size_t disKey = DisjointKeyForSlot(slot);
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT d{};
        d.Frequency = freq;
        d.Disjoint = discrete ? TRUE : FALSE;
        DisjointValues[disKey] = d;
        GetHr[disKey] = S_OK;

        GetHr[TsKeyForSlot(slot, kGpuTimerTotalStartIndex)] = S_OK;
        TsValues[TsKeyForSlot(slot, kGpuTimerTotalStartIndex)] = baseTick;
        GetHr[TsKeyForSlot(slot, kGpuTimerTotalEndIndex)] = S_OK;
        TsValues[TsKeyForSlot(slot, kGpuTimerTotalEndIndex)] = baseTick + totalSpanTicks;

        for (std::size_t p = 0; p < kRenderPassCount; ++p)
        {
            GetHr[TsKeyForSlot(slot, 2u * p)] = S_OK;
            TsValues[TsKeyForSlot(slot, 2u * p)] = passStartTicks[p];
            GetHr[TsKeyForSlot(slot, 2u * p + 1u)] = S_OK;
            TsValues[TsKeyForSlot(slot, 2u * p + 1u)] = passStartTicks[p] + passSpanTicks[p];
        }
    }

    void SetAllGetDataHr(HRESULT hr) noexcept
    {
        GetHr.fill(hr);
    }

    bool BalancedDisjoint() const noexcept
    {
        return OpenDisjointKey == -1 && disjointBeginCount == disjointEndCount
            && unbalancedBeginErrors == 0 && orphanDisjointEndErrors == 0
            && timestampBeginCalls == 0 && nonDonotFlushGetDataCalls == 0
            && badByteCountCalls == 0 && unknownQueryCalls == 0;
    }
};

std::array<std::uint64_t, kRenderPassCount> UniformPassStarts(std::uint64_t base) noexcept
{
    std::array<std::uint64_t, kRenderPassCount> arr{};
    for (std::size_t p = 0; p < kRenderPassCount; ++p)
    {
        arr[p] = base + static_cast<std::uint64_t>(p) * 100000ULL;
    }
    return arr;
}

std::array<std::uint64_t, kRenderPassCount> PassSpansMs(
    std::array<double, kRenderPassCount> msValues) noexcept
{
    std::array<std::uint64_t, kRenderPassCount> ticks{};
    for (std::size_t p = 0; p < kRenderPassCount; ++p)
    {
        ticks[p] = static_cast<std::uint64_t>(msValues[p] * 10000.0 + 0.5); // 10 MHz: 1 ms = 10,000 ticks
    }
    return ticks;
}

void RunTimerFrame(
    D3D11GpuTimer& timer,
    BloomMode mode,
    std::uint64_t frameSeq,
    bool commit = true,
    bool abortInstead = false)
{
    timer.BeginFrame(mode, frameSeq);
    if (abortInstead)
    {
        timer.AbortFrameIfActive();
        return;
    }
    const std::size_t passCount = (mode == BloomMode::Classic) ? 2u : kRenderPassCount;
    if (mode == BloomMode::Classic)
    {
        timer.BeginPass(RenderPass::StarSplat);
        timer.EndPass(RenderPass::StarSplat);
        timer.BeginPass(RenderPass::Composite);
        timer.EndPass(RenderPass::Composite);
    }
    else
    {
        for (std::size_t p = 0; p < passCount; ++p)
        {
            timer.BeginPass(static_cast<RenderPass>(p));
            timer.EndPass(static_cast<RenderPass>(p));
        }
    }
    timer.EndGpuTimestamps();
    timer.CommitFrame(commit);
}

struct LocalStatsSource final : IRenderStatisticsSource
{
    RenderStatistics Value{};
    RenderStatistics Snapshot() const noexcept override { return Value; }
};

LONG DeviceRefCount(ID3D11Device* device) noexcept
{
    const LONG ref = device->AddRef();
    device->Release();
    return ref;
}

void RunUnitTimerTests(ID3D11Device* factoryDevice)
{
    // Self-contained Application boundary header test (Core-only IRenderStatisticsSource).
    {
        LocalStatsSource source;
        source.Value.GpuTotalTimeMs = 1.25;
        source.Value.GpuTotalTimeValid = true;
        IRenderStatisticsSource& base = source;
        Check(base.Snapshot().GpuTotalTimeValid && base.Snapshot().GpuTotalTimeMs == 1.25,
              "IRenderStatisticsSource Core-only boundary snapshot virtual dispatch works");
    }

    // Preallocation layout & zero work before BeginFrame.
    {
        FakeTimerBackend fake(factoryDevice);
        D3D11GpuTimer timer;
        const LONG deviceRefBefore = DeviceRefCount(factoryDevice);
        Check(timer.Initialize(factoryDevice, nullptr, &fake).HasError(),
              "timer Initialize rejects null immediate context");
        Check(timer.LiveQueryObjectCount() == 0, "failed null-context Initialize allocates zero queries");

        // Use a real immediate context pointer for Initialize validation (not dereferenced by fake).
        ComPtr<ID3D11DeviceContext> realContext;
        factoryDevice->GetImmediateContext(realContext.GetAddressOf());
        Check(timer.Initialize(factoryDevice, realContext.Get(), &fake).HasValue(),
              "timer Initialize succeeds with fake query backend");
        Check(timer.IsSupported() && timer.IsEnabled(), "timer reports supported and enabled after init");
        Check(timer.LiveQueryObjectCount() == kTotalQueryCount && fake.createCalls == kTotalQueryCount,
              "timer preallocates 4 disjoint + 64 timestamp queries up front");
        Check(fake.createdDisjointQueries == kGpuTimerRingCapacity
                  && fake.createdTimestampQueries == kGpuTimerRingCapacity * kGpuTimerTimestampsPerSlot,
              "preallocated query types match disjoint ring count and 16 timestamps per slot");
        Check(fake.beginCalls == 0 && fake.endCalls == 0 && fake.getDataCalls == 0,
              "Initialize issues zero Begin/End/GetData calls");
        timer.Reset();
        timer.CommitFrame(false);
        Check(DeviceRefCount(factoryDevice) > deviceRefBefore,
              "timer holds preallocated query child COM references on device");

        // First-frame deferred behavior & nonblocking polling on Soft 5 active passes (Upscale folded).
        fake.ClockStepMs = 5.0;
        fake.NowMs = 1000.0;
        RunTimerFrame(timer, BloomMode::SoftHdr, 1);
        RenderStatistics snap1 = timer.GetTimingSnapshot();
        Check(!snap1.FrameTimeValid && snap1.FrameTimeMs == 0.0 && snap1.FramesPerSecond == 0.0,
              "first frame after init has invalid frame time and zero FPS");
        Check(!snap1.GpuTotalTimeValid && snap1.GpuTimingsFrameSequence == 0
                  && !snap1.PassGpuTimeValid[0] && snap1.PassGpuTimeMs[0] == 0.0,
              "first frame has invalid GPU timings because current slot never polled same frame");
        Check(fake.disjointBeginCount == 1 && fake.disjointEndCount == 1 && fake.OpenDisjointKey == -1,
              "frame 1 disjoint Begin/End balanced");
        Check(fake.timestampEndCalls == 12 && fake.timestampBeginCalls == 0,
              "Soft frame issues 12 End-only timestamp queries (10 active pass + 2 total; Upscale skipped), zero timestamp Begin");
        Check(fake.getDataCalls == 0, "frame 1 calls GetData zero times with empty pending ring");

        // Frame 2: slot 0 GetData disjoint S_FALSE -> no spin, stays pending, frame 2 issues into slot 1.
        const std::size_t getBeforeFrame2 = fake.getDataCalls;
        RunTimerFrame(timer, BloomMode::SoftHdr, 2);
        Check(fake.getDataCalls - getBeforeFrame2 == 1 && fake.GetDataCallsPerKey[DisjointKeyForSlot(0)] == 1,
              "pending S_FALSE slot polled with exactly one disjoint GetData per frame (no spin)");
        Check(fake.disjointBeginCount == 2 && fake.disjointEndCount == 2,
              "frame 2 uses second ring slot with balanced disjoint");

        // Script slot 0 complete Soft timing -> frame 3 poll publishes whole set with source seq 1.
        const auto starts = UniformPassStarts(1000000ULL);
        std::array<double, kRenderPassCount> passMsValues = {0.20, 0.10, 0.15, 0.15, 0.10, 0.30};
        const auto passSpans = PassSpansMs(passMsValues);
        fake.ScriptSlotComplete(0, 1000000ULL, 150000ULL, kTestFreq, false, starts, passSpans);
        RunTimerFrame(timer, BloomMode::SoftHdr, 3);
        const RenderStatistics snap3 = timer.GetTimingSnapshot();
        Check(snap3.GpuTotalTimeValid && snap3.HasGpuTimings(),
              "complete non-disjoint slot publishes GpuTotalTimeValid on a later frame");
        CheckNear(snap3.GpuTotalTimeMs, 15.0, 1e-12, "GPU total equals (totalEnd-totalStart)*1000/Frequency");
        Check(snap3.GpuTimingsFrameSequence == 1,
              "published GPU set identifies its source frame sequence via GpuTimingsFrameSequence");
        bool allPassValid = true;
        for (std::size_t p = 0; p < kRenderPassCount; ++p)
        {
            if (p == static_cast<std::size_t>(RenderPass::Upscale))
            {
                if (snap3.PassGpuTimeValid[p] || snap3.PassGpuTimeMs[p] != 0.0)
                {
                    allPassValid = false;
                }
            }
            else if (!snap3.PassGpuTimeValid[p]
                || std::fabs(snap3.PassGpuTimeMs[p] - passMsValues[p]) > 1e-12)
            {
                allPassValid = false;
            }
        }
        Check(allPassValid, "five active Soft per-pass timings match exact scripted ms and folded Upscale invalid/zero");
        Check(snap3.FrameTimeValid && snap3.FrameTimeMs > 0.0 && snap3.FramesPerSecond > 0.0,
              "frame clock valid on third committed frame with monotonic dt");
        Check(fake.BalancedDisjoint(), "fake backend protocol checks clean through frame 3");
    }
    // Preallocation leak check across timer lifetime on real WARP device.
    {
        ComPtr<ID3D11DeviceContext> realContext;
        factoryDevice->GetImmediateContext(realContext.GetAddressOf());
        const LONG refBeforeTimer = DeviceRefCount(factoryDevice);
        {
            FakeTimerBackend fake(factoryDevice);
            D3D11GpuTimer timer;
            Check(timer.Initialize(factoryDevice, realContext.Get(), &fake).HasValue(),
                  "timer init for lifetime check succeeds");
            Check(DeviceRefCount(factoryDevice) > refBeforeTimer,
                  "preallocated queries hold device references while timer alive");
            timer.Reset();
            timer.SetEnabled(false);
            timer.SetEnabled(true);
            Check(timer.LiveQueryObjectCount() == kTotalQueryCount,
                  "Reset and enable toggles retain bounded preallocated query pool without reallocating");
        }
        Check(DeviceRefCount(factoryDevice) == refBeforeTimer,
              "timer destructor releases all preallocated query COM references");
    }

    // Classic vs Soft pass masks and inactive Soft pass zeroing.
    {
        ComPtr<ID3D11DeviceContext> realContext;
        factoryDevice->GetImmediateContext(realContext.GetAddressOf());
        FakeTimerBackend fake(factoryDevice);
        D3D11GpuTimer timer;
        Check(timer.Initialize(factoryDevice, realContext.Get(), &fake).HasValue(), "Classic mask timer init");
        RunTimerFrame(timer, BloomMode::Classic, 1);
        Check(fake.timestampEndCalls == 6,
              "Classic frame issues 6 timestamps (StarSplat 2 + Composite 2 + total 2)");

        std::array<double, kRenderPassCount> passMs = {0.5, 0.99, 0.99, 0.99, 0.99, 1.5};
        fake.ScriptSlotComplete(0, 2000000ULL, 30000ULL, kTestFreq, false,
                                UniformPassStarts(2000000ULL), PassSpansMs(passMs));
        RunTimerFrame(timer, BloomMode::Classic, 2); // frame 3 will publish slot 0 at its start poll
        fake.SetAllGetDataHr(S_FALSE); // frame 2's own slot 1 not ready yet
        RunTimerFrame(timer, BloomMode::Classic, 3);
        const RenderStatistics classicSnap = timer.GetTimingSnapshot();
        Check(classicSnap.GpuTotalTimeValid && classicSnap.GpuTimingsFrameSequence == 1,
              "Classic completed slot 0 published");
        Check(classicSnap.PassGpuTimeValid[0] && classicSnap.PassGpuTimeValid[5]
                  && !classicSnap.PassGpuTimeValid[1] && !classicSnap.PassGpuTimeValid[2]
                  && !classicSnap.PassGpuTimeValid[3] && !classicSnap.PassGpuTimeValid[4],
              "Classic marks only StarSplat and Composite pass flags valid");
        Check(classicSnap.PassGpuTimeMs[1] == 0.0 && classicSnap.PassGpuTimeMs[2] == 0.0
                  && classicSnap.PassGpuTimeMs[3] == 0.0 && classicSnap.PassGpuTimeMs[4] == 0.0,
              "Classic inactive Soft pass values are exact zero");
        CheckNear(classicSnap.PassGpuTimeMs[0], 0.5, 1e-12, "Classic StarSplat pass time exact");
        CheckNear(classicSnap.PassGpuTimeMs[5], 1.5, 1e-12, "Classic Composite pass time exact");
        CheckNear(classicSnap.GpuTotalTimeMs, 3.0, 1e-12, "Classic GPU total from total bracket exact");
        // Verify inactive pass timestamps were never read via GetData for slot 0 (ts indices 2,3,4,5,6,7,8,9).
        bool inactiveNeverRead = true;
        for (std::size_t tsIdx = 2; tsIdx <= 9; ++tsIdx)
        {
            if (fake.GetDataCallsPerKey[TsKeyForSlot(0, tsIdx)] != 0) inactiveNeverRead = false;
        }
        Check(inactiveNeverRead, "timer never calls GetData on inactive Classic pass timestamps");
    }

    // Disjoint Discrete, Frequency==0, negative interval, incomplete timestamp -> whole set rejected.
    {
        ComPtr<ID3D11DeviceContext> realContext;
        factoryDevice->GetImmediateContext(realContext.GetAddressOf());
        FakeTimerBackend fake(factoryDevice);
        D3D11GpuTimer timer;
        timer.Initialize(factoryDevice, realContext.Get(), &fake);

        // Publish baseline valid slot 0 first.
        std::array<double, kRenderPassCount> baseMs = {0.1, 0.1, 0.1, 0.1, 0.1, 0.1};
        fake.ScriptSlotComplete(0, 100000ULL, 200000ULL, kTestFreq, false,
                                UniformPassStarts(100000ULL), PassSpansMs(baseMs));
        RunTimerFrame(timer, BloomMode::SoftHdr, 1);
        RunTimerFrame(timer, BloomMode::SoftHdr, 2); // polls slot 0 -> baseline valid seq 1
        fake.SetAllGetDataHr(S_FALSE);
        const RenderStatistics retainedBaseline = timer.GetTimingSnapshot();
        Check(retainedBaseline.GpuTotalTimeValid && retainedBaseline.GpuTimingsFrameSequence == 1,
              "baseline valid GPU snapshot established before invalid-slot cases");

        // Fresh timer per rejection case so each target slot's pending state is isolated.
        auto runSingleRejectionCase = [&](auto mutator, const char* label)
        {
            FakeTimerBackend f(factoryDevice);
            D3D11GpuTimer t;
            t.Initialize(factoryDevice, realContext.Get(), &f);
            f.ScriptSlotComplete(0, 700000ULL, 200000ULL, kTestFreq, false,
                                 UniformPassStarts(700000ULL), PassSpansMs(baseMs));
            // Also make it the *retained* prior valid snapshot first via second run on same timer:
            RunTimerFrame(t, BloomMode::SoftHdr, 1); // slot 0 issued
            RunTimerFrame(t, BloomMode::SoftHdr, 2); // polls slot 0 -> valid seq 1, issues slot 1
            f.SetAllGetDataHr(S_FALSE); // clear so only slot 1 scripted below matters
            f.GetDataCallsPerKey.fill(0);
            // Script slot 1 (issued on frame 2) for target condition; frame 3 polls slot 1 and slot 0 (already consumed Pending=false).
            f.ScriptSlotComplete(1, 900000ULL, 200000ULL, kTestFreq, false,
                                 UniformPassStarts(900000ULL), PassSpansMs(baseMs));
            mutator(f, 1);
            RunTimerFrame(t, BloomMode::SoftHdr, 3);
            const RenderStatistics after = t.GetTimingSnapshot();
            Check(after.GpuTotalTimeValid && after.GpuTimingsFrameSequence == 1
                      && std::fabs(after.PassGpuTimeMs[2] - baseMs[2]) < 1e-12,
                  label);
        };

        runSingleRejectionCase([](FakeTimerBackend& f, std::size_t slot)
        {
            f.DisjointValues[DisjointKeyForSlot(slot)].Disjoint = TRUE;
        }, "Discrete==TRUE frame discarded without overwriting prior valid GPU snapshot");

        runSingleRejectionCase([](FakeTimerBackend& f, std::size_t slot)
        {
            f.DisjointValues[DisjointKeyForSlot(slot)].Frequency = 0;
        }, "Frequency==0 frame discarded without dividing by zero or overwriting prior valid");

        runSingleRejectionCase([](FakeTimerBackend& f, std::size_t slot)
        {
            f.TsValues[TsKeyForSlot(slot, 3)] = f.TsValues[TsKeyForSlot(slot, 2)] - 10ULL;
        }, "negative per-pass timestamp delta rejects whole set (prior valid retained, no clamped value)");

        runSingleRejectionCase([](FakeTimerBackend& f, std::size_t slot)
        {
            f.TsValues[TsKeyForSlot(slot, kGpuTimerTotalEndIndex)]
                = f.TsValues[TsKeyForSlot(slot, kGpuTimerTotalStartIndex)] - 5ULL;
        }, "negative total interval rejects whole set");

        runSingleRejectionCase([](FakeTimerBackend& f, std::size_t slot)
        {
            f.GetHr[TsKeyForSlot(slot, 7)] = S_FALSE; // one active pass timestamp incomplete
        }, "incomplete active timestamp result leaves prior valid snapshot intact without partial publish");

        // Fresh timer with NO prior valid set: disjoint & incomplete leave flags false and values 0 (no fabricated 0 valid).
        {
            FakeTimerBackend f(factoryDevice);
            D3D11GpuTimer t;
            t.Initialize(factoryDevice, realContext.Get(), &f);
            f.ScriptSlotComplete(0, 10000ULL, 20000ULL, kTestFreq, true, // disjoint frame 1
                                 UniformPassStarts(10000ULL), PassSpansMs(baseMs));
            RunTimerFrame(t, BloomMode::SoftHdr, 1);
            RunTimerFrame(t, BloomMode::SoftHdr, 2);
            f.SetAllGetDataHr(S_FALSE);
            const RenderStatistics noPrior = t.GetTimingSnapshot();
            Check(!noPrior.GpuTotalTimeValid && !noPrior.HasGpuTimings()
                      && noPrior.GpuTimingsFrameSequence == 0 && noPrior.GpuTotalTimeMs == 0.0,
                  "disjoint frame with no prior valid set leaves GPU flags false and values zero");
        }
    }

    // Ring saturation: all 4 slots pending with S_FALSE -> 5th frame issues zero queries and zero GetData spin.
    {
        ComPtr<ID3D11DeviceContext> realContext;
        factoryDevice->GetImmediateContext(realContext.GetAddressOf());
        FakeTimerBackend fake(factoryDevice);
        D3D11GpuTimer timer;
        timer.Initialize(factoryDevice, realContext.Get(), &fake);
        fake.ClockStepMs = 10.0;
        fake.SetAllGetDataHr(S_FALSE);
        for (std::uint64_t f = 1; f <= 4; ++f)
        {
            RunTimerFrame(timer, BloomMode::SoftHdr, f);
        }
        Check(fake.disjointBeginCount == 4 && fake.disjointEndCount == 4,
              "first 4 frames fill bounded in-flight ring of 4 slots");
        const std::size_t getBeforeSat = fake.getDataCalls;
        RunTimerFrame(timer, BloomMode::SoftHdr, 5);
        Check(fake.disjointBeginCount == 4 && fake.disjointEndCount == 4 && fake.timestampEndCalls == 48,
              "saturated ring skips new GPU query issue on frame 5 (4*14 timestamp Ends only)");
        Check(fake.getDataCalls - getBeforeSat == 4, // 4 pending disjoint GetData polls, zero extra spin loops
              "saturated poll performs at most one nonblocking disjoint GetData per pending slot");
        const RenderStatistics satSnap = timer.GetTimingSnapshot();
        Check(satSnap.FrameTimeValid && std::fabs(satSnap.FrameTimeMs - 10.0) < 1e-9,
              "frame time clock still updates normally while GPU ring is saturated");

        // Complete all 4 slots -> next frame drains and resumes issuing.
        const auto spans = PassSpansMs({0.1, 0.1, 0.1, 0.1, 0.1, 0.1});
        for (std::size_t s = 0; s < 4; ++s)
        {
            fake.ScriptSlotComplete(s, 1000000ULL + s * 100000ULL, 150000ULL, kTestFreq, false,
                                    UniformPassStarts(1000000ULL + s * 100000ULL), spans);
        }
        RunTimerFrame(timer, BloomMode::SoftHdr, 6);
        const RenderStatistics afterDrain = timer.GetTimingSnapshot();
        Check(afterDrain.GpuTotalTimeValid && fake.disjointBeginCount == 5,
              "ring resumes issuing queries after pending slots complete");
        Check(afterDrain.GpuTimingsFrameSequence == 4,
              "multiple completed slots in one poll publish newest by submission/frame identity (frame 4)");
        Check(fake.BalancedDisjoint(), "disjoint Begin/End balanced after saturation and drain");
    }

    // Retained newest-complete selection independent of ring slot array order.
    {
        ComPtr<ID3D11DeviceContext> realContext;
        factoryDevice->GetImmediateContext(realContext.GetAddressOf());
        FakeTimerBackend fake(factoryDevice);
        D3D11GpuTimer timer;
        timer.Initialize(factoryDevice, realContext.Get(), &fake);
        const auto spans = PassSpansMs({0.1, 0.1, 0.1, 0.1, 0.1, 0.1});
        // Fill ring 4 with seq 1..4 (slots 0..3). Make slot 0 (seq 1) and slot 3 (seq 4) ready, leave 1,2 S_FALSE.
        fake.SetAllGetDataHr(S_FALSE);
        for (std::uint64_t f = 1; f <= 4; ++f) RunTimerFrame(timer, BloomMode::SoftHdr, f);
        fake.ScriptSlotComplete(3, 900000ULL, 200000ULL, kTestFreq, false, UniformPassStarts(900000ULL), spans);
        fake.ScriptSlotComplete(0, 100000ULL, 200000ULL, kTestFreq, false, UniformPassStarts(100000ULL), spans);
        // Frame 5 polls and picks slot 4? Ring free slots 0 and 3 were freed in poll -> picks free slot (cursor wrapped to 0).
        RunTimerFrame(timer, BloomMode::SoftHdr, 5);
        const RenderStatistics newest = timer.GetTimingSnapshot();
        Check(newest.GpuTotalTimeValid && newest.GpuTimingsFrameSequence == 4,
              "out-of-order completion in single poll selects highest SubmissionIndex/frame 4 (slot 3 scanned after slot 0)");
    }

    // Disabled / re-enabled / Reset / aborted mid-frame behavior and clock rules (D8 MODIFY).
    {
        ComPtr<ID3D11DeviceContext> realContext;
        factoryDevice->GetImmediateContext(realContext.GetAddressOf());
        FakeTimerBackend fake(factoryDevice);
        D3D11GpuTimer timer;
        timer.Initialize(factoryDevice, realContext.Get(), &fake);
        fake.ClockStepMs = 4.0; // exact 4 ms dt -> FrameTime = 4, FPS = 250

        // Frame clock: exact positive dt, dt==0 invalid, negative dt invalid, NaN invalid.
        fake.ClockStepMs = 0.0;
        fake.NowMs = 500.0;
        RunTimerFrame(timer, BloomMode::Classic, 1);
        fake.NowMs = 500.0; // same timestamp -> dt = 0 on frame 2 -> invalid
        RunTimerFrame(timer, BloomMode::Classic, 2);
        Check(!timer.GetTimingSnapshot().FrameTimeValid && timer.GetTimingSnapshot().FramesPerSecond == 0.0,
              "dt==0 frame leaves FrameTimeValid false and FPS zero (D8 MODIFY)");
        fake.NowMs = 497.5; // negative dt -> invalid
        RunTimerFrame(timer, BloomMode::Classic, 3);
        Check(!timer.GetTimingSnapshot().FrameTimeValid && timer.GetTimingSnapshot().FrameTimeMs == 0.0,
              "negative dt frame leaves FrameTimeValid false");
        fake.NowMs = std::numeric_limits<double>::quiet_NaN();
        RunTimerFrame(timer, BloomMode::Classic, 4);
        Check(!timer.GetTimingSnapshot().FrameTimeValid && timer.GetTimingSnapshot().FramesPerSecond == 0.0,
              "NaN dt frame leaves FrameTimeValid false");
        fake.NowMs = 600.0;
        fake.ClockStepMs = 5.0;
        RunTimerFrame(timer, BloomMode::Classic, 5); // dt from last committed 497.5? Commit on NaN frame committed LastSample=NaN -> dt NaN invalid on frame 5!
        Check(!timer.GetTimingSnapshot().FrameTimeValid,
              "clock after NaN committed sample stays invalid until next clean pair");
        RunTimerFrame(timer, BloomMode::Classic, 6); // LastSample now 605 (frame 5 committed 605) -> dt 5 valid
        Check(timer.GetTimingSnapshot().FrameTimeValid && std::fabs(timer.GetTimingSnapshot().FrameTimeMs - 5.0) < 1e-9,
              "clock recovers on next clean pair after NaN");

        // Failed/aborted Render commit does not update LastSample: set known clean pair then abort.
        timer.Reset();
        fake.NowMs = 1000.0;
        fake.ClockStepMs = 0.0;
        RunTimerFrame(timer, BloomMode::Classic, 10); // first after reset -> invalid, LastSample=1000
        Check(!timer.GetTimingSnapshot().FrameTimeValid, "Reset clears frame clock history -> first frame invalid");
        fake.NowMs = 1020.0;
        // BeginFrame opens disjoint; abort without commit -> LastSample must stay 1000.
        timer.BeginFrame(BloomMode::Classic, 11);
        timer.BeginPass(RenderPass::StarSplat);
        timer.EndPass(RenderPass::StarSplat);
        timer.AbortFrameIfActive();
        Check(fake.OpenDisjointKey == -1 && fake.BalancedDisjoint(),
              "AbortFrameIfActive mid-frame closes open disjoint query (balanced Begin/End)");
        fake.NowMs = 1030.0; // next committed frame must measure 1030 - 1000 = 30 ms, not from aborted 1020
        RunTimerFrame(timer, BloomMode::Classic, 12);
        const RenderStatistics afterAbort = timer.GetTimingSnapshot();
        Check(afterAbort.FrameTimeValid && std::fabs(afterAbort.FrameTimeMs - 30.0) < 1e-9,
              "aborted frame does not commit clock sample; next success measures from last successful sample");
        Check(fake.BalancedDisjoint(), "disjoint balanced after mid-frame abort and subsequent success");

        // Aborted slot is never polled/read back: script all GetData S_OK, aborted slot has no Pending flag.
        fake.SetAllGetDataHr(S_OK);
        timer.SetEnabled(false);
        Check(!timer.IsEnabled() && !timer.GetTimingSnapshot().GpuTotalTimeValid
                  && timer.GetTimingSnapshot().GpuTimingsFrameSequence == 0,
              "SetEnabled(false) clears GPU timing snapshot immediately");
        const std::size_t beginBeforeDisabled = fake.beginCalls;
        const std::size_t getBeforeDisabled = fake.getDataCalls;
        fake.NowMs = 1060.0; // +30 ms from last committed 1030 sample -> exact 30 ms dt
        timer.BeginFrame(BloomMode::SoftHdr, 20);
        for (std::size_t p = 0; p < kRenderPassCount; ++p)
        {
            timer.BeginPass(static_cast<RenderPass>(p));
            timer.EndPass(static_cast<RenderPass>(p));
        }
        timer.EndGpuTimestamps();
        timer.CommitFrame(true);
        Check(fake.beginCalls == beginBeforeDisabled && fake.getDataCalls == getBeforeDisabled,
              "disabled timer issues zero GPU queries and performs zero GetData calls");
        RenderStatistics disabledFrame = timer.GetTimingSnapshot();
        disabledFrame.FrameSequence = 20;
        Check(disabledFrame.FrameTimeValid && std::fabs(disabledFrame.FrameTimeMs - 30.0) < 1e-9
                  && !disabledFrame.GpuTotalTimeValid && disabledFrame.GpuTotalTimeMs == 0.0,
              "frame clock continues while GPU timing disabled and GPU values stay invalid/zero");

        timer.SetEnabled(true);
        Check(timer.IsEnabled() && !timer.GetTimingSnapshot().GpuTotalTimeValid,
              "re-enabling GPU timing starts clean with GPU validity false until fresh result");
        const std::size_t beginAfterEnable = fake.beginCalls;
        RunTimerFrame(timer, BloomMode::Classic, 21);
        Check(fake.beginCalls == beginAfterEnable + 1, "re-enabled timer issues next frame queries");
        fake.SetAllGetDataHr(S_FALSE);

        // Reset drops pending tracking without reading: subsequent S_OK on old pending queries ignored.
        timer.Reset();
        fake.SetAllGetDataHr(S_OK);
        const std::size_t getBeforeAfterReset = fake.getDataCalls;
        RunTimerFrame(timer, BloomMode::Classic, 1); // first after reset -> no pending prior slots -> 0 GetData
        Check(fake.getDataCalls == getBeforeAfterReset,
              "Reset drops pending slot tracking without issuing GetData on stale pre-reset slots");
        Check(timer.GetTimingSnapshot().FrameSequence == 0 && timer.LiveQueryObjectCount() == kTotalQueryCount,
              "timer GetTimingSnapshot leaves FrameSequence untouched and keeps preallocated queries");
    }

    // Query failures: runtime non-removal GetData failure disables timing gracefully; removal latches.
    {
        ComPtr<ID3D11DeviceContext> realContext;
        factoryDevice->GetImmediateContext(realContext.GetAddressOf());
        // Non-removal failure during GetData on disjoint.
        {
            FakeTimerBackend fake(factoryDevice);
            D3D11GpuTimer timer;
            timer.Initialize(factoryDevice, realContext.Get(), &fake);
            RunTimerFrame(timer, BloomMode::SoftHdr, 1);
            fake.GetHr[DisjointKeyForSlot(0)] = static_cast<HRESULT>(E_FAIL);
            fake.removedReasonHr = S_OK;
            RunTimerFrame(timer, BloomMode::SoftHdr, 2); // poll slot 0 fails non-removal -> disables GPU timing
            const RenderStatistics s = timer.GetTimingSnapshot();
            Check(!timer.IsSupported() && !timer.HasDeviceRemovedError()
                      && !s.GpuTotalTimeValid && !s.PassGpuTimeValid[0] && s.GpuTotalTimeMs == 0.0,
                  "non-removal GetData failure disables GPU timing without device-removal error");
            const std::size_t beginAfterFail = fake.beginCalls;
            const std::size_t getAfterFail = fake.getDataCalls;
            fake.NowMs += 50.0;
            fake.ClockStepMs = 0.0;
            RunTimerFrame(timer, BloomMode::SoftHdr, 3);
            Check(fake.beginCalls == beginAfterFail && fake.getDataCalls == getAfterFail
                      && timer.GetTimingSnapshot().FrameTimeValid,
                  "after non-removal query failure timer stops GPU queries/GetData while frame clock continues");
            Check(fake.BalancedDisjoint(), "disjoint balanced after runtime GetData failure");
        }
        // Removal HRESULT from GetData.
        {
            FakeTimerBackend fake(factoryDevice);
            D3D11GpuTimer timer;
            timer.Initialize(factoryDevice, realContext.Get(), &fake);
            RunTimerFrame(timer, BloomMode::SoftHdr, 1);
            fake.GetHr[DisjointKeyForSlot(0)] = static_cast<HRESULT>(DXGI_ERROR_DEVICE_REMOVED);
            fake.removedReasonHr = static_cast<HRESULT>(DXGI_ERROR_DEVICE_REMOVED);
            RunTimerFrame(timer, BloomMode::SoftHdr, 2);
            Check(timer.HasDeviceRemovedError()
                      && timer.DeviceRemovedPlatformCode() == static_cast<long>(DXGI_ERROR_DEVICE_REMOVED)
                      && !timer.GetTimingSnapshot().GpuTotalTimeValid,
                  "GetData DEVICE_REMOVED sets timer device-removed flag and platform code");
            fake.SetAllGetDataHr(S_OK);
            const std::size_t beginAfterRemoval = fake.beginCalls;
            RunTimerFrame(timer, BloomMode::SoftHdr, 3);
            Check(fake.beginCalls == beginAfterRemoval,
                  "timer never issues queries again after device removal detected");
        }
        // Removal reason failed while timestamp GetData fails with generic E_FAIL.
        {
            FakeTimerBackend fake(factoryDevice);
            D3D11GpuTimer timer;
            timer.Initialize(factoryDevice, realContext.Get(), &fake);
            RunTimerFrame(timer, BloomMode::SoftHdr, 1);
            fake.ScriptSlotComplete(0, 10000ULL, 20000ULL, kTestFreq, false,
                                    UniformPassStarts(10000ULL), PassSpansMs({0.1,0.1,0.1,0.1,0.1,0.1}));
            fake.GetHr[TsKeyForSlot(0, kGpuTimerTotalStartIndex)] = static_cast<HRESULT>(E_FAIL);
            fake.removedReasonHr = static_cast<HRESULT>(DXGI_ERROR_DEVICE_RESET);
            RunTimerFrame(timer, BloomMode::SoftHdr, 2);
            Check(timer.HasDeviceRemovedError(), "failed GetDeviceRemovedReason latches removal even on generic GetData E_FAIL");
        }
        // CreateQuery failure resource rollback & non-fatal unsupported vs removal fatal.
        for (const long failCall : {1L, 17L, 23L, 67L, 68L})
        {
            const LONG refBefore = DeviceRefCount(factoryDevice);
            {
                FakeTimerBackend fake(factoryDevice);
                D3D11GpuTimer timer;
                fake.failCreateAtCall = failCall;
                fake.failCreateHr = static_cast<HRESULT>(E_FAIL);
                const auto initRes = timer.Initialize(factoryDevice, realContext.Get(), &fake);
                Check(initRes.HasValue() && !timer.IsSupported() && timer.LiveQueryObjectCount() == 0,
                      "CreateQuery non-removal failure returns Success with unsupported timer and full rollback");
                Check(DeviceRefCount(factoryDevice) == refBefore,
                      "partial CreateQuery failure leaves zero leaked device child references");
                const std::size_t beginBefore = fake.beginCalls;
                RunTimerFrame(timer, BloomMode::SoftHdr, 1);
                Check(fake.beginCalls == beginBefore && !timer.GetTimingSnapshot().GpuTotalTimeValid,
                      "unsupported-after-rollback timer issues zero queries and zeroes GPU validity");
            }
            Check(DeviceRefCount(factoryDevice) == refBefore, "device refcount baseline preserved after timer scope");
        }
        {
            const LONG refBefore = DeviceRefCount(factoryDevice);
            FakeTimerBackend fake(factoryDevice);
            D3D11GpuTimer timer;
            fake.failCreateAtCall = 40L;
            fake.failCreateHr = static_cast<HRESULT>(DXGI_ERROR_DEVICE_HUNG);
            fake.removedReasonHr = static_cast<HRESULT>(DXGI_ERROR_DEVICE_HUNG);
            const auto initRes = timer.Initialize(factoryDevice, realContext.Get(), &fake);
            Check(initRes.HasError() && initRes.Error().Code == ErrorCode::DeviceRemoved
                      && timer.LiveQueryObjectCount() == 0,
                  "CreateQuery failure with device removal returns ErrorCode::DeviceRemoved failure and rolls back");
            Check(DeviceRefCount(factoryDevice) == refBefore,
                  "device-removal CreateQuery failure leaves zero leaked query references");
        }
        // Incomplete pass mask at CommitFrame: skipping EndPass for one Soft pass never marks slot Pending.
        {
            FakeTimerBackend fake(factoryDevice);
            D3D11GpuTimer timer;
            timer.Initialize(factoryDevice, realContext.Get(), &fake);
            timer.BeginFrame(BloomMode::SoftHdr, 1);
            for (std::size_t p = 0; p < kRenderPassCount; ++p)
            {
                timer.BeginPass(static_cast<RenderPass>(p));
                if (p != 3) timer.EndPass(static_cast<RenderPass>(p)); // skip VerticalBlur end
            }
            timer.EndGpuTimestamps();
            timer.CommitFrame(true);
            fake.ScriptSlotComplete(0, 100000ULL, 200000ULL, kTestFreq, false,
                                    UniformPassStarts(100000ULL), PassSpansMs({0.1,0.1,0.1,0.1,0.1,0.1}));
            RunTimerFrame(timer, BloomMode::Classic, 2); // polls pending slots: incomplete slot 0 not pending -> never read
            Check(fake.GetDataCallsPerKey[DisjointKeyForSlot(0)] == 0 && !timer.GetTimingSnapshot().GpuTotalTimeValid,
                  "incomplete pass timestamp mask slot never marked pending or read back");
        }
        // Zero heap allocations on timer hot path including fake backend operations.
        {
            FakeTimerBackend fake(factoryDevice);
            D3D11GpuTimer timer;
            timer.Initialize(factoryDevice, realContext.Get(), &fake);
            fake.ScriptSlotComplete(0, 100000ULL, 200000ULL, kTestFreq, false,
                                    UniformPassStarts(100000ULL), PassSpansMs({0.2,0.2,0.2,0.2,0.2,0.2}));
            fake.ClockStepMs = 16.0;
            for (int w = 0; w < 20; ++w) RunTimerFrame(timer, BloomMode::SoftHdr, static_cast<std::uint64_t>(w + 1));
            fake.ScriptSlotComplete(0, 100000ULL, 200000ULL, kTestFreq, false,
                                    UniformPassStarts(100000ULL), PassSpansMs({0.2,0.2,0.2,0.2,0.2,0.2}));
            fake.GetDataCallsPerKey.fill(0);
            TAllocationCount = 0;
            TCountAllocations = true;
            for (int i = 0; i < 300; ++i)
            {
                timer.SetEnabled((i % 7) != 3);
                RunTimerFrame(timer, (i % 2 == 0) ? BloomMode::Classic : BloomMode::SoftHdr,
                              static_cast<std::uint64_t>(1000 + i));
                RenderStatistics st = timer.GetTimingSnapshot();
                RenderStatistics target{};
                target.FrameSequence = 7;
                timer.ApplyToStatistics(target);
                (void)st;
            }
            timer.SetEnabled(false);
            TCountAllocations = false;
            Check(TAllocationCount == 0, "zero C++ heap allocations over 300 timer frames with SetEnabled/poll/apply");
            Check(fake.BalancedDisjoint(), "fake disjoint Begin/End balanced across 300-frame allocation loop");
        }
    }
}

struct SimpleRenderTarget
{
    ComPtr<ID3D11Texture2D> Texture;
    ComPtr<ID3D11RenderTargetView> Rtv;
    ComPtr<ID3D11Texture2D> Staging;
    std::uint32_t Width = 0;
    std::uint32_t Height = 0;
};

bool CreateSimpleRenderTarget(ID3D11Device* device, std::uint32_t width, std::uint32_t height, SimpleRenderTarget& out)
{
    out.Width = width;
    out.Height = height;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, out.Texture.GetAddressOf())))
    {
        return false;
    }
    if (FAILED(device->CreateRenderTargetView(out.Texture.Get(), nullptr, out.Rtv.GetAddressOf())))
    {
        return false;
    }
    D3D11_TEXTURE2D_DESC stagingDesc = desc;
    stagingDesc.Usage = D3D11_USAGE_STAGING;
    stagingDesc.BindFlags = 0;
    stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    return SUCCEEDED(device->CreateTexture2D(&stagingDesc, nullptr, out.Staging.GetAddressOf()));
}

bool ReadTargetPixelsSimple(
    ID3D11DeviceContext* context,
    SimpleRenderTarget& rt,
    std::vector<float>& outPixels)
{
    context->CopyResource(rt.Staging.Get(), rt.Texture.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(rt.Staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)) || mapped.pData == nullptr)
    {
        return false;
    }
    outPixels.resize(static_cast<std::size_t>(rt.Width) * static_cast<std::size_t>(rt.Height) * 4u);
    const std::size_t rowBytes = static_cast<std::size_t>(rt.Width) * 4u * sizeof(float);
    for (std::uint32_t y = 0; y < rt.Height; ++y)
    {
        std::memcpy(
            outPixels.data() + static_cast<std::size_t>(y) * rt.Width * 4u,
            static_cast<const std::uint8_t*>(mapped.pData) + static_cast<std::size_t>(y) * mapped.RowPitch,
            rowBytes);
    }
    context->Unmap(rt.Staging.Get(), 0);
    return true;
}

void GpuSyncStagingCopyForTest(ID3D11DeviceContext* context, SimpleRenderTarget& rt)
{
    context->CopyResource(rt.Staging.Get(), rt.Texture.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(context->Map(rt.Staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)))
    {
        context->Unmap(rt.Staging.Get(), 0);
    }
}

Catalog MakeSyntheticCatalog(std::size_t starCount, const char* name)
{
    CatalogMetadata meta{};
    meta.DisplayName = name;
    meta.Origin = CatalogOrigin::Synthetic;
    meta.ReadOnly = false;
    meta.HeroCount = 0;
    std::vector<StarRecord> stars;
    stars.reserve(starCount);
    for (std::size_t i = 0; i < starCount; ++i)
    {
        const float angle = static_cast<float>(i) * 2.39996323F;
        const float radius = 0.02F + 0.45F * static_cast<float>((i * 37u) % 1000u) / 1000.0F;
        const float x = radius * std::cos(angle);
        const float y = radius * std::sin(angle);
        Vector3 dir = Vector3{x, y, 1.0F}.Normalized().value_or(Vector3{0.0F, 0.0F, 1.0F});
        StarRecord star{};
        star.Id = SourceRecordId{CatalogOrigin::Synthetic, static_cast<std::uint64_t>(i + 1u)};
        star.DistancePc = std::nullopt;
        star.SpectralType = SpectralType::G;
        star.Flags = StarFlags::None;
        star.Direction = dir;
        star.ApparentMagnitude = 1.0F + 4.0F * static_cast<float>(i % 100u) / 100.0F;
        star.Color = Color3{1.0F, 1.0F, 1.0F};
        star.TemperatureK = 5778.0F;
        stars.push_back(star);
    }
    return Catalog(CatalogId{4242ULL, 7777ULL}, meta, std::move(stars));
}

RenderSettings TimingTestSettings(BloomMode bloom)
{
    RenderSettings s{};
    s.Bloom = bloom;
    s.BloomIntensity = 0.5F;
    s.BloomThreshold = 0.08F;
    s.Exposure = 3.0F;
    return s;
}

std::string WideToUtf8(const wchar_t* wide)
{
    if (wide == nullptr) return std::string();
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 1) return std::string();
    std::string out(static_cast<std::size_t>(needed - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide, -1, out.data(), needed, nullptr, nullptr);
    return out;
}

void RunIntegratedRendererTimerTests(ID3D11Device* device, ID3D11DeviceContext* context)
{
    const Catalog catalog = MakeSyntheticCatalog(4096, "C37 Integrated Test Sky");
    RenderSettings classicSettings = TimingTestSettings(BloomMode::Classic);
    Camera cam{};

    SimpleRenderTarget rtA{}, rtB{};
    Check(CreateSimpleRenderTarget(device, 128, 128, rtA) && CreateSimpleRenderTarget(device, 128, 128, rtB),
          "integrated 128x128 render target fixtures created");

    FakeTimerBackend fake(device);
    auto fakeRendererResult = Testing::CreateWithGpuTimerBackendForTesting(device, context, &fake);
    Check(fakeRendererResult.HasValue() && fakeRendererResult.Value() != nullptr,
          "D3D11Renderer integrated factory with fake timer backend succeeds");
    auto normalRendererResult = D3D11Renderer::Create(device, context);
    Check(normalRendererResult.HasValue(), "reference D3D11Renderer Create succeeds");
    if (!fakeRendererResult.HasValue() || !normalRendererResult.HasValue())
    {
        return;
    }
    auto& renderer = fakeRendererResult.Value();
    auto& normalRenderer = normalRendererResult.Value();
    Check(renderer->SetCatalog(catalog).HasValue() && renderer->ResizeTarget(128, 128).HasValue()
              && normalRenderer->SetCatalog(catalog).HasValue()
              && normalRenderer->ResizeTarget(128, 128).HasValue(),
          "integrated renderers SetCatalog and ResizeTarget succeed");

    fake.ClockStepMs = 8.0;
    fake.NowMs = 5000.0;
    const RenderTarget targetA{rtA.Rtv.Get(), 128, 128};
    const RenderTarget targetB{rtB.Rtv.Get(), 128, 128};

    // Verify caller viewport/RTV state restored on Render with active timing brackets.
    {
        const D3D11_VIEWPORT poisonVp{7.0F, 11.0F, 55.0F, 44.0F, 0.0F, 1.0F};
        context->RSSetViewports(1, &poisonVp);
        ID3D11RenderTargetView* poisonRtv = rtB.Rtv.Get();
        context->OMSetRenderTargets(1, &poisonRtv, nullptr);
        D3D11_VIEWPORT beforeVp{};
        UINT vpCount = 1;
        context->RSGetViewports(&vpCount, &beforeVp);
        ID3D11RenderTargetView* beforeRtv = nullptr;
        context->OMGetRenderTargets(1, &beforeRtv, nullptr);

        const auto r1 = renderer->Render(cam, classicSettings, targetA);
        Check(r1.HasValue(), "integrated Classic frame 1 Render succeeds");

        D3D11_VIEWPORT afterVp{};
        UINT afterCount = 1;
        context->RSGetViewports(&afterCount, &afterVp);
        ID3D11RenderTargetView* afterRtv = nullptr;
        context->OMGetRenderTargets(1, &afterRtv, nullptr);
        const bool vpOk = afterCount == vpCount
            && std::memcmp(&beforeVp, &afterVp, sizeof(D3D11_VIEWPORT)) == 0;
        Check(vpOk && afterRtv == beforeRtv, "caller viewport and RTV state restored with GPU timer brackets active");
        if (beforeRtv != nullptr) beforeRtv->Release();
        if (afterRtv != nullptr) afterRtv->Release();

        const RenderStatistics s1 = renderer->GetStatistics();
        Check(s1.FrameSequence == 1 && !s1.FrameTimeValid && !s1.GpuTotalTimeValid
                  && s1.GpuTimingsFrameSequence == 0,
              "integrated frame 1 statistics: FrameSequence=1, frame & GPU timing invalid");
        Check(fake.BalancedDisjoint(), "integrated frame 1 disjoint Begin/End balanced");
    }

    // Script slot used by frame 1 with Classic exact timings -> frame 2 poll publishes.
    const std::size_t slot1 = static_cast<std::size_t>(fake.IssuedSlotHistory[0]);
    std::array<double, kRenderPassCount> classicMs = {0.5, 9.0, 9.0, 9.0, 9.0, 1.5};
    fake.ScriptSlotComplete(slot1, 1000000ULL, 30000ULL, kTestFreq, false,
                            UniformPassStarts(1000000ULL), PassSpansMs(classicMs));
    const auto r2 = renderer->Render(cam, classicSettings, targetA);
    Check(r2.HasValue(), "integrated Classic frame 2 Render succeeds");
    const RenderStatistics s2 = renderer->GetStatistics();
    Check(s2.GpuTotalTimeValid && s2.GpuTimingsFrameSequence == 1 && s2.FrameSequence == 2,
          "integrated frame 2 publishes frame-1 GPU set with source sequence 1");
    CheckNear(s2.GpuTotalTimeMs, 3.0, 1e-12, "integrated Classic GPU total exact 3.0 ms");
    Check(s2.PassGpuTimeValid[0] && s2.PassGpuTimeValid[5]
              && !s2.PassGpuTimeValid[1] && !s2.PassGpuTimeValid[4],
          "integrated Classic pass mask only StarSplat and Composite valid");
    CheckNear(s2.PassGpuTimeMs[0], 0.5, 1e-12, "integrated Classic StarSplat 0.5 ms");
    CheckNear(s2.PassGpuTimeMs[5], 1.5, 1e-12, "integrated Classic Composite 1.5 ms");
    CheckNear(s2.FrameTimeMs, 8.0, 1e-12, "integrated frame 2 FrameTimeMs exact scripted 8.0 ms");
    Check(s2.FrameTimeValid && std::fabs(s2.FramesPerSecond - 125.0) < 1e-9,
          "integrated frame 2 FPS exact 125 for 8 ms interval");
    Check(!s2.CpuGenerationTimeValid && s2.CpuGenerationTimeMs == 0.0,
          "integrated renderer leaves CPU generation fields invalid");

    // Pixel output parity between fake-timing renderer and normal real renderer on same cleared black target.
    const float blackBg[4] = {0.0F, 0.0F, 0.0F, 0.0F};
    context->ClearRenderTargetView(rtA.Rtv.Get(), blackBg);
    Check(renderer->Render(cam, classicSettings, targetA).HasValue(), "pixel parity render A");
    std::vector<float> pixelsA, pixelsB;
    Check(ReadTargetPixelsSimple(context, rtA, pixelsA), "readback fake-timed render pixels");
    context->ClearRenderTargetView(rtB.Rtv.Get(), blackBg);
    Check(normalRenderer->Render(cam, classicSettings, targetB).HasValue(), "pixel parity render B");
    Check(ReadTargetPixelsSimple(context, rtB, pixelsB), "readback normal render pixels");
    CheckPixelsEqual(pixelsA, pixelsB,
          "rendered pixel output bit-identical with active fake timing brackets vs normal renderer");

    // SoftHdr 5 active passes for intensity > 0 (Upscale folded/inactive); SoftHdr BloomIntensity==0 fast path has StarSplat + Composite only.
    RenderSettings softSettings = TimingTestSettings(BloomMode::SoftHdr);
    const std::size_t issuedBeforeSoft = fake.IssuedFrameCount;
    const std::uint64_t softIssuedSeq = renderer->GetStatistics().FrameSequence + 1;
    Check(renderer->Render(cam, softSettings, targetA).HasValue(), "Soft frame render issues next slot");
    Check(fake.IssuedFrameCount == issuedBeforeSoft + 1, "Soft render issued exactly one new timed slot");
    const std::size_t softSlotIdx = static_cast<std::size_t>(fake.IssuedSlotHistory[issuedBeforeSoft]);
    std::array<double, kRenderPassCount> softMs = {0.20, 0.11, 0.12, 0.13, 0.14, 0.15};
    fake.ScriptSlotComplete(softSlotIdx, 3000000ULL, 100000ULL, kTestFreq, false,
                            UniformPassStarts(3000000ULL), PassSpansMs(softMs));
    Check(renderer->Render(cam, softSettings, targetA).HasValue(), "Soft frame render polls soft slot");
    const RenderStatistics softSnap = renderer->GetStatistics();
    Check(softSnap.GpuTotalTimeValid && softSnap.GpuTimingsFrameSequence == softIssuedSeq,
          "Soft slot publishes GpuTimingsFrameSequence of its issuing Render frame");
    CheckNear(softSnap.GpuTotalTimeMs, 10.0, 1e-12, "Soft GPU total exact 10.0 ms");
    bool allFiveMatchAndUpscaleInvalid = true;
    for (std::size_t p = 0; p < kRenderPassCount; ++p)
    {
        if (p == static_cast<std::size_t>(RenderPass::Upscale))
        {
            if (softSnap.PassGpuTimeValid[p] || softSnap.PassGpuTimeMs[p] != 0.0) allFiveMatchAndUpscaleInvalid = false;
        }
        else if (!softSnap.PassGpuTimeValid[p] || std::fabs(softSnap.PassGpuTimeMs[p] - softMs[p]) > 1e-12)
        {
            allFiveMatchAndUpscaleInvalid = false;
        }
    }
    Check(allFiveMatchAndUpscaleInvalid, "SoftHdr five active per-pass timings valid/exact and Upscale invalid/zero");

    RenderSettings softZeroBloom = softSettings;
    softZeroBloom.BloomIntensity = 0.0F;
    const std::size_t issuedBeforeZeroBloom = fake.IssuedFrameCount;
    Check(renderer->Render(cam, softZeroBloom, targetA).HasValue(), "Soft BloomIntensity=0 render A");
    Check(fake.IssuedFrameCount == issuedBeforeZeroBloom + 1, "Soft zero-bloom render A issued one slot");
    const std::size_t zeroBloomSlot = static_cast<std::size_t>(fake.IssuedSlotHistory[issuedBeforeZeroBloom]);
    fake.ScriptSlotComplete(zeroBloomSlot, 5000000ULL, 80000ULL, kTestFreq, false,
                            UniformPassStarts(5000000ULL), PassSpansMs(softMs));
    Check(renderer->Render(cam, softZeroBloom, targetA).HasValue(), "Soft BloomIntensity=0 render B polls it");
    const RenderStatistics zeroBloomSnap = renderer->GetStatistics();
    bool zeroBloomTwoActiveRestInactive = true;
    for (std::size_t p = 0; p < kRenderPassCount; ++p)
    {
        const bool expectedValid = (p == static_cast<std::size_t>(RenderPass::StarSplat)
            || p == static_cast<std::size_t>(RenderPass::Composite));
        if (zeroBloomSnap.PassGpuTimeValid[p] != expectedValid) zeroBloomTwoActiveRestInactive = false;
        if (expectedValid && std::fabs(zeroBloomSnap.PassGpuTimeMs[p] - softMs[p]) > 1e-12) zeroBloomTwoActiveRestInactive = false;
        if (!expectedValid && zeroBloomSnap.PassGpuTimeMs[p] != 0.0) zeroBloomTwoActiveRestInactive = false;
    }
    Check(zeroBloomSnap.GpuTotalTimeValid && zeroBloomTwoActiveRestInactive,
          "SoftHdr BloomIntensity==0 marks only StarSplat and Composite valid with bloom passes and Upscale invalid/zero");

    Check(renderer->Render(cam, softSettings, targetA).HasValue(), "Soft nonzero render after zero-bloom A");
    Check(renderer->Render(cam, softSettings, targetA).HasValue(), "Soft nonzero render after zero-bloom B");
    Check(renderer->Render(cam, softSettings, targetA).HasValue(), "Soft nonzero render after zero-bloom C polls B slot");
    const RenderStatistics backToFiveSnap = renderer->GetStatistics();
    bool backToFiveActive = backToFiveSnap.GpuTotalTimeValid;
    for (std::size_t p = 0; p < kRenderPassCount; ++p)
    {
        const bool expectedValid = p != static_cast<std::size_t>(RenderPass::Upscale);
        if (backToFiveSnap.PassGpuTimeValid[p] != expectedValid) backToFiveActive = false;
    }
    Check(backToFiveActive, "SoftHdr nonzero intensity after zero-bloom restores five active pass timings");

    // Simulated pre-pass Render failure (E_FAIL): statistics and timer queries completely untouched.
    {
        const RenderStatistics beforeFail = renderer->GetStatistics();
        const std::size_t beginBefore = fake.beginCalls;
        const std::size_t clockBefore = fake.ClockCalls;
        Testing::SetSimulatedRenderFailureForTesting(renderer.get(), static_cast<long>(E_FAIL));
        const auto failedRender = renderer->Render(cam, classicSettings, targetA);
        Testing::SetSimulatedRenderFailureForTesting(renderer.get(), 0L);
        Check(failedRender.HasError() && failedRender.Error().Code != ErrorCode::DeviceRemoved,
              "simulated non-removal Render failure returns error");
        Check(renderer->GetStatistics() == beforeFail,
              "failed pre-pass Render leaves GetStatistics() bit-identical");
        Check(fake.beginCalls == beginBefore && fake.ClockCalls == clockBefore,
              "failed pre-pass Render issues zero timer queries and zero clock samples");
    }

    // Cubemap export suppression: zero clock samples, zero timer Begin/End/GetData, bit-identical stats.
    {
        const RenderStatistics statsBeforeExport = renderer->GetStatistics();
        const std::size_t beginsBefore = fake.beginCalls;
        const std::size_t endsBefore = fake.endCalls;
        const std::size_t getsBefore = fake.getDataCalls;
        const std::size_t clocksBefore = fake.ClockCalls;
        fake.ClockStepMs = 987654.0; // would corrupt subsequent dt if clock were sampled during export
        const double nowMsBefore = fake.NowMs;
        const auto exportResult = renderer->RenderCubemapFace(CubemapFace::PositiveZ, 256U, RenderSettings{});
        Check(exportResult.HasValue() && exportResult.Value().Width == 256U,
              "RenderCubemapFace succeeds with active fake timer integration");
        Check(fake.ClockCalls == clocksBefore && fake.NowMs == nowMsBefore,
              "RenderCubemapFace performs zero timer clock samples");
        Check(fake.beginCalls == beginsBefore && fake.endCalls == endsBefore
                  && fake.getDataCalls == getsBefore,
              "RenderCubemapFace performs zero GPU timer Begin/End/GetData calls");
        Check(renderer->GetStatistics() == statsBeforeExport,
              "RenderCubemapFace leaves GetStatistics() bit-identical with pending timer state");

        fake.ClockStepMs = 8.0;
        Check(renderer->Render(cam, classicSettings, targetA).HasValue(), "post-export viewport Render succeeds");
        Check(renderer->GetStatistics().FrameTimeValid
                  && std::fabs(renderer->GetStatistics().FrameTimeMs - 8.0) < 1e-9,
              "post-export viewport FrameTimeMs resumes 8.0 ms cadence without export wall-time pollution");

        const RenderStatistics statsAfter = renderer->GetStatistics();
        Check(!renderer->RenderCubemapFace(CubemapFace::PositiveZ, 300U, RenderSettings{}).HasValue()
                  && renderer->GetStatistics() == statsAfter,
              "invalid cubemap face size failure also leaves statistics untouched");
    }

    // Public preference & reset behavior on integrated renderer.
    {
        renderer->SetGpuTimingEnabled(false);
        const RenderStatistics disabledNow = renderer->GetStatistics();
        Check(!disabledNow.GpuTotalTimeValid && disabledNow.GpuTotalTimeMs == 0.0
                  && disabledNow.GpuTimingsFrameSequence == 0 && disabledNow.FrameSequence != 0,
              "SetGpuTimingEnabled(false) clears GPU fields while preserving FrameSequence");
        const std::size_t beginsBeforeDisabled = fake.beginCalls;
        Check(renderer->Render(cam, classicSettings, targetA).HasValue(), "disabled timing Render succeeds");
        Check(fake.beginCalls == beginsBeforeDisabled
                  && renderer->GetStatistics().FrameTimeValid
                  && !renderer->GetStatistics().GpuTotalTimeValid,
              "disabled timing Render issues zero GPU queries and keeps frame clock valid");
        renderer->SetGpuTimingEnabled(true);

        renderer->ResetStatistics();
        Check(renderer->GetStatistics() == RenderStatistics{},
              "integrated ResetStatistics yields default RenderStatistics immediately");
        const std::size_t getsBeforeResetRender = fake.getDataCalls;
        Check(renderer->Render(cam, classicSettings, targetA).HasValue(), "post-reset Render succeeds");
        const RenderStatistics postReset = renderer->GetStatistics();
        Check(postReset.FrameSequence == 1 && !postReset.FrameTimeValid && postReset.CountsValid
                  && fake.getDataCalls == getsBeforeResetRender,
              "post-reset first Render FrameSequence=1 frame time invalid and stale pre-reset slots never polled");
    }

    // Runtime non-removal GetData failure on full renderer: Render still succeeds and pixels render.
    {
        FakeTimerBackend nonFatalFake(device);
        auto nonFatalRes = Testing::CreateWithGpuTimerBackendForTesting(device, context, &nonFatalFake);
        Check(nonFatalRes.HasValue(), "nonFatal fake renderer created");
        if (nonFatalRes.HasValue())
        {
            auto& nr = nonFatalRes.Value();
            Check(nr->SetCatalog(catalog).HasValue() && nr->ResizeTarget(128, 128).HasValue(),
                  "nonFatal renderer catalog/resize ready");
            Check(nr->Render(cam, classicSettings, targetB).HasValue(), "nonFatal frame 1 succeeds");
            nonFatalFake.GetHr[DisjointKeyForSlot(0)] = static_cast<HRESULT>(E_FAIL);
            nonFatalFake.removedReasonHr = S_OK;
            Check(nr->Render(cam, classicSettings, targetB).HasValue(),
                  "Render returns Success when timer GetData fails with non-removal E_FAIL");
            Check(!nr->GetStatistics().GpuTotalTimeValid && nr->GetStatistics().GpuTotalTimeMs == 0.0,
                  "non-removal timer failure leaves GPU fields invalid/zero on renderer");
            const std::size_t beginsAfterFailure = nonFatalFake.beginCalls;
            for (int i = 0; i < 5; ++i)
            {
                Check(nr->Render(cam, classicSettings, targetB).HasValue(),
                      "subsequent Render continues succeeding after non-removal timer failure");
            }
            Check(nonFatalFake.beginCalls == beginsAfterFailure && nonFatalFake.BalancedDisjoint(),
                  "timer disables further query issue after non-removal failure with disjoint balanced");
        }
    }

    // Fake GetData removal HRESULT latches renderer DeviceLost persistently (no real GPU reset injected).
    {
        FakeTimerBackend removalFake(device);
        auto removalRes = Testing::CreateWithGpuTimerBackendForTesting(device, context, &removalFake);
        Check(removalRes.HasValue(), "removal fake renderer created");
        if (removalRes.HasValue())
        {
            auto& mr = removalRes.Value();
            Check(mr->SetCatalog(catalog).HasValue() && mr->ResizeTarget(128, 128).HasValue(),
                  "removal renderer catalog/resize ready");
            Check(mr->Render(cam, classicSettings, targetB).HasValue(), "removal test frame 1 succeeds");
            removalFake.GetHr[DisjointKeyForSlot(0)] = static_cast<HRESULT>(DXGI_ERROR_DEVICE_RESET);
            removalFake.removedReasonHr = static_cast<HRESULT>(DXGI_ERROR_DEVICE_RESET);
            const auto fail1 = mr->Render(cam, classicSettings, targetB);
            Check(fail1.HasError() && fail1.Error().Code == ErrorCode::DeviceRemoved,
                  "timer GetData DEVICE_RESET causes Render to fail with ErrorCode::DeviceRemoved");
            Check(removalFake.BalancedDisjoint(),
                  "removal-latched frame leaves no open disjoint query (Begin/End balanced)");
            removalFake.SetAllGetDataHr(S_FALSE);
            removalFake.removedReasonHr = S_OK;
            const auto fail2 = mr->Render(cam, classicSettings, targetB);
            Check(fail2.HasError() && fail2.Error().Code == ErrorCode::DeviceRemoved,
                  "renderer device-removal state stays latched after simulated query source recovers");
        }
    }

    // Device removal during timer query preallocation fails D3D11Renderer::Create with DeviceRemoved (no renderer leaked).
    {
        FakeTimerBackend createRemovalFake(device);
        createRemovalFake.failCreateAtCall = 5L;
        createRemovalFake.failCreateHr = static_cast<HRESULT>(DXGI_ERROR_DEVICE_REMOVED);
        createRemovalFake.removedReasonHr = static_cast<HRESULT>(DXGI_ERROR_DEVICE_REMOVED);
        const LONG refBefore = DeviceRefCount(device);
        {
            auto failCreateRenderer = Testing::CreateWithGpuTimerBackendForTesting(
                device, context, &createRemovalFake);
            Check(failCreateRenderer.HasError()
                      && failCreateRenderer.Error().Code == ErrorCode::DeviceRemoved,
                  "D3D11Renderer::Create fails with DeviceRemoved when timer preallocation removal fails");
        }
        Check(DeviceRefCount(device) == refBefore,
              "failed D3D11Renderer::Create during timer preallocation releases all partial renderer & query COM refs");
    }

    // Non-removal timer preallocation failure inside D3D11Renderer::Create -> renderer succeeds with timing unsupported.
    {
        FakeTimerBackend unsupportedFake(device);
        unsupportedFake.ClockStepMs = 8.0;
        unsupportedFake.failCreateAtCall = 10L;
        unsupportedFake.failCreateHr = static_cast<HRESULT>(E_INVALIDARG);
        unsupportedFake.removedReasonHr = S_OK;
        auto unsupportedRes = Testing::CreateWithGpuTimerBackendForTesting(device, context, &unsupportedFake);
        Check(unsupportedRes.HasValue(), "D3D11Renderer::Create succeeds when timer queries unsupported (non-removal)");
        if (unsupportedRes.HasValue())
        {
            auto& ur = unsupportedRes.Value();
            Check(ur->SetCatalog(catalog).HasValue() && ur->ResizeTarget(128, 128).HasValue(),
                  "unsupported-timing renderer SetCatalog/ResizeTarget succeed");
            for (int i = 0; i < 5; ++i)
            {
                const auto rr = ur->Render(cam, classicSettings, targetB);
                const RenderStatistics us = ur->GetStatistics();
                CheckVal(rr.HasValue() && !us.GpuTotalTimeValid
                             && us.FrameTimeValid == (i > 0),
                         std::string("unsupported-timing renderer renders normally with GPU flags false and frame clock working i=")
                             + std::to_string(i) + " valid=" + (us.FrameTimeValid ? "1" : "0")
                             + " frameMs=" + std::to_string(us.FrameTimeMs)
                             + " seq=" + std::to_string(us.FrameSequence)
                             + " gpuValid=" + (us.GpuTotalTimeValid ? "1" : "0"));
            }
            Check(unsupportedFake.beginCalls == 0 && unsupportedFake.getDataCalls == 0,
                  "unsupported-timing renderer performs zero Begin/GetData GPU timer calls");
        }
    }

    // Renderer COM resource release after destroying timer-enabled renderer.
    {
        const LONG refBeforeScoped = DeviceRefCount(device);
        {
            auto tempRenderer = D3D11Renderer::Create(device, context);
            Check(tempRenderer.HasValue(), "temporary normal timer-enabled renderer created for leak check");
        }
        Check(DeviceRefCount(device) == refBeforeScoped,
              "timer-enabled D3D11Renderer destructor releases all preallocated query and renderer COM refs");
    }
}

void RunRealDeviceTimingValidation(D3D_DRIVER_TYPE driverType, const char* label, bool requireGpuSamples)
{
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0};
    const HRESULT hrDev = D3D11CreateDevice(
        nullptr, driverType, nullptr, 0, levels, 1, D3D11_SDK_VERSION,
        device.GetAddressOf(), nullptr, context.GetAddressOf());
    Check(SUCCEEDED(hrDev) && device != nullptr && context != nullptr, "real device creation succeeds for timing validation");
    if (FAILED(hrDev) || device == nullptr || context == nullptr)
    {
        return;
    }

    std::string adapterDesc = "<unknown>";
    std::uint32_t vendorId = 0, deviceId = 0;
    ComPtr<IDXGIDevice> dxgiDevice;
    if (SUCCEEDED(device->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void**>(dxgiDevice.GetAddressOf()))))
    {
        ComPtr<IDXGIAdapter> adapter;
        if (SUCCEEDED(dxgiDevice->GetAdapter(adapter.GetAddressOf())) && adapter != nullptr)
        {
            DXGI_ADAPTER_DESC ad{};
            if (SUCCEEDED(adapter->GetDesc(&ad)))
            {
                adapterDesc = WideToUtf8(ad.Description);
                vendorId = ad.VendorId;
                deviceId = ad.DeviceId;
            }
        }
    }
    std::cout << "TimingRuntime label=" << label << " adapter=\"" << adapterDesc
              << "\" vendorId=0x" << std::hex << vendorId << " deviceId=0x" << deviceId << std::dec << '\n';

    auto rendererRes = D3D11Renderer::Create(device.Get(), context.Get());
    Check(rendererRes.HasValue(), "public D3D11Renderer::Create succeeds for real timing validation");
    if (!rendererRes.HasValue())
    {
        return;
    }
    auto& renderer = rendererRes.Value();
    const Catalog catalog = MakeSyntheticCatalog(20000, "C37 Runtime 20k Sky");
    Check(renderer->SetCatalog(catalog).HasValue() && renderer->ResizeTarget(1280, 720).HasValue(),
          "real timing renderer SetCatalog 20k and ResizeTarget 1280x720 succeed");
    SimpleRenderTarget rt{};
    Check(CreateSimpleRenderTarget(device.Get(), 1280, 720, rt), "1280x720 runtime render target created");
    const RenderTarget target{rt.Rtv.Get(), 1280, 720};
    const Camera cam{};

    // Preference controls actual GPU query collection on real D3D11 path.
    renderer->SetGpuTimingEnabled(false);
    for (int i = 0; i < 30; ++i)
    {
        Check(renderer->Render(cam, TimingTestSettings(BloomMode::SoftHdr), target).HasValue(),
              "disabled-preference real Render succeeds");
    }
    const RenderStatistics disabledStats = renderer->GetStatistics();
    Check(!renderer->IsGpuTimingEnabled() && !disabledStats.GpuTotalTimeValid
              && disabledStats.FrameTimeValid && disabledStats.FrameSequence == 30,
          "real SetGpuTimingEnabled(false) keeps GPU timings invalid across 30 frames while frame clock valid");
    renderer->SetGpuTimingEnabled(true);

    for (const BloomMode bloom : {BloomMode::Classic, BloomMode::SoftHdr})
    {
        RenderSettings settings = TimingTestSettings(bloom);
        bool invariantsHeld = true;
        int invariantFailReports = 0;
        auto noteInvariant = [&](bool ok, const char* reason, int fnum, const RenderStatistics& st)
        {
            if (ok) return;
            invariantsHeld = false;
            if (invariantFailReports < 4)
            {
                ++invariantFailReports;
                std::cerr << "INVARIANT_FAIL label=" << label << " reason=" << reason
                          << " frame=" << fnum << " seq=" << st.FrameSequence
                          << " gpuSeq=" << st.GpuTimingsFrameSequence
                          << " gpuValid=" << st.GpuTotalTimeValid
                          << " ftValid=" << st.FrameTimeValid
                          << " ftMs=" << st.FrameTimeMs
                          << " fps=" << st.FramesPerSecond
                          << " gpuMs=" << st.GpuTotalTimeMs
                          << " pv=[" << st.PassGpuTimeValid[0] << st.PassGpuTimeValid[1]
                          << st.PassGpuTimeValid[2] << st.PassGpuTimeValid[3]
                          << st.PassGpuTimeValid[4] << st.PassGpuTimeValid[5] << "]\n";
            }
        };
        bool everGpuValid = false;
        bool frameTimeValidSeen = false;
        std::uint64_t distinctGpuSamples = 0;
        std::uint64_t lastGpuSeq = 0;
        int framesRun = 0;
        double minGpuTotalMs = std::numeric_limits<double>::infinity();
        double maxGpuTotalMs = 0.0;
        double sumGpuTotalMs = 0.0;
        RenderStatistics lastValidGpuStats{};

        // Reset pending GPU slot tracking between modes so retained timings belong to this mode's pass mask,
        // and pace test submissions with a 1 ms sleep outside timer so the 4-slot ring drains on real hardware
        // (timer itself never sleeps, spins, or blocks).
        renderer->SetGpuTimingEnabled(false);
        renderer->SetGpuTimingEnabled(true);
        const std::uint64_t minSourceSeq = renderer->GetStatistics().FrameSequence;

        const int kMaxFrames = 120;
        for (int frame = 0; frame < kMaxFrames; ++frame)
        {
            if (!renderer->Render(cam, settings, target).HasValue())
            {
                noteInvariant(false, "RenderFailed", frame, renderer->GetStatistics());
                break;
            }
            ++framesRun;
            context->Flush();
            // Test-side GPU completion sync outside timer so offscreen command submission retires ring slots
            // deterministically; D3D11GpuTimer itself never blocks, flushes, or spins (DONOTFLUSH only).
            GpuSyncStagingCopyForTest(context.Get(), rt);
            const RenderStatistics s = renderer->GetStatistics();
            noteInvariant(s.CountsValid && s.CatalogStarCount == catalog.Size()
                && s.TargetWidth == 1280U && s.TargetHeight == 720U
                && !s.CpuGenerationTimeValid && s.CpuGenerationTimeMs == 0.0
                && s.HasGpuTimings() == s.GpuTotalTimeValid, "basicFields", frame, s);
            if (s.FrameTimeValid)
            {
                frameTimeValidSeen = true;
                noteInvariant(((s.FrameTimeMs > 0.0) && std::isfinite(s.FrameTimeMs)
                    && std::isfinite(s.FramesPerSecond) && s.FramesPerSecond > 0.0
                    && std::fabs(s.FramesPerSecond - 1000.0 / s.FrameTimeMs) <= 1e-6 * s.FramesPerSecond),
                    "frameTimeFps", frame, s);
            }
            else
            {
                noteInvariant((s.FrameTimeMs == 0.0 && s.FramesPerSecond == 0.0), "invalidFrameZero", frame, s);
            }

            if (s.GpuTotalTimeValid)
            {
                everGpuValid = true;
                noteInvariant(std::isfinite(s.GpuTotalTimeMs) && s.GpuTotalTimeMs >= 0.0
                    && s.GpuTimingsFrameSequence != 0 && s.GpuTimingsFrameSequence <= s.FrameSequence,
                    "gpuTotalRange", frame, s);
                for (std::size_t p = 0; p < kRenderPassCount; ++p)
                {
                    noteInvariant(std::isfinite(s.PassGpuTimeMs[p]) && s.PassGpuTimeMs[p] >= 0.0,
                        "passRange", frame, s);
                    const bool expectedActive = (bloom == BloomMode::SoftHdr)
                        ? (p != static_cast<std::size_t>(RenderPass::Upscale))
                        : (p == static_cast<std::size_t>(RenderPass::StarSplat)
                            || p == static_cast<std::size_t>(RenderPass::Composite));
                    const bool maskOk = (s.GpuTimingsFrameSequence < minSourceSeq)
                        || (s.PassGpuTimeValid[p] == expectedActive
                            && (expectedActive || s.PassGpuTimeMs[p] == 0.0));
                    noteInvariant(maskOk, "passMask", frame, s);
                }
                if (s.GpuTimingsFrameSequence != lastGpuSeq)
                {
                    lastGpuSeq = s.GpuTimingsFrameSequence;
                    ++distinctGpuSamples;
                    minGpuTotalMs = (std::min)(minGpuTotalMs, s.GpuTotalTimeMs);
                    maxGpuTotalMs = (std::max)(maxGpuTotalMs, s.GpuTotalTimeMs);
                    sumGpuTotalMs += s.GpuTotalTimeMs;
                    lastValidGpuStats = s;
                }
            }
            else
            {
                noteInvariant(s.GpuTimingsFrameSequence == 0 && !s.PassGpuTimeValid[0] && !s.PassGpuTimeValid[5],
                    "invalidGpuNonzero", frame, s);
            }

            if (distinctGpuSamples >= 20 && frame >= 30)
            {
                break;
            }
        }
        // Drain tail slots with bounded additional real Render calls.
        for (int extra = 0; extra < 40 && distinctGpuSamples < 20; ++extra)
        {
            if (!renderer->Render(cam, settings, target).HasValue())
            {
                invariantsHeld = false;
                break;
            }
            ++framesRun;
            context->Flush();
            const RenderStatistics s = renderer->GetStatistics();
            if (s.GpuTotalTimeValid && s.GpuTimingsFrameSequence != lastGpuSeq)
            {
                lastGpuSeq = s.GpuTimingsFrameSequence;
                ++distinctGpuSamples;
                minGpuTotalMs = (std::min)(minGpuTotalMs, s.GpuTotalTimeMs);
                maxGpuTotalMs = (std::max)(maxGpuTotalMs, s.GpuTotalTimeMs);
                sumGpuTotalMs += s.GpuTotalTimeMs;
                lastValidGpuStats = s;
            }
        }

        const char* modeName = (bloom == BloomMode::Classic) ? "Classic" : "SoftHdr";
        std::cout.setf(std::ios::fixed);
        std::cout.precision(6);
        std::cout << "TimingRuntimeSummary label=" << label << " mode=" << modeName
                  << " framesRun=" << framesRun
                  << " frameTimeValidSeen=" << (frameTimeValidSeen ? 1 : 0)
                  << " everGpuValid=" << (everGpuValid ? 1 : 0)
                  << " distinctGpuSamples=" << distinctGpuSamples
                  << " lastGpuTotalMs=" << lastValidGpuStats.GpuTotalTimeMs
                  << " minGpuTotalMs=" << (everGpuValid ? minGpuTotalMs : 0.0)
                  << " maxGpuTotalMs=" << maxGpuTotalMs
                  << " avgGpuTotalMs=" << (distinctGpuSamples > 0 ? sumGpuTotalMs / static_cast<double>(distinctGpuSamples) : 0.0)
                  << " passMs=[";
        for (std::size_t p = 0; p < kRenderPassCount; ++p)
        {
            if (p != 0) std::cout << ',';
            std::cout << lastValidGpuStats.PassGpuTimeMs[p];
        }
        std::cout << "] passValid=[";
        for (std::size_t p = 0; p < kRenderPassCount; ++p)
        {
            if (p != 0) std::cout << ',';
            std::cout << (lastValidGpuStats.PassGpuTimeValid[p] ? 1 : 0);
        }
        std::cout << "] lastFrameTimeMs=" << lastValidGpuStats.FrameTimeMs
                  << " lastFps=" << lastValidGpuStats.FramesPerSecond
                  << " lastFrameSeq=" << lastValidGpuStats.FrameSequence
                  << " gpuSourceSeq=" << lastValidGpuStats.GpuTimingsFrameSequence
                  << " invariantsHeld=" << (invariantsHeld ? 1 : 0) << '\n';
        std::cout.unsetf(std::ios::floatfield);

        Check(invariantsHeld, requireGpuSamples
            ? "hardware real GPU timing per-frame invariants all hold" : "WARP real GPU timing per-frame invariants all hold");
        Check(frameTimeValidSeen, "real device frame time validity observed");
        if (requireGpuSamples)
        {
            Check(everGpuValid && distinctGpuSamples >= 4,
                  "hardware GPU produces >=4 distinct valid GPU total and per-pass timing samples with test-side GPU sync");
        }
    }

    // Rendered pixels bit-identical with GPU timing enabled vs disabled on real device.
    {
        const float blackBg[4] = {0.0F, 0.0F, 0.0F, 0.0F};
        RenderSettings settings = TimingTestSettings(BloomMode::SoftHdr);
        context->ClearRenderTargetView(rt.Rtv.Get(), blackBg);
        renderer->SetGpuTimingEnabled(true);
        Check(renderer->Render(cam, settings, target).HasValue(), "pixel parity real enabled render");
        std::vector<float> onPixels, offPixels;
        Check(ReadTargetPixelsSimple(context.Get(), rt, onPixels), "readback timing-on pixels");

        context->ClearRenderTargetView(rt.Rtv.Get(), blackBg);
        renderer->SetGpuTimingEnabled(false);
        Check(renderer->Render(cam, settings, target).HasValue(), "pixel parity real disabled render");
        Check(ReadTargetPixelsSimple(context.Get(), rt, offPixels), "readback timing-off pixels");
        CheckPixelsEqual(onPixels, offPixels,
              "real D3D11 rendered pixels bit-identical with GPU timing enabled vs disabled");
        renderer->SetGpuTimingEnabled(true);
    }

    // Zero steady-state heap allocations & stable device COM refcounts over 200 timed Render+GetStatistics calls.
    {
        RenderSettings settings = TimingTestSettings(BloomMode::SoftHdr);
        for (int warm = 0; warm < 20; ++warm)
        {
            renderer->Render(cam, settings, target);
        }
        context->Flush();
        const LONG deviceRefBefore = DeviceRefCount(device.Get());
        bool allRendered = true;
        TAllocationCount = 0;
        TCountAllocations = true;
        for (int i = 0; i < 200; ++i)
        {
            renderer->SetGpuTimingEnabled(true);
            const auto rr = renderer->Render(cam, settings, target);
            if (!rr.HasValue()) allRendered = false;
            const RenderStatistics s = renderer->GetStatistics();
            if (s.TargetWidth != 1280U) allRendered = false;
        }
        TCountAllocations = false;
        const std::size_t allocs = TAllocationCount;
        const LONG deviceRefAfter = DeviceRefCount(device.Get());
        std::cout << "TimingRuntimeAlloc label=" << label << " allocationsOver200=" << allocs
                  << " deviceRefDelta=" << (deviceRefAfter - deviceRefBefore) << '\n';
        Check(allRendered && allocs == 0,
              "zero heap allocations over 200 real steady Render+GetStatistics+preference calls with timing active");
        Check(deviceRefAfter == deviceRefBefore,
              "device COM refcount unchanged across 200 timed Render calls (preallocated query ring reused)");
    }

    // Real renderer removal latch via simulated DeviceRemoved seam (no GPU reset).
    {
        auto simRes = D3D11Renderer::Create(device.Get(), context.Get());
        Check(simRes.HasValue(), "simulated removal test renderer created");
        if (simRes.HasValue())
        {
            auto& sr = simRes.Value();
            Check(sr->ResizeTarget(1280, 720).HasValue(), "simulated removal renderer resize ok");
            Testing::SetSimulatedRenderFailureForTesting(sr.get(), static_cast<long>(DXGI_ERROR_DEVICE_REMOVED));
            const auto failR = sr->Render(cam, TimingTestSettings(BloomMode::Classic), target);
            Testing::SetSimulatedRenderFailureForTesting(sr.get(), 0L);
            const auto failR2 = sr->Render(cam, TimingTestSettings(BloomMode::Classic), target);
            Check(failR.HasError() && failR.Error().Code == ErrorCode::DeviceRemoved
                      && failR2.HasError() && failR2.Error().Code == ErrorCode::DeviceRemoved,
                  "simulated DeviceRemoved HRESULT latches renderer removal persistently without GPU reset");
        }
    }
}
} // namespace

int main()
{
    // WARP device/context provides real COM query handles for fake backend pass-through creation.
    ComPtr<ID3D11Device> warpDevice;
    ComPtr<ID3D11DeviceContext> warpContext;
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0};
    const HRESULT hrWarp = D3D11CreateDevice(
        nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, levels, 1, D3D11_SDK_VERSION,
        warpDevice.GetAddressOf(), nullptr, warpContext.GetAddressOf());
    Check(SUCCEEDED(hrWarp) && warpDevice != nullptr && warpContext != nullptr,
          "WARP factory device/context created for timer query handles and integrated tests");
    if (FAILED(hrWarp) || warpDevice == nullptr || warpContext == nullptr)
    {
        return 1;
    }

    RunUnitTimerTests(warpDevice.Get());
    RunIntegratedRendererTimerTests(warpDevice.Get(), warpContext.Get());
    RunRealDeviceTimingValidation(D3D_DRIVER_TYPE_HARDWARE, "HARDWARE", true);
    RunRealDeviceTimingValidation(D3D_DRIVER_TYPE_WARP, "WARP", false);

    std::cout << "D3D11GpuTimerTests: checks=" << Checks << " failures=" << Failures << '\n';
    return Failures == 0 ? 0 : 1;
}
