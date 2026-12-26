#include "benchmark_io.h"

#include "TheStars/Core/Error.h"

#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <system_error>
#include <utility>

namespace TheStars::BenchmarkIo
{
namespace
{
constexpr std::array<const char*, kRenderPassCount> kPassNames = {
    "StarSplat", "BloomPrefilter", "HorizontalBlur", "VerticalBlur", "Upscale", "Composite"};

const char* BloomName(BloomMode b) noexcept { return b == BloomMode::Classic ? "Classic" : "SoftHdr"; }
const char* SizeModeName(StarSizeMode m) noexcept { return m == StarSizeMode::Legacy ? "Legacy" : "Angular"; }
const char* ToneName(ToneMapping t) noexcept { return t == ToneMapping::Off ? "Off" : "ACES"; }
const char* OutputName(OutputTransform o) noexcept { return o == OutputTransform::Linear ? "Linear" : "Srgb"; }

const char* BoolWord(bool b) noexcept { return b ? "true" : "false"; }

void AppendEscapedJsonString(std::string& out, std::string_view text)
{
    constexpr char hexDigits[] = "0123456789abcdef";
    out.push_back('"');
    for (const char ch : text)
    {
        const unsigned char c = static_cast<unsigned char>(ch);
        switch (c)
        {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20U)
            {
                out += "\\u00";
                out.push_back(hexDigits[(c >> 4u) & 0x0Fu]);
                out.push_back(hexDigits[c & 0x0Fu]);
            }
            else
            {
                out.push_back(ch);
            }
            break;
        }
    }
    out.push_back('"');
}

void AppendKey(std::string& out, std::string_view key, bool first)
{
    if (!first)
    {
        out.push_back(',');
    }
    AppendEscapedJsonString(out, key);
    out.push_back(':');
}

void AppendJsonDouble(std::string& out, double value)
{
    if (!std::isfinite(value))
    {
        out += "null";
        return;
    }
    std::array<char, 64> buffer{};
    const auto res = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    out.append(buffer.data(), res.ptr);
}

void AppendJsonOptionalDouble(std::string& out, bool valid, double value)
{
    if (!valid)
    {
        out += "null";
        return;
    }
    AppendJsonDouble(out, value);
}

template <typename T>
void AppendJsonInt(std::string& out, T value)
{
    std::array<char, 32> buffer{};
    const auto res = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    out.append(buffer.data(), res.ptr);
}

void AppendSummaryJson(std::string& out, const BenchmarkSummaryStats& stats)
{
    out.push_back('{');
    AppendKey(out, "count", true);
    AppendJsonInt(out, stats.Count);
    AppendKey(out, "valid", false);
    out += BoolWord(stats.Valid);
    AppendKey(out, "min", false);
    AppendJsonOptionalDouble(out, stats.Valid, stats.Min);
    AppendKey(out, "mean", false);
    AppendJsonOptionalDouble(out, stats.Valid, stats.Mean);
    AppendKey(out, "median", false);
    AppendJsonOptionalDouble(out, stats.Valid, stats.Median);
    AppendKey(out, "max", false);
    AppendJsonOptionalDouble(out, stats.Valid, stats.Max);
    out.push_back('}');
}

void AppendDoubleArray(std::string& out, const std::vector<double>& values)
{
    out.push_back('[');
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        if (i != 0) out.push_back(',');
        AppendJsonDouble(out, values[i]);
    }
    out.push_back(']');
}

void AppendStringArray(std::string& out, const std::vector<std::string>& values)
{
    out.push_back('[');
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        if (i != 0) out.push_back(',');
        AppendEscapedJsonString(out, values[i]);
    }
    out.push_back(']');
}

