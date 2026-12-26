#include "Application/Performance/BenchmarkRunner.h"
#include "Application/Performance/IClock.h"

#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/CatalogMetadata.h"
#include "TheStars/Core/StarRecord.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <memory>
#include <new>
#include <string>
#include <vector>

namespace
{
thread_local bool TTrackAllocations = false;
thread_local std::size_t TAllocationCount = 0;
}

void* operator new(std::size_t size)
{
    if (void* p = std::malloc(size == 0 ? 1 : size))
    {
        if (TTrackAllocations) ++TAllocationCount;
        return p;
    }
    throw std::bad_alloc();
}

void* operator new[](std::size_t size)
{
    return operator new(size);
}

void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

namespace
{
using namespace TheStars;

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

void CheckNear(double actual, double expected, double tol, const char* label)
{
    ++Checks;
    if (!std::isfinite(actual) || std::fabs(actual - expected) > tol)
    {
        ++Failures;
        std::cerr << "FAIL: " << label << " actual=" << actual << " expected=" << expected << " tol=" << tol << '\n';
    }
}

class ScriptedClock final : public IClock
{
public:
    std::vector<double> ScriptMs;
    std::size_t Cursor = 0;
    double AutoStepMs = 0.0;
    double LastValueMs = 0.0;

    MonotonicTimestamp Now() noexcept override
    {
        double v = LastValueMs;
        if (Cursor < ScriptMs.size())
        {
            v = ScriptMs[Cursor];
        }
        else
        {
            v = LastValueMs + AutoStepMs;
        }
        LastValueMs = v;
        ++Cursor;
        return MonotonicTimestamp{v};
    }
};

class ScriptedStatsSource final : public IRenderStatisticsSource
{
public:
    std::vector<RenderStatistics> Queue;
    bool AutoFillGpu = false;
    BloomMode AutoBloom = BloomMode::SoftHdr;
    double AutoGpuMs = 5.0;
    mutable std::size_t Cursor = 0;
    mutable std::uint64_t AutoSeq = 1000;
    mutable std::uint64_t SnapshotCalls = 0;

    RenderStatistics Snapshot() const noexcept override
    {
        ++SnapshotCalls;
        if (Cursor < Queue.size())
        {
            RenderStatistics out = Queue[Cursor];
            ++Cursor;
            return out;
        }
        ++Cursor;
        if (AutoFillGpu)
        {
            ++AutoSeq;
            RenderStatistics s = MakeGpuStats(AutoSeq, AutoSeq, true, AutoGpuMs, AutoBloom);
            s.FrameSequence = static_cast<std::uint64_t>(SnapshotCalls);
            return s;
        }
        RenderStatistics empty{};
        empty.FrameSequence = static_cast<std::uint64_t>(SnapshotCalls);
        return empty;
    }

