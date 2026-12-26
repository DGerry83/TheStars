#include "Application/Performance/BenchmarkRunner.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace TheStars
{
namespace
{
constexpr std::size_t kPassCount = kRenderPassCount;

BenchmarkSummaryStats ComputeSummary(const std::vector<double>& values)
{
    BenchmarkSummaryStats summary;
    std::vector<double> clean;
    clean.reserve(values.size());
    for (const double v : values)
    {
        if (std::isfinite(v))
        {
            clean.push_back(v);
        }
    }
    summary.Count = static_cast<std::uint64_t>(clean.size());
    summary.Valid = summary.Count > 0;
    if (clean.empty())
    {
        return summary;
    }
    std::sort(clean.begin(), clean.end());
    long double sum = 0.0L;
    for (const double v : clean)
    {
        sum += static_cast<long double>(v);
    }
    summary.Min = clean.front();
    summary.Max = clean.back();
    summary.Mean = static_cast<double>(sum / static_cast<long double>(clean.size()));
    const std::size_t n = clean.size();
    if ((n % 2u) == 1u)
    {
        summary.Median = clean[n / 2u];
    }
    else
    {
        const double a = clean[n / 2u - 1u];
        const double b = clean[n / 2u];
        summary.Median = a + (b - a) * 0.5;
    }
    return summary;
}

bool IsValidNonNegativeFinite(double value) noexcept
{
    return std::isfinite(value) && value >= 0.0;
}

bool ExpectedPassActive(BloomMode bloom, float bloomIntensity, std::size_t passIndex) noexcept
{
    if (bloom == BloomMode::Classic)
    {
        return passIndex == static_cast<std::size_t>(RenderPass::StarSplat)
            || passIndex == static_cast<std::size_t>(RenderPass::Composite);
    }
    if (passIndex >= kPassCount || passIndex == static_cast<std::size_t>(RenderPass::Upscale))
    {
        return false;
    }
    if (passIndex == static_cast<std::size_t>(RenderPass::StarSplat)
        || passIndex == static_cast<std::size_t>(RenderPass::Composite))
    {
        return true;
    }
    return bloomIntensity != 0.0F;
}

Error MakeScenarioError(const BenchmarkScenario& scenario, const std::string& stage, const Error& cause)
{
    Error error = cause;
    error.Message = scenario.Id + ": " + stage + " failed: " + cause.Message;
    if (!error.Field.has_value())
    {
        error.Field = scenario.Id;
    }
    return error;
}
} // namespace

BenchmarkRunner::BenchmarkRunner(IClock& clock, IRenderStatisticsSource& statisticsSource) noexcept
    : Clock_(&clock), Stats_(&statisticsSource)
{
}

Result<BenchmarkReport> BenchmarkRunner::Run(
    const std::vector<BenchmarkScenario>& scenarios,
    const BenchmarkRunOptions& options,
    const BenchmarkCallbacks& callbacks,
    const BenchmarkRunMetadata& metadata) const
{
    if (callbacks.RenderFn == nullptr)
    {
        Error e(ErrorCode::InvalidInput, "BenchmarkRunner requires a non-null RenderFn callback");
        e.Field = "renderCallback";
        return Result<BenchmarkReport>::Failure(e);
    }
    if (callbacks.SyncFn == nullptr)
    {
        Error e(ErrorCode::InvalidInput, "BenchmarkRunner requires a non-null SyncFn callback");
        e.Field = "syncCallback";
        return Result<BenchmarkReport>::Failure(e);
    }
    if (!std::isfinite(options.ScenarioBudgetMs) || options.ScenarioBudgetMs <= 0.0)
    {
        Error e(ErrorCode::InvalidInput, "ScenarioBudgetMs must be finite and > 0");
        e.Field = "scenarioBudgetMs";
        return Result<BenchmarkReport>::Failure(e);
    }
    if (scenarios.empty())
    {
        Error e(ErrorCode::InvalidInput, "BenchmarkRunner requires at least one scenario");
        e.Field = "scenarios";
        return Result<BenchmarkReport>::Failure(e);
    }
    for (const BenchmarkScenario& s : scenarios)
    {
        if (s.Id.empty() || s.CatalogSnapshot == nullptr || s.Width == 0U || s.Height == 0U
            || s.WarmupFrames < 0 || s.WarmupFrames > kBenchmarkMaxAllowedWarmupFrames
            || s.MeasuredFrames < 1 || s.MeasuredFrames > kBenchmarkMaxAllowedMeasuredFrames
            || s.TargetGpuSamples < 1 || s.TargetGpuSamples > kBenchmarkMaxAllowedTargetSamples)
        {
            Error e(ErrorCode::InvalidInput, "Invalid benchmark scenario parameters for scenario " + s.Id);
            e.Field = "scenarios." + s.Id;
            return Result<BenchmarkReport>::Failure(e);
        }
    }

    BenchmarkReport report;
    report.Mode = metadata.Mode;
    report.DriverRequest = metadata.DriverRequest;
    report.ScenarioBudgetMs = options.ScenarioBudgetMs;
    report.Environment = metadata.Environment;
    report.Measurement.SyncStrategy = metadata.SyncStrategy;
    report.Measurement.EventRingSize = metadata.EventRingSize;
    report.Measurement.MaxFramesInFlight = metadata.MaxFramesInFlight;
    report.Measurement.MaxEventWaitMs = metadata.MaxEventWaitMs;
    report.Measurement.Vsync = false;
    report.Measurement.RenderTargetFormat = metadata.RenderTargetFormat;
    report.Measurement.DedupRule =
        "GpuTotalTimeValid && GpuTimingsFrameSequence != 0 && GpuTimingsFrameSequence > lastEvaluatedGpuSourceSeq "
        "(post-warmup baseline initialized to baseline snapshot GpuTimingsFrameSequence); strictly increasing source IDs "
        "accepted at most once and evaluation cursor advances on evaluation, so retained or stale source IDs never re-accepted.";
    report.Measurement.FrameIntervalDefinition =
        "Monotonic IClock interval between end-of-iteration timestamps (tEnd - prevIterationEnd) of measured iterations; "
        "first reference is post-warmup anchor. Extra drain-only loop renders needed to finish collecting target unique GPU "
        "samples after MeasuredFrames intervals are collected do not add extra interval/CPU-submit samples (their unique GPU "
        "samples do count; TotalLoopIterations reports all measured-phase render iterations). Only finite intervals > 0 ms "
        "enter frame/FPS stats.";
    report.Measurement.CpuSubmitDefinition =
        "IClock interval (tAfterRender - tBeforeRender) immediately around the checked render callback only; "
        "excludes external GPU sync and stats snapshot.";
    report.Measurement.FpsDefinition =
        "FPS summary computed from per-interval 1000/frameIntervalMs for each valid positive finite frame interval; "
        "fpsFromMeanFrameIntervalMs = 1000/mean(frameIntervalMs). Offscreen non-vsync measurements are not universal FPS guarantees.";
    report.Measurement.PassSampleDefinition =
        "Per-pass samples collected only from accepted unique valid GPU total cohorts where PassGpuTimeValid[p] is true; "
        "pass Valid requires ExpectedActive and count == accepted GPU total count. Classic expects StarSplat and Composite; "
        "SoftHdr with BloomIntensity > 0 expects StarSplat, BloomPrefilter, HorizontalBlur, VerticalBlur, and Composite; "
        "SoftHdr with BloomIntensity == 0 skips bloom passes and expects only StarSplat and Composite (Upscale folded into Composite "
        "and always expected inactive with zero samples, as are skipped bloom passes).";
    report.Measurement.CpuGenerationDefinition =
        "Procedural CPU generation time measured once per immutable catalog via SystemClock around synchronous "
        "ProceduralCatalogGenerator::Generate(recipe) on calling thread (not presenter submission-to-drain latency); "
        "reused across that catalog's scenarios. Bundled STRC catalog reports separate catalogLoadTimeMs and "
        "cpuGenerationTimeValid=false.";
    report.Measurement.MedianDefinition =
        "Sorted exact order statistic: middle value for odd count, arithmetic mean of two middle values for even count.";

    report.ExpectedScenarioCount = scenarios.size();
    report.Scenarios.reserve(scenarios.size());
    report.FailedScenarioIds.reserve(scenarios.size());

    auto runOneScenario = [&](const BenchmarkScenario& scenario) -> BenchmarkScenarioResult
    {
        BenchmarkScenarioResult res;
        res.Scenario = scenario;
        const std::uint64_t targetGpu = static_cast<std::uint64_t>(scenario.TargetGpuSamples);
        const std::uint64_t targetFrames = static_cast<std::uint64_t>(scenario.MeasuredFrames);
        const std::uint64_t maxLoopIterations = std::max(targetGpu, targetFrames) * 4ULL + 64ULL;

        res.FrameIntervalSamplesMs.reserve(static_cast<std::size_t>(maxLoopIterations));
        res.FpsSamples.reserve(static_cast<std::size_t>(maxLoopIterations));
        res.CpuSubmitSamplesMs.reserve(static_cast<std::size_t>(maxLoopIterations));
        res.GpuTotalSamplesMs.reserve(static_cast<std::size_t>(maxLoopIterations));
        for (auto& pv : res.PassGpuSamplesMs)
        {
            pv.reserve(static_cast<std::size_t>(maxLoopIterations));
        }

        bool failed = false;
        auto failScenario = [&](const char* stopReason, const Error& err, const char* stage)
        {
            failed = true;
            res.Complete = false;
            res.StopReason = stopReason;
            Error enriched = MakeScenarioError(scenario, stage, err);
            res.ErrorMessage = enriched.Message;
            report.Errors.push_back(enriched);
        };

        if (callbacks.PrepareFn != nullptr)
        {
            const Result<None> prep = callbacks.PrepareFn(callbacks.UserContext, scenario);
            if (!prep.HasValue())
            {
                failScenario("prepare_failed", prep.Error(), "scenario preparation");
            }
        }

        if (!failed)
        {
            for (int w = 0; w < scenario.WarmupFrames; ++w)
            {
                const Result<None> r = callbacks.RenderFn(callbacks.UserContext, scenario);
                if (!r.HasValue())
                {
                    failScenario("render_failed", r.Error(), "warmup render");
                    break;
                }
                const Result<None> s = callbacks.SyncFn(callbacks.UserContext);
                if (!s.HasValue())
                {
                    failScenario("sync_failed", s.Error(), "warmup sync");
                    break;
                }
                ++res.WarmupCompleted;
            }
        }

        std::uint64_t lastEvaluatedGpuSourceSeq = 0;
        MonotonicTimestamp scenarioStartTime{};
        MonotonicTimestamp prevIterationEnd{};
        if (!failed)
        {
            const RenderStatistics baseline = Stats_->Snapshot();
            lastEvaluatedGpuSourceSeq = baseline.GpuTimingsFrameSequence;
            scenarioStartTime = Clock_->Now();
            prevIterationEnd = scenarioStartTime;
        }

        std::uint64_t loopIterations = 0;
        if (!failed)
        {
            while (loopIterations < maxLoopIterations)
            {
                const bool iterationsDone = res.MeasuredIterations >= targetFrames;
                const bool gpuTargetDone = res.GpuTotalSamplesMs.size() >= targetGpu;
                if (iterationsDone && gpuTargetDone)
                {
                    res.StopReason = "complete";
                    break;
                }
                if ((prevIterationEnd - scenarioStartTime).count() > options.ScenarioBudgetMs)
                {
                    res.StopReason = "scenario_time_budget_exceeded";
                    break;
                }

                const MonotonicTimestamp tBeforeRender = Clock_->Now();
                const Result<None> r = callbacks.RenderFn(callbacks.UserContext, scenario);
                if (!r.HasValue())
                {
                    failScenario("render_failed", r.Error(), "measured render");
                    break;
                }
                const MonotonicTimestamp tAfterRender = Clock_->Now();
                const Result<None> sr = callbacks.SyncFn(callbacks.UserContext);
                if (!sr.HasValue())
                {
                    failScenario("sync_failed", sr.Error(), "measured sync");
                    break;
                }
                const RenderStatistics snap = Stats_->Snapshot();
                const MonotonicTimestamp tEnd = Clock_->Now();

                const double intervalMs = (tEnd - prevIterationEnd).count();
                prevIterationEnd = tEnd;
                ++loopIterations;

                if (res.MeasuredIterations < targetFrames)
                {
                    const double cpuSubmitMs = (tAfterRender - tBeforeRender).count();
                    if (std::isfinite(cpuSubmitMs) && cpuSubmitMs >= 0.0)
                    {
                        res.CpuSubmitSamplesMs.push_back(cpuSubmitMs);
                    }
                    if (std::isfinite(intervalMs) && intervalMs > 0.0)
                    {
                        res.FrameIntervalSamplesMs.push_back(intervalMs);
                        res.FpsSamples.push_back(1000.0 / intervalMs);
                    }
                    else
                    {
                        ++res.InvalidFrameIntervalCount;
                    }
                    ++res.MeasuredIterations;
                }

                if (snap.CountsValid && snap.VisibleCountValid)
                {
                    res.CountsValid = true;
                    res.CatalogStarCount = snap.CatalogStarCount;
                    res.VisibleStarCount = snap.VisibleStarCount;
                    if (snap.TargetWidth != 0U && snap.TargetHeight != 0U)
                    {
                        res.TargetWidth = snap.TargetWidth;
                        res.TargetHeight = snap.TargetHeight;
                    }
                }

                if (snap.GpuTotalTimeValid && snap.GpuTimingsFrameSequence != 0U)
                {
                    if (snap.GpuTimingsFrameSequence <= lastEvaluatedGpuSourceSeq)
                    {
                        ++res.DuplicateGpuSnapshotCount;
                    }
                    else
                    {
                        lastEvaluatedGpuSourceSeq = snap.GpuTimingsFrameSequence;
                        ++res.UniqueGpuSourceIdsEvaluated;
                        bool cohortValid = IsValidNonNegativeFinite(snap.GpuTotalTimeMs);
                        for (std::size_t p = 0; p < kPassCount; ++p)
                        {
                            if (snap.PassGpuTimeValid[p] && !IsValidNonNegativeFinite(snap.PassGpuTimeMs[p]))
                            {
                                cohortValid = false;
                            }
                        }
                        if (cohortValid)
                        {
                            res.GpuTotalSamplesMs.push_back(snap.GpuTotalTimeMs);
                            for (std::size_t p = 0; p < kPassCount; ++p)
                            {
                                if (snap.PassGpuTimeValid[p])
                                {
                                    res.PassGpuSamplesMs[p].push_back(snap.PassGpuTimeMs[p]);
                                }
                            }
                        }
                        else
                        {
                            ++res.RejectedGpuSampleCount;
                        }
                    }
                }
            }

            if (!failed && loopIterations >= maxLoopIterations && res.StopReason != "complete")
            {
                if (res.MeasuredIterations >= targetFrames
                    && res.GpuTotalSamplesMs.size() >= static_cast<std::size_t>(targetGpu))
                {
                    res.StopReason = "complete";
                }
                else
                {
                    res.StopReason = (res.MeasuredIterations >= targetFrames)
                        ? "gpu_sample_budget_exhausted"
                        : "iteration_budget_exhausted";
                }
            }
        }
        res.TotalLoopIterations = loopIterations;

        res.FrameIntervalMs = ComputeSummary(res.FrameIntervalSamplesMs);
        res.Fps = ComputeSummary(res.FpsSamples);
        res.CpuSubmitMs = ComputeSummary(res.CpuSubmitSamplesMs);
        res.GpuTotalMs = ComputeSummary(res.GpuTotalSamplesMs);
        if (res.FrameIntervalMs.Valid && res.FrameIntervalMs.Mean > 0.0 && std::isfinite(res.FrameIntervalMs.Mean))
        {
            res.FpsFromMeanFrameIntervalMs = 1000.0 / res.FrameIntervalMs.Mean;
            res.FpsFromMeanFrameIntervalValid = std::isfinite(res.FpsFromMeanFrameIntervalMs);
        }

        for (std::size_t p = 0; p < kPassCount; ++p)
        {
            res.PassGpu[p].ExpectedActive = ExpectedPassActive(scenario.Bloom, scenario.Settings.BloomIntensity, p);
            res.PassGpu[p].Stats = ComputeSummary(res.PassGpuSamplesMs[p]);
            res.PassGpu[p].Valid = res.PassGpu[p].ExpectedActive
                && res.PassGpu[p].Stats.Valid
                && res.PassGpu[p].Stats.Count == res.GpuTotalMs.Count
                && res.GpuTotalMs.Count > 0;
        }

        if (!res.CountsValid)
        {
            res.CatalogStarCount = static_cast<std::uint64_t>(scenario.CatalogSnapshot->Size());
        }
        if (res.TargetWidth == 0U || res.TargetHeight == 0U)
        {
            res.TargetWidth = scenario.Width;
            res.TargetHeight = scenario.Height;
        }

        bool passesComplete = true;
        for (const auto& pass : res.PassGpu)
        {
            if (pass.ExpectedActive)
            {
                passesComplete = passesComplete && pass.Valid;
            }
            else if (pass.Stats.Count != 0)
            {
                passesComplete = false;
            }
        }

        res.Complete = !failed && res.StopReason == "complete"
            && res.MeasuredIterations == targetFrames
            && res.GpuTotalSamplesMs.size() == static_cast<std::size_t>(targetGpu)
            && res.GpuTotalMs.Count == targetGpu
            && res.FrameIntervalMs.Valid
            && res.InvalidFrameIntervalCount == 0
            && res.FrameIntervalMs.Count == targetFrames
            && passesComplete;
        if (!res.Complete && !failed && res.StopReason == "complete")
        {
            if (!passesComplete)
            {
                res.StopReason = "pass_mask_incomplete";
            }
            else if (res.FrameIntervalMs.Count != targetFrames || res.InvalidFrameIntervalCount != 0)
            {
                res.StopReason = "frame_interval_invalid";
            }
            else
            {
                res.StopReason = "gpu_sample_count_mismatch";
            }
        }
        return res;
    };

    for (const BenchmarkScenario& scenario : scenarios)
    {
        BenchmarkScenarioResult result = runOneScenario(scenario);
        if (result.Complete)
        {
            ++report.CompletedScenarioCount;
        }
        else
        {
            report.FailedScenarioIds.push_back(scenario.Id);
            if (result.ErrorMessage.empty())
            {
                Error e(ErrorCode::RenderInitializationFailed,
                        scenario.Id + ": benchmark scenario incomplete (" + result.StopReason + ")");
                e.Field = scenario.Id;
                report.Errors.push_back(e);
            }
        }
        const bool failedScenario = !result.Complete;
        report.Scenarios.push_back(std::move(result));
        if (failedScenario && options.StopOnFailure)
        {
            break;
        }
    }

    report.Complete = report.FailedScenarioIds.empty()
        && report.Scenarios.size() == scenarios.size()
        && report.CompletedScenarioCount == scenarios.size();
    report.ReferenceGrade = !report.Environment.IsDebugBuild
        && report.Environment.BuildConfiguration != "Debug"
        && metadata.Mode == "full"
        && report.Environment.IsHardware
        && report.Complete
        && scenarios.size() == 32U;
    return Result<BenchmarkReport>::Success(std::move(report));
}
} // namespace TheStars