void AppendEnvironmentJson(std::string& out, const BenchmarkEnvironment& env)
{
    out.push_back('{');
    AppendKey(out, "executableName", true);
    AppendEscapedJsonString(out, env.ExecutableName);
    AppendKey(out, "executableVersion", false);
    AppendEscapedJsonString(out, env.ExecutableVersion);
    AppendKey(out, "buildConfiguration", false);
    AppendEscapedJsonString(out, env.BuildConfiguration);
    AppendKey(out, "isDebugBuild", false);
    out += BoolWord(env.IsDebugBuild);
    AppendKey(out, "compilerDescription", false);
    AppendEscapedJsonString(out, env.CompilerDescription);
    AppendKey(out, "generatedUtcIso", false);
    AppendEscapedJsonString(out, env.GeneratedUtcIso);
    AppendKey(out, "osDescription", false);
    AppendEscapedJsonString(out, env.OsDescription);
    AppendKey(out, "cpuName", false);
    AppendEscapedJsonString(out, env.CpuName);
    AppendKey(out, "cpuLogicalCores", false);
    AppendJsonInt(out, env.CpuLogicalCores);
    AppendKey(out, "gpuName", false);
    AppendEscapedJsonString(out, env.GpuName);
    AppendKey(out, "gpuVendorId", false);
    AppendJsonInt(out, env.GpuVendorId);
    AppendKey(out, "gpuDeviceId", false);
    AppendJsonInt(out, env.GpuDeviceId);
    AppendKey(out, "gpuSubSysId", false);
    AppendJsonInt(out, env.GpuSubSysId);
    AppendKey(out, "gpuDedicatedVideoMemoryBytes", false);
    AppendJsonInt(out, env.GpuDedicatedVideoMemoryBytes);
    AppendKey(out, "gpuAdapterLuid", false);
    AppendEscapedJsonString(out, env.GpuAdapterLuid);
    AppendKey(out, "gpuDriverVersion", false);
    AppendEscapedJsonString(out, env.GpuDriverVersion);
    AppendKey(out, "gpuDriverDate", false);
    AppendEscapedJsonString(out, env.GpuDriverDate);
    AppendKey(out, "driverType", false);
    AppendEscapedJsonString(out, env.DriverType);
    AppendKey(out, "isHardware", false);
    out += BoolWord(env.IsHardware);
    out.push_back('}');
}

void AppendMeasurementJson(std::string& out, const BenchmarkMeasurementSemantics& m)
{
    out.push_back('{');
    AppendKey(out, "syncStrategy", true);
    AppendEscapedJsonString(out, m.SyncStrategy);
    AppendKey(out, "eventRingSize", false);
    AppendJsonInt(out, m.EventRingSize);
    AppendKey(out, "maxFramesInFlight", false);
    AppendJsonInt(out, m.MaxFramesInFlight);
    AppendKey(out, "maxEventWaitMs", false);
    AppendJsonDouble(out, m.MaxEventWaitMs);
    AppendKey(out, "vsync", false);
    out += BoolWord(m.Vsync);
    AppendKey(out, "renderTargetFormat", false);
    AppendEscapedJsonString(out, m.RenderTargetFormat);
    AppendKey(out, "dedupRule", false);
    AppendEscapedJsonString(out, m.DedupRule);
    AppendKey(out, "frameIntervalDefinition", false);
    AppendEscapedJsonString(out, m.FrameIntervalDefinition);
    AppendKey(out, "cpuSubmitDefinition", false);
    AppendEscapedJsonString(out, m.CpuSubmitDefinition);
    AppendKey(out, "fpsDefinition", false);
    AppendEscapedJsonString(out, m.FpsDefinition);
    AppendKey(out, "passSampleDefinition", false);
    AppendEscapedJsonString(out, m.PassSampleDefinition);
    AppendKey(out, "cpuGenerationDefinition", false);
    AppendEscapedJsonString(out, m.CpuGenerationDefinition);
    AppendKey(out, "medianDefinition", false);
    AppendEscapedJsonString(out, m.MedianDefinition);
    out.push_back('}');
}

void AppendVector3Array(std::string& out, const Vector3& v)
{
    out.push_back('[');
    AppendJsonDouble(out, static_cast<double>(v.X));
    out.push_back(',');
    AppendJsonDouble(out, static_cast<double>(v.Y));
    out.push_back(',');
    AppendJsonDouble(out, static_cast<double>(v.Z));
    out.push_back(']');
}

