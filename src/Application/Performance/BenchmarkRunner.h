#pragma once

#include "Application/Performance/IClock.h"
#include "Application/Performance/IRenderStatisticsSource.h"
#include "TheStars/Core/Camera.h"
#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/Error.h"
#include "TheStars/Core/GenerationSettings.h"
#include "TheStars/Core/RenderSettings.h"
#include "TheStars/Core/RenderStatistics.h"
#include "TheStars/Core/Result.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace TheStars
{
inline constexpr int kBenchmarkMaxAllowedWarmupFrames = 100000;
inline constexpr int kBenchmarkMaxAllowedMeasuredFrames = 100000;
inline constexpr int kBenchmarkMaxAllowedTargetSamples = 100000;

struct BenchmarkSummaryStats
{
    std::uint64_t Count = 0;
    bool Valid = false;
    double Min = 0.0;
    double Mean = 0.0;
    double Median = 0.0;
    double Max = 0.0;

    bool operator==(const BenchmarkSummaryStats&) const = default;
};

struct BenchmarkPassSummary
{
    bool ExpectedActive = false;
    bool Valid = false;
    BenchmarkSummaryStats Stats{};
};

struct BenchmarkScenario
{
    std::string Id;
    std::string Label;
    std::string CatalogKey;
    std::string CatalogDisplayName;
    std::string CatalogSourcePath;
    std::uint64_t CatalogFileSizeBytes = 0;
    std::uint64_t CatalogStarCount = 0;
    std::uint32_t Width = 0;
    std::uint32_t Height = 0;
    BloomMode Bloom = BloomMode::SoftHdr;
    StarSizeMode SizeMode = StarSizeMode::Legacy;
    RenderSettings Settings{};
    Camera Camera{};
    bool HasRecipe = false;
    GenerationRecipe Recipe{};
    std::map<std::string, double> RecipeSettings;
    double CpuGenerationTimeMs = 0.0;
    bool CpuGenerationTimeValid = false;
    double CatalogLoadTimeMs = 0.0;
    bool CatalogLoadTimeValid = false;
    int WarmupFrames = 20;
    int MeasuredFrames = 120;
    int TargetGpuSamples = 120;
    std::shared_ptr<const Catalog> CatalogSnapshot;
};

struct BenchmarkRunOptions
{
    double ScenarioBudgetMs = 30000.0;
    bool StopOnFailure = true;
};

using BenchmarkPrepareFn = Result<None> (*)(void* userContext, const BenchmarkScenario& scenario);
using BenchmarkRenderFn = Result<None> (*)(void* userContext, const BenchmarkScenario& scenario);
using BenchmarkSyncFn = Result<None> (*)(void* userContext);

struct BenchmarkCallbacks
{
    void* UserContext = nullptr;
    BenchmarkPrepareFn PrepareFn = nullptr; // optional; nullptr means no preparation hook needed
    BenchmarkRenderFn RenderFn = nullptr;   // required, checked
    BenchmarkSyncFn SyncFn = nullptr;       // required, checked
};

struct BenchmarkEnvironment
{
    std::string ExecutableName = "TheStarsBenchmark";
    std::string ExecutableVersion = "0.1.0";
    std::string BuildConfiguration = "Release";
    bool IsDebugBuild = false;
    std::string CompilerDescription;
    std::string GeneratedUtcIso;
    std::string OsDescription;
    std::string CpuName;
    std::uint32_t CpuLogicalCores = 0;
    std::string GpuName;
    std::uint32_t GpuVendorId = 0;
    std::uint32_t GpuDeviceId = 0;
    std::uint32_t GpuSubSysId = 0;
    std::uint64_t GpuDedicatedVideoMemoryBytes = 0;
    std::string GpuAdapterLuid;
    std::string GpuDriverVersion;
    std::string GpuDriverDate;
    std::string DriverType = "hardware"; // "hardware" or "warp"
    bool IsHardware = false;
};

struct BenchmarkRunMetadata
{
    BenchmarkEnvironment Environment;
    std::string Mode = "full";          // "full" or "smoke"
    std::string DriverRequest = "hardware";
    std::string SyncStrategy = "offscreen_flush_event_sync";
    int EventRingSize = 8;
    int MaxFramesInFlight = 2;
    double MaxEventWaitMs = 250.0;
    std::string RenderTargetFormat = "DXGI_FORMAT_R8G8B8A8_UNORM";
};

struct BenchmarkMeasurementSemantics
{
    std::string SyncStrategy = "offscreen_flush_event_sync";
    int EventRingSize = 8;
    int MaxFramesInFlight = 2;
    double MaxEventWaitMs = 250.0;
    bool Vsync = false;
    std::string RenderTargetFormat = "DXGI_FORMAT_R8G8B8A8_UNORM";
    std::string DedupRule;
    std::string FrameIntervalDefinition;
    std::string CpuSubmitDefinition;
    std::string FpsDefinition;
    std::string PassSampleDefinition;
    std::string CpuGenerationDefinition;
    std::string MedianDefinition;
};

struct BenchmarkScenarioResult
{
    BenchmarkScenario Scenario;
    bool Complete = false;
    std::string StopReason;
    std::string ErrorMessage;
    std::uint64_t WarmupCompleted = 0;
    std::uint64_t MeasuredIterations = 0; // measured frame-interval samples count (<= Scenario.MeasuredFrames)
    std::uint64_t TotalLoopIterations = 0; // all measured-phase render loop iterations including GPU-drain iterations
    std::uint64_t InvalidFrameIntervalCount = 0;
    std::uint64_t UniqueGpuSourceIdsEvaluated = 0;
    std::uint64_t RejectedGpuSampleCount = 0;
    std::uint64_t DuplicateGpuSnapshotCount = 0;
    BenchmarkSummaryStats FrameIntervalMs{};
    BenchmarkSummaryStats Fps{};
    double FpsFromMeanFrameIntervalMs = 0.0;
    bool FpsFromMeanFrameIntervalValid = false;
    BenchmarkSummaryStats CpuSubmitMs{};
    BenchmarkSummaryStats GpuTotalMs{};
    std::array<BenchmarkPassSummary, kRenderPassCount> PassGpu{};
    std::uint64_t CatalogStarCount = 0;
    std::uint64_t VisibleStarCount = 0;
    bool CountsValid = false;
    std::uint32_t TargetWidth = 0;
    std::uint32_t TargetHeight = 0;

    std::vector<double> FrameIntervalSamplesMs;
    std::vector<double> FpsSamples;
    std::vector<double> CpuSubmitSamplesMs;
    std::vector<double> GpuTotalSamplesMs;
    std::array<std::vector<double>, kRenderPassCount> PassGpuSamplesMs;
};

struct BenchmarkReport
{
    std::uint32_t SchemaVersion = 1;
    std::string Kind = "thestars-benchmark-report";
    bool Complete = false;
    bool ReferenceGrade = false;
    std::string Mode = "full";
    std::string DriverRequest = "hardware";
    double ScenarioBudgetMs = 30000.0;
    BenchmarkEnvironment Environment;
    BenchmarkMeasurementSemantics Measurement;
    std::size_t ExpectedScenarioCount = 0;
    std::size_t CompletedScenarioCount = 0;
    std::vector<BenchmarkScenarioResult> Scenarios;
    std::vector<Error> Errors;
    std::vector<std::string> FailedScenarioIds;
};

// Application-only benchmark orchestrator. Depends only on Core values, IClock,
// IRenderStatisticsSource, and function-pointer callbacks (no D3D11/Windows/ImGui/JSON/IO).
// Measurement sample vectors are reserved before each scenario loop so push_back during
// measured iterations performs zero heap allocations. Summary sorting runs after the loop.
class BenchmarkRunner final
{
public:
    BenchmarkRunner(IClock& clock, IRenderStatisticsSource& statisticsSource) noexcept;

    Result<BenchmarkReport> Run(
        const std::vector<BenchmarkScenario>& scenarios,
        const BenchmarkRunOptions& options,
        const BenchmarkCallbacks& callbacks,
        const BenchmarkRunMetadata& metadata) const;

private:
    IClock* Clock_;
    IRenderStatisticsSource* Stats_;
};
} // namespace TheStars