    static RenderStatistics MakeGpuStats(
        std::uint64_t frameSeq,
        std::uint64_t gpuSourceSeq,
        bool gpuValid,
        double totalMs,
        BloomMode bloom = BloomMode::SoftHdr,
        double passStep = 0.1)
    {
        RenderStatistics s{};
        s.FrameSequence = frameSeq;
        s.FrameTimeValid = true;
        s.FrameTimeMs = 8.0;
        s.FramesPerSecond = 125.0;
        s.GpuTotalTimeValid = gpuValid;
        s.GpuTotalTimeMs = gpuValid ? totalMs : 999.0; // non-zero behind false flag must never be read
        s.GpuTimingsFrameSequence = gpuSourceSeq;
        for (std::size_t p = 0; p < kRenderPassCount; ++p)
        {
            const bool active = (bloom == BloomMode::Classic)
                ? (p == static_cast<std::size_t>(RenderPass::StarSplat)
                    || p == static_cast<std::size_t>(RenderPass::Composite))
                : (p != static_cast<std::size_t>(RenderPass::Upscale));
            s.PassGpuTimeValid[p] = gpuValid && active;
            s.PassGpuTimeMs[p] = (gpuValid && active) ? (totalMs * 0.5 + static_cast<double>(p) * passStep) : 0.0;
        }
        s.CountsValid = true;
        s.VisibleCountValid = true;
        s.CatalogStarCount = 64;
        s.VisibleStarCount = 32;
        s.TargetWidth = 1920;
        s.TargetHeight = 1080;
        return s;
    }
};

using StatsFactory = ScriptedStatsSource;

struct FakeRunContext
{
    std::vector<int> FailRenderCalls; // 1-based global render call indices to fail
    int RenderCallCount = 0;
    int SyncCallCount = 0;
    int PrepareCallCount = 0;
    bool FailPrepare = false;
    int FailSyncAtCall = -1; // 1-based global sync call index
    int MeasureTrackStartCall = -1; // 1-based render call index to start zero-alloc tracking
    int MeasureTrackStopCall = -1; // stop tracking BEFORE this render call executes
};

Result<None> FakePrepare(void* ctxPtr, const BenchmarkScenario&)
{
    auto* ctx = static_cast<FakeRunContext*>(ctxPtr);
    ++ctx->PrepareCallCount;
    if (ctx->FailPrepare)
    {
        Error e(ErrorCode::InvalidInput, "injected prepare failure");
        e.Field = "test.prepare";
        return Result<None>::Failure(e);
    }
    return Result<None>::Success();
}

Result<None> FakeRender(void* ctxPtr, const BenchmarkScenario&)
{
    auto* ctx = static_cast<FakeRunContext*>(ctxPtr);
    const int nextCall = ctx->RenderCallCount + 1;
    if (nextCall == ctx->MeasureTrackStopCall)
    {
        TTrackAllocations = false;
    }
    ++ctx->RenderCallCount;
    if (ctx->MeasureTrackStartCall == ctx->RenderCallCount)
    {
        TAllocationCount = 0;
        TTrackAllocations = true;
    }
    for (const int failCall : ctx->FailRenderCalls)
    {
        if (failCall == ctx->RenderCallCount)
        {
            Error e(ErrorCode::DeviceRemoved, "injected render failure");
            e.Field = "test.render";
            return Result<None>::Failure(e);
        }
    }
    return Result<None>::Success();
}

Result<None> FakeSync(void* ctxPtr)
{
    auto* ctx = static_cast<FakeRunContext*>(ctxPtr);
    ++ctx->SyncCallCount;
    if (ctx->FailSyncAtCall == ctx->SyncCallCount)
    {
        Error e(ErrorCode::RenderInitializationFailed, "injected sync timeout failure");
        e.Field = "test.sync";
        return Result<None>::Failure(e);
    }
    return Result<None>::Success();
}

std::shared_ptr<const Catalog> MakeSmallCatalog()
{
    CatalogMetadata meta{};
    meta.DisplayName = "Test Sky";
    meta.Origin = CatalogOrigin::Synthetic;
    std::vector<StarRecord> stars(64);
    return std::make_shared<Catalog>(CatalogId{1, 2}, meta, std::move(stars));
}

BenchmarkScenario MakeScenario(int warmup, int measured, int targetGpu = -1)
{
    BenchmarkScenario s;
    s.Id = "scenario-a";
    s.Label = "Scenario A";
    s.CatalogKey = "procTest";
    s.CatalogDisplayName = "Test Sky";
    s.CatalogStarCount = 64;
    s.Width = 1920;
    s.Height = 1080;
    s.Bloom = BloomMode::SoftHdr;
    s.SizeMode = StarSizeMode::Legacy;
    s.Settings = RenderSettings{};
    s.Settings.Bloom = s.Bloom;
    s.Settings.SizeMode = s.SizeMode;
    s.CpuGenerationTimeMs = 12.5;
    s.CpuGenerationTimeValid = true;
    s.WarmupFrames = warmup;
    s.MeasuredFrames = measured;
    s.TargetGpuSamples = targetGpu > 0 ? targetGpu : measured;
    s.CatalogSnapshot = MakeSmallCatalog();
    return s;
}

BenchmarkCallbacks MakeCallbacks(FakeRunContext& ctx)
{
    BenchmarkCallbacks c;
    c.UserContext = &ctx;
    c.PrepareFn = &FakePrepare;
    c.RenderFn = &FakeRender;
    c.SyncFn = &FakeSync;
    return c;
}

BenchmarkRunMetadata MakeMetadata(bool hardware = true, bool debug = false, const char* mode = "smoke")
{
    BenchmarkRunMetadata m;
    m.Mode = mode;
    m.DriverRequest = hardware ? "hardware" : "warp";
    m.Environment.DriverType = m.DriverRequest;
    m.Environment.IsHardware = hardware;
    m.Environment.IsDebugBuild = debug;
    m.Environment.BuildConfiguration = debug ? "Debug" : "Release";
    m.Environment.GeneratedUtcIso = "2026-12-25T00:00:00Z";
    m.Environment.GpuDriverVersion = "test-driver";
    return m;
}

void TestClockUnitsAndValidation()
{
    const MonotonicTimestamp oneThousandMs{1000.0};
    CheckNear(oneThousandMs.count(), 1000.0, 1e-12, "MonotonicTimestamp explicitly milliseconds");
    CheckNear((MonotonicTimestamp{10.0} - MonotonicTimestamp{4.5}).count(), 5.5, 1e-12, "MonotonicTimestamp subtraction yields ms");

    {
        ScriptedClock clock;
        ScriptedStatsSource stats;
        BenchmarkRunner runner(clock, stats);
        auto expectReject = [&](const char* label, std::vector<BenchmarkScenario> list, BenchmarkRunOptions opt, BenchmarkCallbacks cb)
        {
            FakeRunContext* ctx = static_cast<FakeRunContext*>(cb.UserContext);
            const auto res = runner.Run(list, opt, cb, MakeMetadata());
            Check(res.HasError() && res.Error().Code == ErrorCode::InvalidInput, label);
            if (ctx != nullptr)
            {
                Check(ctx->RenderCallCount == 0 && ctx->SyncCallCount == 0, "invalid argument run invokes zero callbacks");
            }
        };

        {
            FakeRunContext ctx;
            auto cb = MakeCallbacks(ctx);
            cb.RenderFn = nullptr;
            expectReject("null RenderFn rejected", {MakeScenario(1, 2)}, BenchmarkRunOptions{}, cb);
        }
        {
            FakeRunContext ctx;
            auto cb = MakeCallbacks(ctx);
            cb.SyncFn = nullptr;
            expectReject("null SyncFn rejected", {MakeScenario(1, 2)}, BenchmarkRunOptions{}, cb);
        }
        {
            FakeRunContext ctx;
            auto cb = MakeCallbacks(ctx);
            BenchmarkRunOptions opt;
            opt.ScenarioBudgetMs = 0.0;
            expectReject("zero budget rejected", {MakeScenario(1, 2)}, opt, cb);
        }
        {
            FakeRunContext ctx;
            auto cb = MakeCallbacks(ctx);
            BenchmarkRunOptions opt;
            opt.ScenarioBudgetMs = std::numeric_limits<double>::infinity();
            expectReject("infinite budget rejected", {MakeScenario(1, 2)}, opt, cb);
        }
        {
            FakeRunContext ctx;
            auto cb = MakeCallbacks(ctx);
            expectReject("empty scenario list rejected", {}, BenchmarkRunOptions{}, cb);
        }
        {
            FakeRunContext ctx;
            auto cb = MakeCallbacks(ctx);
            auto bad = MakeScenario(1, 2);
            bad.CatalogSnapshot.reset();
            expectReject("null CatalogSnapshot rejected", {bad}, BenchmarkRunOptions{}, cb);
        }
        {
            FakeRunContext ctx;
            auto cb = MakeCallbacks(ctx);
            expectReject("MeasuredFrames=0 rejected", {MakeScenario(1, 0)}, BenchmarkRunOptions{}, cb);
        }
        {
            FakeRunContext ctx;
            auto cb = MakeCallbacks(ctx);
            expectReject("negative WarmupFrames rejected", {MakeScenario(-1, 2)}, BenchmarkRunOptions{}, cb);
        }
        {
            FakeRunContext ctx;
            auto cb = MakeCallbacks(ctx);
            auto bad = MakeScenario(1, 2);
            bad.Width = 0;
            expectReject("zero Width rejected", {bad}, BenchmarkRunOptions{}, cb);
        }

        // warmup=0 valid case: positive finite intervals from initial anchor.
        ScriptedClock clockOk;
        clockOk.AutoStepMs = 4.0;
        ScriptedStatsSource statsOk;
        statsOk.AutoFillGpu = true;
        BenchmarkRunner runnerOk(clockOk, statsOk);
        FakeRunContext ctxOk;
        auto cbOk = MakeCallbacks(ctxOk);
        auto resOk = runnerOk.Run({MakeScenario(0, 3)}, BenchmarkRunOptions{}, cbOk, MakeMetadata());
        Check(resOk.HasValue() && resOk.Value().Scenarios[0].Complete
                  && resOk.Value().Scenarios[0].FrameIntervalMs.Count == 3,
              "WarmupFrames=0 accepted and produces all measured intervals");
    }
}

void TestExactClockMathAndSummary()
{
    ScriptedClock clock;
    clock.ScriptMs = {100.0, 102.0, 105.0, 110.0, 111.0, 114.5, 124.0, 125.0, 126.0, 130.0};
    ScriptedStatsSource stats;
    stats.Queue.push_back(StatsFactory::MakeGpuStats(10, 1, true, 99.0));   // post-warmup baseline retained source 1
    stats.Queue.push_back(StatsFactory::MakeGpuStats(11, 2, true, 1.0));   // interval 10 ms
    stats.Queue.push_back(StatsFactory::MakeGpuStats(12, 3, true, 2.0));   // interval 14 ms
    stats.Queue.push_back(StatsFactory::MakeGpuStats(13, 4, true, 100.0)); // interval 6 ms

    FakeRunContext ctx;
    BenchmarkRunner runner(clock, stats);
    const auto run = runner.Run({MakeScenario(2, 3)}, BenchmarkRunOptions{}, MakeCallbacks(ctx), MakeMetadata());
    Check(run.HasValue(), "exact clock scenario run returns report");
    const auto& r = run.Value().Scenarios[0];
    Check(run.Value().Complete && r.Complete, "scenario and report Complete true on full valid sets");
    Check(clock.Cursor == 10, "IClock Now called exact 3 per measured iteration plus 1 post-warmup anchor (0 during warmup)");
    Check(ctx.RenderCallCount == 5 && ctx.SyncCallCount == 5 && r.WarmupCompleted == 2 && r.MeasuredIterations == 3,
          "render/sync callbacks called exact warmup + measured counts");
    Check(stats.SnapshotCalls == 4, "stats Snapshot called once baseline after warmup plus once per measured iteration");

    CheckNear(r.CpuSubmitMs.Mean, (3.0 + 3.5 + 1.0) / 3.0, 1e-12, "CPU submit mean exact (excludes sync)");
    CheckNear(r.CpuSubmitMs.Min, 1.0, 1e-12, "CPU submit min exact");
    CheckNear(r.CpuSubmitMs.Median, 3.0, 1e-12, "CPU submit median exact");
    CheckNear(r.CpuSubmitMs.Max, 3.5, 1e-12, "CPU submit max exact");

    CheckNear(r.FrameIntervalMs.Min, 6.0, 1e-12, "frame interval min exact");
    CheckNear(r.FrameIntervalMs.Mean, 10.0, 1e-12, "frame interval mean exact (10,14,6)");
    CheckNear(r.FrameIntervalMs.Median, 10.0, 1e-12, "frame interval median exact");
    CheckNear(r.FrameIntervalMs.Max, 14.0, 1e-12, "frame interval max exact");
    CheckNear(r.FpsFromMeanFrameIntervalMs, 100.0, 1e-9, "fpsFromMeanFrameIntervalMs = 1000/10 exact");

    const double expectedFpsMean = (100.0 + (1000.0 / 14.0) + (1000.0 / 6.0)) / 3.0;
    CheckNear(r.Fps.Mean, expectedFpsMean, 1e-9, "per-interval FPS mean exact and distinct from reciprocal mean");
    CheckNear(r.GpuTotalMs.Min, 1.0, 1e-12, "GPU total min excludes baseline retained 99");
    CheckNear(r.GpuTotalMs.Mean, 103.0 / 3.0, 1e-12, "GPU total mean exact (1,2,100)");
    CheckNear(r.GpuTotalMs.Median, 2.0, 1e-12, "GPU total median exact (1,2,100)");
    CheckNear(r.GpuTotalMs.Max, 100.0, 1e-12, "GPU total max exact");
    Check(r.UniqueGpuSourceIdsEvaluated == 3 && r.DuplicateGpuSnapshotCount == 0,
          "baseline retained source ID excluded from measured unique GPU samples");
    Check(r.CountsValid && r.CatalogStarCount == 64 && r.VisibleStarCount == 32
              && r.TargetWidth == 1920 && r.TargetHeight == 1080,
          "scenario counts and target dimensions reported from valid stats snapshot");

    {
        ScriptedClock clockStale;
        clockStale.ScriptMs = {100.0, 102.0, 105.0, 110.0, 111.0, 114.5, 124.0, 125.0, 126.0, 130.0};
        ScriptedStatsSource statsStale;
        for (int i = 0; i < 4; ++i)
        {
            RenderStatistics s = StatsFactory::MakeGpuStats(20 + i, 20 + i, true, 5.0);
            s.CountsValid = true;
            s.VisibleCountValid = false;
            s.VisibleStarCount = 999;
            statsStale.Queue.push_back(s);
        }
        FakeRunContext ctxStale;
        BenchmarkRunner runnerStale(clockStale, statsStale);
        const auto runStale = runnerStale.Run(
            {MakeScenario(2, 3)}, BenchmarkRunOptions{}, MakeCallbacks(ctxStale), MakeMetadata());
        Check(runStale.HasValue(), "stale-visible-count benchmark scenario completes");
        if (runStale.HasValue())
        {
            const auto& rs = runStale.Value().Scenarios[0];
            Check(!rs.CountsValid && rs.VisibleStarCount == 0,
                  "BenchmarkRunner ignores VisibleCountValid=false snapshots and does not report reused count");
        }
    }

    {
        ScriptedClock clockZ;
        clockZ.ScriptMs = {100.0, 102.0, 105.0, 110.0, 111.0, 114.5, 124.0, 125.0, 126.0, 130.0};
        ScriptedStatsSource statsZ;
        for (int i = 0; i < 64; ++i)
        {
            RenderStatistics s = StatsFactory::MakeGpuStats(50 + i, 50 + i, true, 3.0, BloomMode::SoftHdr);
            for (std::size_t p = 0; p < kRenderPassCount; ++p)
            {
                const bool active = (p == 0 || p == 5);
                s.PassGpuTimeValid[p] = active;
                s.PassGpuTimeMs[p] = active ? s.PassGpuTimeMs[p] : 0.0;
            }
            statsZ.Queue.push_back(s);
        }
        BenchmarkScenario zScenario = MakeScenario(2, 3, 3);
        zScenario.Bloom = BloomMode::SoftHdr;
        zScenario.Settings.Bloom = BloomMode::SoftHdr;
        zScenario.Settings.BloomIntensity = 0.0F;
        FakeRunContext ctxZ;
        BenchmarkRunner runnerZ(clockZ, statsZ);
        const auto runZ = runnerZ.Run({zScenario}, BenchmarkRunOptions{}, MakeCallbacks(ctxZ), MakeMetadata());
        Check(runZ.HasValue() && runZ.Value().Scenarios[0].Complete, "zero-intensity Soft benchmark scenario completes");
        if (runZ.HasValue())
        {
            const auto& zr = runZ.Value().Scenarios[0];
            bool maskOk = zr.GpuTotalMs.Count > 0;
            for (std::size_t p = 0; p < kRenderPassCount; ++p)
            {
                const bool expActive = (p == 0 || p == 5);
                if (zr.PassGpu[p].ExpectedActive != expActive || zr.PassGpu[p].Valid != expActive) maskOk = false;
                if (expActive && zr.PassGpu[p].Stats.Count != zr.GpuTotalMs.Count) maskOk = false;
                if (!expActive && (zr.PassGpu[p].Stats.Count != 0 || !zr.PassGpuSamplesMs[p].empty())) maskOk = false;
            }
            Check(maskOk, "zero-intensity Soft BenchmarkRunner expects only StarSplat+Composite with zero bloom samples");
        }
    }

    // Even-count median vs mean distinct: values [1,2,4,97] -> median 3, mean 26.
    ScriptedClock clock2;
    clock2.AutoStepMs = 2.0;
    ScriptedStatsSource stats2;
    stats2.Queue.push_back(StatsFactory::MakeGpuStats(0, 0, false, 0.0)); // baseline invalid
    stats2.Queue.push_back(StatsFactory::MakeGpuStats(1, 10, true, 1.0));
    stats2.Queue.push_back(StatsFactory::MakeGpuStats(2, 11, true, 2.0));
    stats2.Queue.push_back(StatsFactory::MakeGpuStats(3, 12, true, 4.0));
    stats2.Queue.push_back(StatsFactory::MakeGpuStats(4, 13, true, 97.0));
    FakeRunContext ctx2;
    BenchmarkRunner runner2(clock2, stats2);
    const auto r2 = runner2.Run({MakeScenario(1, 4)}, BenchmarkRunOptions{}, MakeCallbacks(ctx2), MakeMetadata());
    Check(r2.HasValue() && r2.Value().Scenarios[0].GpuTotalMs.Valid, "median/mean even scenario valid");
    const auto& gs = r2.Value().Scenarios[0];
    CheckNear(gs.GpuTotalMs.Min, 1.0, 1e-12, "even count min 1");
    CheckNear(gs.GpuTotalMs.Max, 97.0, 1e-12, "even count max 97");
    CheckNear(gs.GpuTotalMs.Median, 3.0, 1e-12, "even count median average of two middle values (2+4)/2=3");
    CheckNear(gs.GpuTotalMs.Mean, 26.0, 1e-12, "even count mean exact (1+2+4+97)/4=26");
    bool passStatsExact = true;
    for (std::size_t p = 0; p < kRenderPassCount; ++p)
    {
        if (p == static_cast<std::size_t>(RenderPass::Upscale))
        {
            if (gs.PassGpu[p].ExpectedActive || gs.PassGpu[p].Valid || gs.PassGpu[p].Stats.Count != 0) passStatsExact = false;
        }
        else if (!gs.PassGpu[p].Valid || gs.PassGpu[p].Stats.Count != 4)
        {
            passStatsExact = false;
        }
    }
    Check(passStatsExact, "five active Soft pass summaries valid with count==4 from same cohort and Upscale inactive zero-count");
}

void TestDeduplicationAndInvalidGpuInputs()
{
    ScriptedClock clock;
    clock.AutoStepMs = 5.0;
    ScriptedStatsSource stats;
    std::vector<RenderStatistics> q;
    q.push_back(StatsFactory::MakeGpuStats(1, 100, true, 999.0));  // baseline source 100 retained
    q.push_back(StatsFactory::MakeGpuStats(2, 100, true, 999.0));  // m1: retained baseline duplicate -> skip
    q.push_back(StatsFactory::MakeGpuStats(3, 101, true, 2.0));    // m2: accept 2.0
    q.push_back(StatsFactory::MakeGpuStats(4, 101, true, 2.0));    // m3: duplicate of 101 -> skip
    q.push_back(StatsFactory::MakeGpuStats(5, 102, false, 777.0)); // m4: GpuTotalTimeValid false -> skip without read
    auto zeroSeq = StatsFactory::MakeGpuStats(6, 0, true, 8.0);
    q.push_back(zeroSeq);                                           // m5: source ID 0 -> skip
    q.push_back(StatsFactory::MakeGpuStats(7, 102, true, -1.0));   // m6: negative total -> unique 102 rejected
    auto nanPass = StatsFactory::MakeGpuStats(8, 103, true, 5.0);
    nanPass.PassGpuTimeMs[2] = std::numeric_limits<double>::quiet_NaN();
    q.push_back(nanPass);                                           // m7: NaN pass -> unique 103 rejected whole cohort
    auto negPass = StatsFactory::MakeGpuStats(9, 104, true, 5.0);
    negPass.PassGpuTimeMs[1] = -0.25; // active BloomPrefilter pass in SoftHdr
    q.push_back(negPass);                                           // m8: negative active pass -> unique 104 rejected whole cohort
    q.push_back(StatsFactory::MakeGpuStats(10, 102, true, 2.0));   // m9: stale lower ID 102 after 104 -> skip
    q.push_back(StatsFactory::MakeGpuStats(11, 105, true, 10.0));  // m10: accept 10.0 -> targets reached (10 iters, 2 GPU)
    stats.Queue = std::move(q);

    FakeRunContext ctx;
    BenchmarkRunner runner(clock, stats);
    auto run = runner.Run({MakeScenario(1, 10, 2)}, BenchmarkRunOptions{}, MakeCallbacks(ctx), MakeMetadata());
    Check(run.HasValue(), "dedup scenario returns report");
    const auto& r = run.Value().Scenarios[0];
    Check(r.MeasuredIterations == 10 && r.GpuTotalMs.Count == 2, "loop stops at exact 10 intervals and 2 unique accepted GPU samples");
    Check(r.GpuTotalSamplesMs.size() == 2
              && std::fabs(r.GpuTotalSamplesMs[0] - 2.0) < 1e-12
              && std::fabs(r.GpuTotalSamplesMs[1] - 10.0) < 1e-12,
          "accepted GPU totals exact [2.0, 10.0] — no retained/stale/invalid samples");
    Check(r.RejectedGpuSampleCount == 3, "3 invalid unique cohorts rejected once each (negative total, NaN pass, negative pass)");
    Check(r.UniqueGpuSourceIdsEvaluated == 5, "5 distinct source IDs evaluated once each (101,102,103,104,105)");
    Check(r.DuplicateGpuSnapshotCount == 3, "3 duplicate/stale snapshots skipped (baseline retained, 101 retained, lower 102)");
    Check(r.Complete && run.Value().Complete, "dedup scenario Complete true with exact targets and full valid pass cohort");
    bool passCohortSize2 = true;
    for (std::size_t p = 0; p < kRenderPassCount; ++p)
    {
        const std::size_t expectedN = (p == static_cast<std::size_t>(RenderPass::Upscale)) ? 0u : 2u;
        if (r.PassGpuSamplesMs[p].size() != expectedN || r.PassGpu[p].Stats.Count != expectedN) passCohortSize2 = false;
    }
    Check(passCohortSize2, "pass sample vectors contain only accepted cohort active passes (size 2; Upscale size 0)");

    // Partial pass validity inside accepted cohort -> pass Valid false and scenario incomplete with pass_mask_incomplete.
    ScriptedClock clock2;
    clock2.AutoStepMs = 5.0;
    ScriptedStatsSource stats2;
    stats2.AutoFillGpu = true;
    stats2.Queue.push_back(StatsFactory::MakeGpuStats(0, 0, false, 0.0)); // baseline invalid
    auto partialPass = StatsFactory::MakeGpuStats(1, 2001, true, 5.0);
    partialPass.PassGpuTimeValid[1] = false;
    partialPass.PassGpuTimeMs[1] = 0.0;
    // Target 2 unique GPU samples -> override AutoSeq start so next auto IDs are > 2001:
    stats2.Queue.push_back(partialPass);
    // Two queued snapshots: baseline (0) then partialPass (2001) accepted; second measured snapshot auto uses AutoSeq=1000? Set AutoSeq=3000.
    stats2.AutoSeq = 3000;
    FakeRunContext ctx2;
    BenchmarkRunner runner2(clock2, stats2);
    auto run2 = runner2.Run({MakeScenario(0, 2, 2)}, BenchmarkRunOptions{}, MakeCallbacks(ctx2), MakeMetadata());
    Check(run2.HasValue(), "partial pass scenario returns report");
    const auto& r2 = run2.Value().Scenarios[0];
    Check(r2.GpuTotalMs.Count == 2 && r2.PassGpu[1].Stats.Count == 1 && !r2.PassGpu[1].Valid
              && r2.PassGpu[0].Valid && r2.PassGpu[0].Stats.Count == 2,
          "per-pass counts reflect only PassGpuTimeValid entries within accepted GPU cohorts");
    Check(!r2.Complete && r2.StopReason == "pass_mask_incomplete",
          "incomplete active pass cohort marks scenario incomplete with pass_mask_incomplete reason");
}

void TestDrainIterationsDoNotInflateMeasuredIntervals()
{
    // GPU source IDs lag by 1 iteration -> last target GPU sample arrives during first drain-only render.
    ScriptedClock clock;
    clock.AutoStepMs = 5.0;
    ScriptedStatsSource stats;
    // Force 1-frame GPU lag explicitly -> 3rd target GPU sample arrives on a drain-only render:
    stats.Queue.push_back(StatsFactory::MakeGpuStats(0, 0, false, 0.0)); // baseline
    stats.Queue.push_back(StatsFactory::MakeGpuStats(1, 0, false, 0.0)); // iter 1 poll: GPU not yet ready
    stats.Queue.push_back(StatsFactory::MakeGpuStats(2, 10, true, 1.0));  // iter 2 poll: GPU seq 10 accepted
    stats.Queue.push_back(StatsFactory::MakeGpuStats(3, 11, true, 2.0));  // iter 3 poll: GPU seq 11 accepted (2/3 so far)
    stats.Queue.push_back(StatsFactory::MakeGpuStats(4, 12, true, 3.0));  // drain iter snapshot: GPU seq 12 accepted (3/3)

    FakeRunContext ctx;
    BenchmarkRunner runner(clock, stats);
    const auto run = runner.Run({MakeScenario(0, 3, 3)}, BenchmarkRunOptions{}, MakeCallbacks(ctx), MakeMetadata());
    Check(run.HasValue(), "drain iteration scenario returns report");
    const auto& r = run.Value().Scenarios[0];
    Check(r.MeasuredIterations == 3 && r.TotalLoopIterations == 4 && r.GpuTotalMs.Count == 3
              && r.FrameIntervalSamplesMs.size() == 3
              && r.CpuSubmitSamplesMs.size() == 3 && r.Complete && r.StopReason == "complete",
          "drain-only render collects trailing GPU sample without inflating MeasuredIterations or interval count");
    Check(ctx.RenderCallCount == 4, "drain scenario issued exactly 4 total render calls (3 measured + 1 drain)");
}

void TestPassMasksClassicVsSoft()
{
    ScriptedClock clock;
    clock.AutoStepMs = 4.0;
    ScriptedStatsSource stats;
    stats.AutoFillGpu = true;
    stats.AutoBloom = BloomMode::Classic;
    FakeRunContext ctx;
    BenchmarkRunner runner(clock, stats);
    auto classicScenario = MakeScenario(1, 4, 4);
    classicScenario.Bloom = BloomMode::Classic;
    classicScenario.Settings.Bloom = BloomMode::Classic;
    const auto classicRun = runner.Run({classicScenario}, BenchmarkRunOptions{}, MakeCallbacks(ctx), MakeMetadata());
    Check(classicRun.HasValue() && classicRun.Value().Scenarios[0].Complete, "Classic scenario completes with 2 active passes");
    const auto& cr = classicRun.Value().Scenarios[0];
    Check(cr.PassGpu[0].ExpectedActive && cr.PassGpu[0].Valid && cr.PassGpu[5].Valid
              && !cr.PassGpu[1].ExpectedActive && !cr.PassGpu[1].Valid && cr.PassGpu[1].Stats.Count == 0,
          "Classic summary marks StarSplat/Composite valid and inactive Soft passes zero-count/invalid");

    // Classic timer anomaly giving non-zero inactive Soft pass counts -> rejected completeness.
    ScriptedStatsSource badStats;
    badStats.AutoFillGpu = true;
    badStats.AutoBloom = BloomMode::SoftHdr; // Soft active passes populated even though scenario is Classic
    ScriptedClock clock2;
    clock2.AutoStepMs = 4.0;
    FakeRunContext ctx2;
    BenchmarkRunner runner2(clock2, badStats);
    const auto badRun = runner2.Run({classicScenario}, BenchmarkRunOptions{}, MakeCallbacks(ctx2), MakeMetadata());
    Check(badRun.HasValue() && !badRun.Value().Scenarios[0].Complete
              && badRun.Value().Scenarios[0].StopReason == "pass_mask_incomplete",
          "Classic scenario with populated inactive Soft pass samples flagged incomplete");

    ScriptedClock clock3;
    clock3.AutoStepMs = 4.0;
    ScriptedStatsSource softOkStats;
    softOkStats.AutoFillGpu = true;
    softOkStats.AutoBloom = BloomMode::SoftHdr;
    FakeRunContext ctx3;
    BenchmarkRunner runner3(clock3, softOkStats);
    const auto softScenario = MakeScenario(1, 4, 4);
    const auto softOk = runner3.Run({softScenario}, BenchmarkRunOptions{}, MakeCallbacks(ctx3), MakeMetadata());
    Check(softOk.HasValue() && softOk.Value().Scenarios[0].Complete,
          "SoftHdr scenario with 5 active passes and zero Upscale samples completes");
    if (softOk.HasValue())
    {
        const auto& sr = softOk.Value().Scenarios[0];
        Check(!sr.PassGpu[4].ExpectedActive && !sr.PassGpu[4].Valid && sr.PassGpu[4].Stats.Count == 0
                  && sr.PassGpuSamplesMs[4].empty()
                  && sr.PassGpu[0].Valid && sr.PassGpu[1].Valid && sr.PassGpu[2].Valid
                  && sr.PassGpu[3].Valid && sr.PassGpu[5].Valid,
              "SoftHdr summary marks folded Upscale expected-inactive zero-count and other 5 passes valid");
    }

    struct UpscalePopulatedStats final : IRenderStatisticsSource
    {
        mutable std::uint64_t Seq = 900;
        RenderStatistics Snapshot() const noexcept override
        {
            const std::uint64_t v = ++Seq;
            RenderStatistics s = StatsFactory::MakeGpuStats(v, v, true, 5.0, BloomMode::SoftHdr);
            s.PassGpuTimeValid[4] = true;
            s.PassGpuTimeMs[4] = 0.5;
            return s;
        }
    } upStats;
    ScriptedClock clock4;
    clock4.AutoStepMs = 4.0;
    BenchmarkRunner runner4(clock4, upStats);
    FakeRunContext ctx4;
    BenchmarkCallbacks cb4;
    cb4.UserContext = &ctx4;
    cb4.PrepareFn = &FakePrepare;
    cb4.RenderFn = &FakeRender;
    cb4.SyncFn = &FakeSync;
    const auto upRun = runner4.Run({softScenario}, BenchmarkRunOptions{}, cb4, MakeMetadata());
    Check(upRun.HasValue() && !upRun.Value().Scenarios[0].Complete
              && upRun.Value().Scenarios[0].StopReason == "pass_mask_incomplete"
              && !upRun.Value().Scenarios[0].PassGpu[4].ExpectedActive
              && upRun.Value().Scenarios[0].PassGpu[4].Stats.Count == 4,
          "SoftHdr with unexpected Upscale pass samples rejected as pass_mask_incomplete");
}

void TestBoundedWaitingAndClockBudgets()
{
    // GPU never valid -> hits deterministic loopIterationCap = max(5,5)*4 + 64 = 84.
    ScriptedClock clock;
    clock.AutoStepMs = 2.0;
    ScriptedStatsSource stats; // AutoFillGpu=false -> all snapshots invalid GPU (GpuTotalTimeValid=false)
    FakeRunContext ctx;
    BenchmarkRunner runner(clock, stats);
    BenchmarkRunOptions opt;
    opt.ScenarioBudgetMs = 1000000.0;
    const auto run = runner.Run({MakeScenario(2, 5, 5)}, opt, MakeCallbacks(ctx), MakeMetadata());
    Check(run.HasValue(), "never-valid GPU scenario returns report");
    const auto& r = run.Value().Scenarios[0];
    const int expectedCap = 5 * 4 + 64;
    Check(r.MeasuredIterations == 5 && r.TotalLoopIterations == static_cast<std::uint64_t>(expectedCap)
              && ctx.RenderCallCount == 2 + expectedCap
              && ctx.SyncCallCount == 2 + expectedCap && clock.Cursor == static_cast<std::size_t>(1 + 3 * expectedCap),
          "bounded iteration cap terminates GPU-starved scenario at exact total loop cap while keeping 5 measured intervals");
    Check(!r.Complete && r.StopReason == "gpu_sample_budget_exhausted",
          "GPU-starved loop stop reason is gpu_sample_budget_exhausted");
    Check(!r.GpuTotalMs.Valid && r.GpuTotalMs.Count == 0 && r.GpuTotalSamplesMs.empty()
              && r.GpuTotalMs.Mean == 0.0 && r.GpuTotalMs.Min == 0.0,
          "zero GPU samples produce invalid summary with zero struct values (serialized as null)");
    Check(run.Value().Errors.size() == 1 && run.Value().Errors[0].Message.find(r.Scenario.Id) != std::string::npos,
          "incomplete scenario report records error containing scenario ID without failing Result value");

    // Scenario clock budget stop after exact 2 iterations with AutoStepMs=30 and budget 100.
    ScriptedClock clockB;
    clockB.AutoStepMs = 30.0;
    ScriptedStatsSource statsB;
    statsB.AutoFillGpu = true;
    FakeRunContext ctxB;
    BenchmarkRunner runnerB(clockB, statsB);
    BenchmarkRunOptions optB;
    optB.ScenarioBudgetMs = 100.0;
    const auto runB = runnerB.Run({MakeScenario(0, 100, 100)}, optB, MakeCallbacks(ctxB), MakeMetadata());
    Check(runB.HasValue(), "time-budget scenario returns report");
    const auto& rb = runB.Value().Scenarios[0];
    Check(rb.MeasuredIterations == 2 && ctxB.RenderCallCount == 2 && rb.StopReason == "scenario_time_budget_exceeded"
              && !rb.Complete && rb.FrameIntervalMs.Count == 2,
          "IClock monotonic budget stops loop at exact 2 iterations and retains actual partial samples");

    // Zero / non-positive frame intervals excluded from valid interval stats and mark scenario incomplete.
    ScriptedClock clockZ;
    clockZ.ScriptMs = {
        100.0,             // anchor
        102.0, 105.0, 100.0, // iter 1: dt = 0 (tEnd 100 - anchor 100) -> invalid
        101.0, 104.0, 106.0, // iter 2: dt = 6 -> valid
        107.0, 109.0, 110.0  // iter 3: dt = 4 -> valid
    };
    ScriptedStatsSource statsZ;
    statsZ.AutoFillGpu = true;
    FakeRunContext ctxZ;
    BenchmarkRunner runnerZ(clockZ, statsZ);
    const auto runZ = runnerZ.Run({MakeScenario(0, 3, 3)}, BenchmarkRunOptions{}, MakeCallbacks(ctxZ), MakeMetadata());
    Check(runZ.HasValue(), "zero-interval scenario returns report");
    const auto& rz = runZ.Value().Scenarios[0];
    Check(rz.MeasuredIterations == 3 && rz.FrameIntervalMs.Count == 2 && rz.InvalidFrameIntervalCount == 1
              && !rz.Complete && rz.StopReason == "frame_interval_invalid",
          "non-positive interval excluded from frame stats and counted in invalidFrameIntervalCount");
}

void TestFailurePaths()
{
    // Warmup render failure on call 2 of warmup=3 -> measured never runs, partial not fabricated.
    {
        ScriptedClock clock;
        clock.AutoStepMs = 5.0;
        ScriptedStatsSource stats;
        stats.AutoFillGpu = true;
        FakeRunContext ctx;
        ctx.FailRenderCalls = {2};
        BenchmarkRunner runner(clock, stats);
        auto s1 = MakeScenario(3, 5);
        auto s2 = MakeScenario(3, 5);
        s2.Id = "scenario-b";
        auto run = runner.Run({s1, s2}, BenchmarkRunOptions{}, MakeCallbacks(ctx), MakeMetadata());
        Check(run.HasValue() && !run.Value().Complete, "warmup failure returns complete:false report (not Result error)");
        Check(ctx.RenderCallCount == 2 && ctx.SyncCallCount == 1 && ctx.PrepareCallCount == 1,
              "warmup render failure stops before later scenarios with StopOnFailure default true");
        const auto& r = run.Value().Scenarios.at(0);
        Check(!r.Complete && r.StopReason == "render_failed" && r.WarmupCompleted == 1 && r.MeasuredIterations == 0
                  && r.GpuTotalMs.Count == 0 && !r.GpuTotalMs.Valid && r.GpuTotalSamplesMs.empty(),
              "warmup failure produces zero fabricated measured/GPU samples");
        Check(run.Value().Errors.size() == 1
                  && run.Value().Errors[0].Message.find("scenario-a") != std::string::npos
                  && run.Value().Errors[0].Message.find("warmup render") != std::string::npos
                  && run.Value().FailedScenarioIds.size() == 1
                  && run.Value().FailedScenarioIds[0] == "scenario-a",
              "warmup failure report errors identify failing scenario and stage");
    }

    // Measured render failure on 3rd global render call (1 warmup + 1 measured success + failing 2nd measured).
    {
        ScriptedClock clock;
        clock.AutoStepMs = 5.0;
        ScriptedStatsSource stats;
        stats.AutoFillGpu = true;
        FakeRunContext ctx;
        ctx.FailRenderCalls = {3};
        BenchmarkRunner runner(clock, stats);
        auto s1 = MakeScenario(1, 5);
        auto s2 = MakeScenario(1, 5);
        s2.Id = "scenario-b";
        auto run = runner.Run({s1, s2}, BenchmarkRunOptions{}, MakeCallbacks(ctx), MakeMetadata());
        Check(run.HasValue(), "measured failure returns report value");
        const auto& r = run.Value().Scenarios[0];
        Check(r.MeasuredIterations == 1 && r.GpuTotalMs.Count == 1 && r.GpuTotalMs.Valid
                  && !r.Complete && r.StopReason == "render_failed" && r.ErrorMessage.find("scenario-a") != std::string::npos,
              "measured failure retains only prior valid samples and marks scenario failed with scenario ID");
        Check(run.Value().Scenarios.size() == 1 && run.Value().FailedScenarioIds.size() == 1,
              "StopOnFailure=true stops after first failed measured scenario");

        // StopOnFailure=false continues subsequent scenarios and reports both statuses.
        FakeRunContext ctx2;
        ctx2.FailRenderCalls = {3}; // fails on scenario-a call 3; scenario-b render calls 4+ succeed
        ScriptedClock clock2;
        clock2.AutoStepMs = 5.0;
        ScriptedStatsSource stats2;
        stats2.AutoFillGpu = true;
        BenchmarkRunner runner2(clock2, stats2);
        BenchmarkRunOptions optNoStop;
        optNoStop.StopOnFailure = false;
        auto s1b = MakeScenario(1, 2);
        auto s2b = MakeScenario(1, 2);
        s2b.Id = "scenario-b";
        auto run2 = runner2.Run({s1b, s2b}, optNoStop, MakeCallbacks(ctx2), MakeMetadata());
        Check(run2.HasValue() && run2.Value().Scenarios.size() == 2
                  && !run2.Value().Scenarios[0].Complete && run2.Value().Scenarios[1].Complete
                  && !run2.Value().Complete && run2.Value().FailedScenarioIds.size() == 1
                  && run2.Value().FailedScenarioIds[0] == "scenario-a",
              "StopOnFailure=false continues and isolates failure to failed scenario ID");
    }

    // Sync failure path.
    {
        ScriptedClock clock;
        clock.AutoStepMs = 5.0;
        ScriptedStatsSource stats;
        stats.AutoFillGpu = true;
        FakeRunContext ctx;
        ctx.FailSyncAtCall = 2; // warmup sync call 1 succeeds, measured sync call 2 fails
        BenchmarkRunner runner(clock, stats);
        const auto run = runner.Run({MakeScenario(1, 5)}, BenchmarkRunOptions{}, MakeCallbacks(ctx), MakeMetadata());
        Check(run.HasValue() && !run.Value().Scenarios[0].Complete
                  && run.Value().Scenarios[0].StopReason == "sync_failed"
                  && run.Value().Errors[0].Message.find("sync") != std::string::npos,
              "SyncFn failure propagates into sync_failed incomplete scenario with scenario error");
    }

    // Optional PrepareFn failure path -> RenderFn never called; PrepareFn=nullptr allowed and works.
    {
        ScriptedClock clock;
        clock.AutoStepMs = 5.0;
        ScriptedStatsSource stats;
        stats.AutoFillGpu = true;
        FakeRunContext ctx;
        ctx.FailPrepare = true;
        BenchmarkRunner runner(clock, stats);
        const auto run = runner.Run({MakeScenario(1, 3)}, BenchmarkRunOptions{}, MakeCallbacks(ctx), MakeMetadata());
        Check(run.HasValue() && !run.Value().Scenarios[0].Complete
                  && run.Value().Scenarios[0].StopReason == "prepare_failed"
                  && ctx.RenderCallCount == 0 && ctx.PrepareCallCount == 1,
              "PrepareFn failure marks prepare_failed without invoking RenderFn");

        FakeRunContext ctx2;
        auto cb = MakeCallbacks(ctx2);
        cb.PrepareFn = nullptr;
        ScriptedClock clock3;
        clock3.AutoStepMs = 5.0;
        ScriptedStatsSource stats3;
        stats3.AutoFillGpu = true;
        BenchmarkRunner runner3(clock3, stats3);
        const auto run3 = runner3.Run({MakeScenario(1, 3)}, BenchmarkRunOptions{}, cb, MakeMetadata());
        Check(run3.HasValue() && run3.Value().Complete && ctx2.PrepareCallCount == 0,
              "PrepareFn=nullptr allowed and completes scenarios");
    }
}

void TestReferenceGradeRules()
{
    std::vector<BenchmarkScenario> full32;
    full32.reserve(32);
    for (int i = 0; i < 32; ++i)
    {
        auto s = MakeScenario(0, 2, 2);
        s.Id = "s" + std::to_string(i);
        s.Bloom = (i % 2 == 0) ? BloomMode::Classic : BloomMode::SoftHdr;
        s.Settings.Bloom = s.Bloom;
        full32.push_back(s);
    }

    // Use a bloom-aware fake source driven by RenderFn storing last scenario Bloom.
    struct AwareStats final : IRenderStatisticsSource
    {
        BloomMode CurrentBloom = BloomMode::SoftHdr;
        mutable std::uint64_t Seq = 500;
        RenderStatistics Snapshot() const noexcept override
        {
            ++Seq;
            return StatsFactory::MakeGpuStats(Seq, Seq, true, 2.0, CurrentBloom);
        }
    };
    struct AwareCtx
    {
        AwareStats* Stats = nullptr;
    };
    auto renderAware = [](void* p, const BenchmarkScenario& s) -> Result<None>
    {
        auto* c = static_cast<AwareCtx*>(p);
        c->Stats->CurrentBloom = s.Bloom;
        return Result<None>::Success();
    };
    auto syncAware = [](void*) -> Result<None> { return Result<None>::Success(); };

    auto runFull = [&](BenchmarkRunMetadata meta) -> BenchmarkReport
    {
        AwareStats stats;
        AwareCtx ctx{&stats};
        ScriptedClock clock;
        clock.AutoStepMs = 4.0;
        BenchmarkCallbacks cb;
        cb.UserContext = &ctx;
        cb.RenderFn = renderAware;
        cb.SyncFn = syncAware;
        BenchmarkRunner runner(clock, stats);
        auto res = runner.Run(full32, BenchmarkRunOptions{}, cb, meta);
        return std::move(res).Value();
    };

    const auto good = runFull(MakeMetadata(true, false, "full"));
    Check(good.Complete && good.CompletedScenarioCount == 32 && good.ReferenceGrade,
          "ReferenceGrade=true only on complete 32-scenario hardware non-Debug full run");
    Check(!runFull(MakeMetadata(true, false, "smoke")).ReferenceGrade,
          "ReferenceGrade=false for smoke mode even when hardware complete");
    const auto customRun = runFull(MakeMetadata(true, false, "custom"));
    Check(customRun.Complete && customRun.Mode == "custom" && !customRun.ReferenceGrade,
          "ReferenceGrade=false and mode preserved for custom mode even on complete 32-scenario Release hardware run");
    Check(!runFull(MakeMetadata(true, true, "full")).ReferenceGrade,
          "ReferenceGrade=false for Debug build even on full hardware complete run");
    Check(!runFull(MakeMetadata(false, false, "full")).ReferenceGrade,
          "ReferenceGrade=false when IsHardware=false (WARP/non-hardware)");
}

void TestZeroAllocationDuringMeasuredLoop()
{
    ScriptedClock clock;
    clock.AutoStepMs = 6.0;
    ScriptedStatsSource stats;
    stats.AutoFillGpu = true;
    FakeRunContext ctx;
    ctx.MeasureTrackStartCall = 6;  // first measured RenderFn after 5 warmup renders
    ctx.MeasureTrackStopCall = 55;  // stop tracking before last (50th) measured RenderFn -> covers 49 inter-render windows
    BenchmarkRunner runner(clock, stats);
    auto cb = MakeCallbacks(ctx);
    const auto run = runner.Run({MakeScenario(5, 50, 50)}, BenchmarkRunOptions{}, cb, MakeMetadata());
    TTrackAllocations = false;
    Check(run.HasValue() && run.Value().Complete, "zero-alloc measurement scenario completed");
    Check(TAllocationCount == 0,
          "zero heap allocations inside BenchmarkRunner between measured RenderFn calls (reserved push_back hot path)");
}
} // namespace

int main()
{
    TestClockUnitsAndValidation();
    TestExactClockMathAndSummary();
    TestDeduplicationAndInvalidGpuInputs();
    TestDrainIterationsDoNotInflateMeasuredIntervals();
    TestPassMasksClassicVsSoft();
    TestBoundedWaitingAndClockBudgets();
    TestFailurePaths();
    TestReferenceGradeRules();
    TestZeroAllocationDuringMeasuredLoop();

    TTrackAllocations = false;
    std::cout << "BenchmarkRunnerTests: checks=" << Checks << " failures=" << Failures << '\n';
    return Failures == 0 ? 0 : 1;
}