void AppendScenarioJson(std::string& out, const BenchmarkScenarioResult& r)
{
    const BenchmarkScenario& s = r.Scenario;
    out.push_back('{');
    AppendKey(out, "id", true);
    AppendEscapedJsonString(out, s.Id);
    AppendKey(out, "label", false);
    AppendEscapedJsonString(out, s.Label);
    AppendKey(out, "catalogKey", false);
    AppendEscapedJsonString(out, s.CatalogKey);
    AppendKey(out, "catalogDisplayName", false);
    AppendEscapedJsonString(out, s.CatalogDisplayName);
    AppendKey(out, "catalogSourcePath", false);
    if (s.CatalogSourcePath.empty()) out += "null";
    else AppendEscapedJsonString(out, s.CatalogSourcePath);
    AppendKey(out, "catalogFileSizeBytes", false);
    AppendJsonInt(out, s.CatalogFileSizeBytes);
    AppendKey(out, "catalogStarCount", false);
    AppendJsonInt(out, s.CatalogStarCount);
    AppendKey(out, "width", false);
    AppendJsonInt(out, s.Width);
    AppendKey(out, "height", false);
    AppendJsonInt(out, s.Height);
    AppendKey(out, "bloomMode", false);
    AppendEscapedJsonString(out, BloomName(s.Bloom));
    AppendKey(out, "starSizeMode", false);
    AppendEscapedJsonString(out, SizeModeName(s.SizeMode));
    AppendKey(out, "warmupFrames", false);
    AppendJsonInt(out, s.WarmupFrames);
    AppendKey(out, "measuredFrames", false);
    AppendJsonInt(out, s.MeasuredFrames);
    AppendKey(out, "targetGpuSamples", false);
    AppendJsonInt(out, s.TargetGpuSamples);

    AppendKey(out, "renderSettings", false);
    out.push_back('{');
    AppendKey(out, "exposure", true);
    AppendJsonDouble(out, s.Settings.Exposure);
    AppendKey(out, "sizeMode", false);
    AppendEscapedJsonString(out, SizeModeName(s.Settings.SizeMode));
    AppendKey(out, "angularSigma", false);
    AppendJsonDouble(out, s.Settings.AngularSigma);
    AppendKey(out, "legacyPixelSigma", false);
    AppendJsonDouble(out, s.Settings.LegacyPixelSigma);
    AppendKey(out, "bloomThreshold", false);
    AppendJsonDouble(out, s.Settings.BloomThreshold);
    AppendKey(out, "bloomIntensity", false);
    AppendJsonDouble(out, s.Settings.BloomIntensity);
    AppendKey(out, "bloomMode", false);
    AppendEscapedJsonString(out, BloomName(s.Settings.Bloom));
    AppendKey(out, "tonemapping", false);
    AppendEscapedJsonString(out, ToneName(s.Settings.Tonemapping));
    AppendKey(out, "output", false);
    AppendEscapedJsonString(out, OutputName(s.Settings.Output));
    AppendKey(out, "extinctionPreview", false);
    AppendJsonDouble(out, s.Settings.ExtinctionPreview);
    AppendKey(out, "dimmingPreview", false);
    AppendJsonDouble(out, s.Settings.DimmingPreview);
    out.push_back('}');

    AppendKey(out, "camera", false);
    out.push_back('{');
    AppendKey(out, "right", true);
    AppendVector3Array(out, s.Camera.Right);
    AppendKey(out, "up", false);
    AppendVector3Array(out, s.Camera.Up);
    AppendKey(out, "forward", false);
    AppendVector3Array(out, s.Camera.Forward);
    AppendKey(out, "verticalFovRadians", false);
    AppendJsonDouble(out, static_cast<double>(s.Camera.VerticalFovRadians));
    AppendKey(out, "verticalFovDegrees", false);
    AppendJsonDouble(out, static_cast<double>(s.Camera.VerticalFovRadians) * 57.2957795130823208768);
    out.push_back('}');

    AppendKey(out, "recipe", false);
    if (!s.HasRecipe)
    {
        out += "null";
    }
    else
    {
        out.push_back('{');
        AppendKey(out, "schemaVersion", true);
        AppendJsonInt(out, s.Recipe.SchemaVersion);
        AppendKey(out, "algorithmVersion", false);
        AppendJsonInt(out, s.Recipe.AlgorithmVersion);
        AppendKey(out, "settings", false);
        out.push_back('{');
        bool first = true;
        for (const auto& kv : s.RecipeSettings)
        {
            AppendKey(out, kv.first, first);
            first = false;
            if (std::isfinite(kv.second) && std::floor(kv.second) == kv.second
                && std::fabs(kv.second) < 9007199254740992.0)
            {
                AppendJsonInt(out, static_cast<std::int64_t>(kv.second));
            }
            else
            {
                AppendJsonDouble(out, kv.second);
            }
        }
        out.push_back('}');
        out.push_back('}');
    }

    AppendKey(out, "cpuGenerationTimeMs", false);
    AppendJsonOptionalDouble(out, s.CpuGenerationTimeValid, s.CpuGenerationTimeMs);
    AppendKey(out, "cpuGenerationTimeValid", false);
    out += BoolWord(s.CpuGenerationTimeValid);
    AppendKey(out, "catalogLoadTimeMs", false);
    AppendJsonOptionalDouble(out, s.CatalogLoadTimeValid, s.CatalogLoadTimeMs);
    AppendKey(out, "catalogLoadTimeValid", false);
    out += BoolWord(s.CatalogLoadTimeValid);

    AppendKey(out, "complete", false);
    out += BoolWord(r.Complete);
    AppendKey(out, "stopReason", false);
    AppendEscapedJsonString(out, r.StopReason);
    AppendKey(out, "errorMessage", false);
    if (r.ErrorMessage.empty()) out += "null";
    else AppendEscapedJsonString(out, r.ErrorMessage);
    AppendKey(out, "warmupCompleted", false);
    AppendJsonInt(out, r.WarmupCompleted);
    AppendKey(out, "measuredIterations", false);
    AppendJsonInt(out, r.MeasuredIterations);
    AppendKey(out, "totalLoopIterations", false);
    AppendJsonInt(out, r.TotalLoopIterations);
    AppendKey(out, "invalidFrameIntervalCount", false);
    AppendJsonInt(out, r.InvalidFrameIntervalCount);
    AppendKey(out, "uniqueGpuSourceIdsEvaluated", false);
    AppendJsonInt(out, r.UniqueGpuSourceIdsEvaluated);
    AppendKey(out, "rejectedGpuSampleCount", false);
    AppendJsonInt(out, r.RejectedGpuSampleCount);
    AppendKey(out, "duplicateGpuSnapshotCount", false);
    AppendJsonInt(out, r.DuplicateGpuSnapshotCount);

    AppendKey(out, "counts", false);
    out.push_back('{');
    AppendKey(out, "catalogStarCount", true);
    AppendJsonInt(out, r.CatalogStarCount);
    AppendKey(out, "visibleStarCount", false);
    AppendJsonInt(out, r.VisibleStarCount);
    AppendKey(out, "countsValid", false);
    out += BoolWord(r.CountsValid);
    AppendKey(out, "targetWidth", false);
    AppendJsonInt(out, r.TargetWidth);
    AppendKey(out, "targetHeight", false);
    AppendJsonInt(out, r.TargetHeight);
    out.push_back('}');

    AppendKey(out, "frameIntervalMs", false);
    AppendSummaryJson(out, r.FrameIntervalMs);
    AppendKey(out, "fps", false);
    AppendSummaryJson(out, r.Fps);
    AppendKey(out, "fpsFromMeanFrameIntervalMs", false);
    AppendJsonOptionalDouble(out, r.FpsFromMeanFrameIntervalValid, r.FpsFromMeanFrameIntervalMs);
    AppendKey(out, "cpuSubmitMs", false);
    AppendSummaryJson(out, r.CpuSubmitMs);
    AppendKey(out, "gpuTotalMs", false);
    AppendSummaryJson(out, r.GpuTotalMs);

    AppendKey(out, "passGpu", false);
    out.push_back('[');
    for (std::size_t p = 0; p < kRenderPassCount; ++p)
    {
        if (p != 0) out.push_back(',');
        out.push_back('{');
        AppendKey(out, "index", true);
        AppendJsonInt(out, static_cast<std::uint64_t>(p));
        AppendKey(out, "name", false);
        AppendEscapedJsonString(out, kPassNames[p]);
        AppendKey(out, "expectedActive", false);
        out += BoolWord(r.PassGpu[p].ExpectedActive);
        AppendKey(out, "valid", false);
        out += BoolWord(r.PassGpu[p].Valid);
        AppendKey(out, "sampleCount", false);
        AppendJsonInt(out, r.PassGpu[p].Stats.Count);
        AppendKey(out, "stats", false);
        AppendSummaryJson(out, r.PassGpu[p].Stats);
        out.push_back('}');
    }
    out.push_back(']');

    AppendKey(out, "samples", false);
    out.push_back('{');
    AppendKey(out, "frameIntervalsMs", true);
    AppendDoubleArray(out, r.FrameIntervalSamplesMs);
    AppendKey(out, "fps", false);
    AppendDoubleArray(out, r.FpsSamples);
    AppendKey(out, "cpuSubmitMs", false);
    AppendDoubleArray(out, r.CpuSubmitSamplesMs);
    AppendKey(out, "gpuTotalMs", false);
    AppendDoubleArray(out, r.GpuTotalSamplesMs);
    AppendKey(out, "passGpuMs", false);
    out.push_back('[');
    for (std::size_t p = 0; p < kRenderPassCount; ++p)
    {
        if (p != 0) out.push_back(',');
        AppendDoubleArray(out, r.PassGpuSamplesMs[p]);
    }
    out.push_back(']');
    out.push_back('}');
    out.push_back('}');
}

