#include "Infrastructure/Rendering/RendererStatisticsSource.h"

#include "TheStars/D3D11/D3D11Renderer.h"

#include <cmath>

namespace TheStars
{
RenderStatistics MapCpuGenerationIntoStatistics(
    RenderStatistics statistics,
    double cpuGenerationTimeMs,
    bool cpuGenerationTimeValid) noexcept
{
    const bool valid = cpuGenerationTimeValid && std::isfinite(cpuGenerationTimeMs) && cpuGenerationTimeMs >= 0.0;
    statistics.CpuGenerationTimeValid = valid;
    statistics.CpuGenerationTimeMs = valid ? cpuGenerationTimeMs : 0.0;
    return statistics;
}

RendererStatisticsSource::RendererStatisticsSource(D3D11Renderer& renderer) noexcept : Renderer_(&renderer)
{
}

RenderStatistics RendererStatisticsSource::Snapshot() const noexcept
{
    return Renderer_->GetStatistics();
}

RenderStatistics RendererStatisticsSource::SnapshotWithCpuGeneration(
    double cpuGenerationTimeMs,
    bool cpuGenerationTimeValid) const noexcept
{
    return MapCpuGenerationIntoStatistics(Snapshot(), cpuGenerationTimeMs, cpuGenerationTimeValid);
}
} // namespace TheStars
