#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace TheStars
{
// RenderPass::Upscale is retained at value 4 for source compatibility; in folded SoftHdr it is inactive
// (PassGpuTimeValid[4] == false and PassGpuTimeMs[4] == 0.0) because bloom is sampled directly in SoftComposite.
enum class RenderPass : std::size_t
{
    StarSplat = 0,
    BloomPrefilter = 1,
    HorizontalBlur = 2,
    VerticalBlur = 3,
    Upscale = 4,
    Composite = 5,
    Count = 6
};

inline constexpr std::size_t kRenderPassCount = static_cast<std::size_t>(RenderPass::Count);

struct RenderStatistics
{
    std::uint64_t FrameSequence = 0;
    double FrameTimeMs = 0.0;
    bool FrameTimeValid = false;
    double CpuGenerationTimeMs = 0.0;
    bool CpuGenerationTimeValid = false;
    double GpuTotalTimeMs = 0.0;
    bool GpuTotalTimeValid = false;
    std::uint64_t GpuTimingsFrameSequence = 0;
    std::array<double, kRenderPassCount> PassGpuTimeMs{};
    std::array<bool, kRenderPassCount> PassGpuTimeValid{};
    std::uint64_t CatalogStarCount = 0;
    std::uint64_t VisibleStarCount = 0;
    bool CountsValid = false;
    // True when VisibleStarCount was computed for the current camera/settings/target on this frame
    // (or cached count still matches them). False when an interval policy reuses an older count for a
    // changed camera, before first count, or after ResetStatistics(). CountsValid/CatalogStarCount unaffected.
    bool VisibleCountValid = false;
    std::uint32_t TargetWidth = 0;
    std::uint32_t TargetHeight = 0;
    double FramesPerSecond = 0.0;

    bool HasGpuTimings() const noexcept
    {
        return GpuTotalTimeValid;
    }

    bool operator==(const RenderStatistics&) const = default;
};
}