void AppendCsvEscaped(std::string& out, std::string_view text)
{
    const bool needsQuote = text.find_first_of(",\"\r\n") != std::string_view::npos;
    if (!needsQuote)
    {
        out.append(text.data(), text.size());
        return;
    }
    out.push_back('"');
    for (const char c : text)
    {
        if (c == '"') out.push_back('"');
        out.push_back(c);
    }
    out.push_back('"');
}

void CsvNextField(std::string& out, bool& first, const std::string& value)
{
    if (!first) out.push_back(',');
    first = false;
    AppendCsvEscaped(out, value);
}

template <typename T>
void CsvNextInt(std::string& out, bool& first, T value)
{
    std::array<char, 32> buffer{};
    const auto res = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    CsvNextField(out, first, std::string(buffer.data(), res.ptr));
}

void CsvNextOptionalDouble(std::string& out, bool& first, bool valid, double value)
{
    if (!valid)
    {
        CsvNextField(out, first, "");
        return;
    }
    std::array<char, 64> buffer{};
    const auto res = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    CsvNextField(out, first, std::string(buffer.data(), res.ptr));
}

void AppendSummaryCsvFields(std::string& out, bool& first, const BenchmarkSummaryStats& s)
{
    CsvNextInt(out, first, s.Count);
    CsvNextOptionalDouble(out, first, s.Valid, s.Min);
    CsvNextOptionalDouble(out, first, s.Valid, s.Mean);
    CsvNextOptionalDouble(out, first, s.Valid, s.Median);
    CsvNextOptionalDouble(out, first, s.Valid, s.Max);
}

std::string MarkdownEscapeCell(std::string_view text)
{
    std::string out;
    out.reserve(text.size());
    for (const char c : text)
    {
        if (c == '|') out += "\\|";
        else if (c == '\r' || c == '\n') out.push_back(' ');
        else out.push_back(c);
    }
    return out;
}

std::string FormatOptional(double value, bool valid, int precisionDigits)
{
    if (!valid || !std::isfinite(value)) return "n/a";
    std::array<char, 64> buf{};
    const auto fmt = std::to_chars(buf.data(), buf.data() + buf.size(), value, std::chars_format::fixed, precisionDigits);
    return std::string(buf.data(), fmt.ptr);
}

std::string FormatHex(std::uint32_t value)
{
    std::array<char, 16> buf{};
    const auto res = std::to_chars(buf.data(), buf.data() + buf.size(), value, 16);
    std::string out = "0x";
    out.append(buf.data(), res.ptr);
    return out;
}
} // namespace

std::string BuildReportJson(const BenchmarkReport& report)
{
    std::string out;
    out.reserve(1024 * (16 + report.Scenarios.size()));
    out.push_back('{');
    AppendKey(out, "schemaVersion", true);
    AppendJsonInt(out, report.SchemaVersion);
    AppendKey(out, "kind", false);
    AppendEscapedJsonString(out, report.Kind);
    AppendKey(out, "complete", false);
    out += BoolWord(report.Complete);
    AppendKey(out, "referenceGrade", false);
    out += BoolWord(report.ReferenceGrade);
    AppendKey(out, "mode", false);
    AppendEscapedJsonString(out, report.Mode);
    AppendKey(out, "driverRequest", false);
    AppendEscapedJsonString(out, report.DriverRequest);
    AppendKey(out, "scenarioBudgetMs", false);
    AppendJsonDouble(out, report.ScenarioBudgetMs);
    AppendKey(out, "expectedScenarioCount", false);
    AppendJsonInt(out, static_cast<std::uint64_t>(report.ExpectedScenarioCount));
    AppendKey(out, "completedScenarioCount", false);
    AppendJsonInt(out, static_cast<std::uint64_t>(report.CompletedScenarioCount));

    AppendKey(out, "environment", false);
    AppendEnvironmentJson(out, report.Environment);
    AppendKey(out, "measurement", false);
    AppendMeasurementJson(out, report.Measurement);

    AppendKey(out, "failedScenarioIds", false);
    AppendStringArray(out, report.FailedScenarioIds);

    AppendKey(out, "errors", false);
    out.push_back('[');
    for (std::size_t i = 0; i < report.Errors.size(); ++i)
    {
        if (i != 0) out.push_back(',');
        const Error& e = report.Errors[i];
        out.push_back('{');
        AppendKey(out, "code", true);
        AppendJsonInt(out, static_cast<std::uint32_t>(e.Code));
        AppendKey(out, "message", false);
        AppendEscapedJsonString(out, e.Message);
        AppendKey(out, "field", false);
        if (e.Field.has_value()) AppendEscapedJsonString(out, *e.Field);
        else out += "null";
        AppendKey(out, "platformCode", false);
        if (e.PlatformCode.has_value()) AppendJsonInt(out, *e.PlatformCode);
        else out += "null";
        out.push_back('}');
    }
    out.push_back(']');

    AppendKey(out, "scenarios", false);
    out.push_back('[');
    for (std::size_t i = 0; i < report.Scenarios.size(); ++i)
    {
        if (i != 0) out.push_back(',');
        AppendScenarioJson(out, report.Scenarios[i]);
    }
    out.push_back(']');
    out.push_back('}');
    return out;
}

std::string BuildSummaryCsv(const BenchmarkReport& report)
{
    std::string out;
    out.reserve(1024 + report.Scenarios.size() * 512);
    out += "scenario_id,label,catalog_key,width,height,bloom_mode,star_size_mode,complete,warmup_frames,measured_frames,measured_iterations,total_loop_iterations,target_gpu_samples,catalog_star_count,visible_star_count,cpu_generation_ms,cpu_generation_valid,catalog_load_ms,catalog_load_valid,frame_interval_count,frame_interval_min_ms,frame_interval_mean_ms,frame_interval_median_ms,frame_interval_max_ms,fps_mean,fps_from_mean_frame_ms,cpu_submit_count,cpu_submit_min_ms,cpu_submit_mean_ms,cpu_submit_median_ms,cpu_submit_max_ms,gpu_total_count,gpu_total_min_ms,gpu_total_mean_ms,gpu_total_median_ms,gpu_total_max_ms,rejected_gpu_samples,duplicate_gpu_snapshots";
    for (std::size_t p = 0; p < kRenderPassCount; ++p)
    {
        out += ",pass" + std::to_string(p) + "_count,pass" + std::to_string(p) + "_mean_ms";
    }
    out.push_back('\n');

    for (const auto& r : report.Scenarios)
    {
        const auto& s = r.Scenario;
        bool first = true;
        CsvNextField(out, first, s.Id);
        CsvNextField(out, first, s.Label);
        CsvNextField(out, first, s.CatalogKey);
        CsvNextInt(out, first, s.Width);
        CsvNextInt(out, first, s.Height);
        CsvNextField(out, first, BloomName(s.Bloom));
        CsvNextField(out, first, SizeModeName(s.SizeMode));
        CsvNextField(out, first, BoolWord(r.Complete));
        CsvNextInt(out, first, s.WarmupFrames);
        CsvNextInt(out, first, s.MeasuredFrames);
        CsvNextInt(out, first, r.MeasuredIterations);
        CsvNextInt(out, first, r.TotalLoopIterations);
        CsvNextInt(out, first, s.TargetGpuSamples);
        CsvNextInt(out, first, r.CatalogStarCount);
        CsvNextInt(out, first, r.VisibleStarCount);
        CsvNextOptionalDouble(out, first, s.CpuGenerationTimeValid, s.CpuGenerationTimeMs);
        CsvNextField(out, first, BoolWord(s.CpuGenerationTimeValid));
        CsvNextOptionalDouble(out, first, s.CatalogLoadTimeValid, s.CatalogLoadTimeMs);
        CsvNextField(out, first, BoolWord(s.CatalogLoadTimeValid));
        AppendSummaryCsvFields(out, first, r.FrameIntervalMs);
        CsvNextOptionalDouble(out, first, r.Fps.Valid, r.Fps.Mean);
        CsvNextOptionalDouble(out, first, r.FpsFromMeanFrameIntervalValid, r.FpsFromMeanFrameIntervalMs);
        AppendSummaryCsvFields(out, first, r.CpuSubmitMs);
        AppendSummaryCsvFields(out, first, r.GpuTotalMs);
        CsvNextInt(out, first, r.RejectedGpuSampleCount);
        CsvNextInt(out, first, r.DuplicateGpuSnapshotCount);
        for (std::size_t p = 0; p < kRenderPassCount; ++p)
        {
            CsvNextInt(out, first, r.PassGpu[p].Stats.Count);
            CsvNextOptionalDouble(out, first, r.PassGpu[p].Stats.Valid, r.PassGpu[p].Stats.Mean);
        }
        out.push_back('\n');
    }
    return out;
}

std::string BuildReportMarkdown(const BenchmarkReport& report)
{
    std::string out;
    out.reserve(2048 + report.Scenarios.size() * 900);
    out += "# TheStars Benchmark Report\n\n";
    out += "- Generated UTC: `" + report.Environment.GeneratedUtcIso + "`\n";
    out += std::string("- Mode: `") + report.Mode + "`\n";
    out += std::string("- Driver request: `") + report.DriverRequest + "`\n";
    out += std::string("- Complete: `") + BoolWord(report.Complete) + "`\n";
    out += std::string("- Reference grade: `") + BoolWord(report.ReferenceGrade) + "`\n";
    if (!report.ReferenceGrade)
    {
        out += "\n> **Non-reference report**: not a complete Release full-matrix hardware run (Debug, smoke, WARP, or custom). Do not cite as full reference hardware benchmark results.\n";
    }
    out += "\n## Environment\n\n| Field | Value |\n|---|---|\n";
    const auto addRow = [&](const char* key, const std::string& val)
    {
        out += "| " + std::string(key) + " | " + MarkdownEscapeCell(val) + " |\n";
    };
    addRow("Executable", report.Environment.ExecutableName + " " + report.Environment.ExecutableVersion);
    addRow("Build configuration", report.Environment.BuildConfiguration);
    addRow("Compiler", report.Environment.CompilerDescription);
    addRow("OS", report.Environment.OsDescription);
    addRow("CPU", report.Environment.CpuName + " (" + std::to_string(report.Environment.CpuLogicalCores) + " logical cores)");
    addRow("GPU", report.Environment.GpuName);
    addRow("Driver type", report.Environment.DriverType);
    addRow("Vendor ID / Device ID / SubSys ID", FormatHex(report.Environment.GpuVendorId) + " / "
          + FormatHex(report.Environment.GpuDeviceId) + " / " + FormatHex(report.Environment.GpuSubSysId));
    addRow("GPU driver version", report.Environment.GpuDriverVersion);
    addRow("GPU driver date", report.Environment.GpuDriverDate);
    addRow("Dedicated VRAM bytes", std::to_string(report.Environment.GpuDedicatedVideoMemoryBytes));
    addRow("Render target format", report.Measurement.RenderTargetFormat);

    const auto& m = report.Measurement;
    out += "\n## Measurement and Synchronization Semantics\n\n";
    out += "- Sync strategy: `" + m.SyncStrategy + "` (event ring " + std::to_string(m.EventRingSize)
        + ", max frames in flight " + std::to_string(m.MaxFramesInFlight) + ", max event wait "
        + FormatOptional(m.MaxEventWaitMs, true, 1) + " ms, vsync=false).\n";
    out += "- GPU dedup: " + m.DedupRule + "\n";
    out += "- Observed frame interval: " + m.FrameIntervalDefinition + "\n";
    out += "- CPU render-submit time: " + m.CpuSubmitDefinition + "\n";
    out += "- FPS: " + m.FpsDefinition + "\n";
    out += "- Per-pass GPU samples: " + m.PassSampleDefinition + "\n";
    out += "- CPU generation time: " + m.CpuGenerationDefinition + "\n";
    out += "- Median: " + m.MedianDefinition + "\n";

    out += "\n## Scenario Summary\n\n";
    out += "| Scenario | Stars | Resolution | Bloom | Size | Complete | Frame mean (ms) | Frame median (ms) | FPS (from mean) | GPU total mean (ms) | CPU submit mean (ms) | CPU gen (ms) |\n";
    out += "|---|---:|---|---|---|---|---:|---:|---:|---:|---:|---:|\n";
    for (const auto& r : report.Scenarios)
    {
        const auto& s = r.Scenario;
        out += "| " + s.Id + " | " + std::to_string(s.CatalogStarCount) + " | " + std::to_string(s.Width)
            + "x" + std::to_string(s.Height) + " | " + BloomName(s.Bloom) + " | " + SizeModeName(s.SizeMode)
            + " | " + BoolWord(r.Complete)
            + " | " + FormatOptional(r.FrameIntervalMs.Mean, r.FrameIntervalMs.Valid, 4)
            + " | " + FormatOptional(r.FrameIntervalMs.Median, r.FrameIntervalMs.Valid, 4)
            + " | " + FormatOptional(r.FpsFromMeanFrameIntervalMs, r.FpsFromMeanFrameIntervalValid, 2)
            + " | " + FormatOptional(r.GpuTotalMs.Mean, r.GpuTotalMs.Valid, 4)
            + " | " + FormatOptional(r.CpuSubmitMs.Mean, r.CpuSubmitMs.Valid, 4)
            + " | " + FormatOptional(s.CpuGenerationTimeMs, s.CpuGenerationTimeValid, 3)
            + " |\n";
    }

    out += "\n## Per-Pass GPU Mean Timings (ms; n/a when inactive or invalid)\n\n";
    out += "| Scenario | StarSplat | Bloom Prefilter | Horizontal Blur | Vertical Blur | Upscale | Composite |\n";
    out += "|---|---:|---:|---:|---:|---:|---:|\n";
    for (const auto& r : report.Scenarios)
    {
        out += "| " + r.Scenario.Id;
        for (std::size_t p = 0; p < kRenderPassCount; ++p)
        {
            const bool validForDisplay = r.PassGpu[p].Valid && r.PassGpu[p].ExpectedActive;
            out += " | " + FormatOptional(r.PassGpu[p].Stats.Mean, validForDisplay, 4);
        }
        out += " |\n";
    }
    return out;
}

std::string BuildEnvironmentJson(const BenchmarkReport& report)
{
    std::string out;
    out.reserve(4096);
    out.push_back('{');
    AppendKey(out, "schemaVersion", true);
    AppendJsonInt(out, 1);
    AppendKey(out, "kind", false);
    AppendEscapedJsonString(out, "thestars-benchmark-environment");
    AppendKey(out, "complete", false);
    out += BoolWord(report.Complete);
    AppendKey(out, "referenceGrade", false);
    out += BoolWord(report.ReferenceGrade);
    AppendKey(out, "environment", false);
    AppendEnvironmentJson(out, report.Environment);
    AppendKey(out, "measurement", false);
    AppendMeasurementJson(out, report.Measurement);
    AppendKey(out, "config", false);
    out.push_back('{');
    AppendKey(out, "mode", true);
    AppendEscapedJsonString(out, report.Mode);
    AppendKey(out, "driverRequest", false);
    AppendEscapedJsonString(out, report.DriverRequest);
    AppendKey(out, "scenarioBudgetMs", false);
    AppendJsonDouble(out, report.ScenarioBudgetMs);
    AppendKey(out, "expectedScenarioCount", false);
    AppendJsonInt(out, static_cast<std::uint64_t>(report.ExpectedScenarioCount));
    AppendKey(out, "completedScenarioCount", false);
    AppendJsonInt(out, static_cast<std::uint64_t>(report.CompletedScenarioCount));
    AppendKey(out, "scenarioIds", false);
    std::vector<std::string> ids;
    ids.reserve(report.Scenarios.size());
    for (const auto& s : report.Scenarios) ids.push_back(s.Scenario.Id);
    AppendStringArray(out, ids);
    out.push_back('}');
    out.push_back('}');
    return out;
}

Result<None> WriteBenchmarkReports(
    const IFileSystem& fileSystem,
    const std::filesystem::path& outputDir,
    bool overwrite,
    const BenchmarkReport& report)
{
    if (outputDir.empty())
    {
        Error e(ErrorCode::InvalidInput, "Benchmark output directory must be non-empty");
        e.Field = "outputDir";
        return Result<None>::Failure(e);
    }

    const std::array<std::filesystem::path, 4> paths = {
        outputDir / kReportJsonFileName,
        outputDir / kSummaryCsvFileName,
        outputDir / kReportMarkdownFileName,
        outputDir / kEnvironmentJsonFileName};

    if (!overwrite)
    {
        for (const auto& p : paths)
        {
            const auto exists = fileSystem.Exists(p);
            if (exists.HasError())
            {
                return Result<None>::Failure(exists.Error());
            }
            if (exists.Value())
            {
                Error e(ErrorCode::FileWriteFailed,
                        "Report output file already exists (pass --overwrite to replace): " + p.string());
                e.Field = "outputDir";
                return Result<None>::Failure(e);
            }
        }
    }

    std::error_code ec;
    std::filesystem::create_directories(outputDir, ec);
    if (ec)
    {
        Error e(ErrorCode::IoError, "Failed to create benchmark output directory: " + outputDir.string() + " (" + ec.message() + ")");
        e.Field = "outputDir";
        return Result<None>::Failure(e);
    }

    const std::array<std::string, 4> payloads = {
        BuildReportJson(report),
        BuildSummaryCsv(report),
        BuildReportMarkdown(report),
        BuildEnvironmentJson(report)};

    for (std::size_t i = 0; i < paths.size(); ++i)
    {
        const auto bytes = std::as_bytes(std::span<const char>(payloads[i].data(), payloads[i].size()));
        const auto writeResult = fileSystem.WriteAtomic(paths[i], bytes, overwrite);
        if (writeResult.HasError())
        {
            return Result<None>::Failure(writeResult.Error());
        }
    }
    return Result<None>::Success();
}
} // namespace TheStars::BenchmarkIo
