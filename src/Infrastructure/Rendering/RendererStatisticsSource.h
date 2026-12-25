#pragma once

#include "Application/Performance/IRenderStatisticsSource.h"

namespace TheStars
{
class D3D11Renderer;

// Documented adapter mapping CPU generation latency (presenter submission-to-owner-drain
// latency in ms) into a RenderStatistics snapshot without mutating other fields.
// If cpuGenerationTimeValid is false, or cpuGenerationTimeMs is non-finite or negative,
// CpuGenerationTimeValid is set false and CpuGenerationTimeMs to 0.0.
RenderStatistics MapCpuGenerationIntoStatistics(
    RenderStatistics statistics,
    double cpuGenerationTimeMs,
    bool cpuGenerationTimeValid) noexcept;

// Infrastructure adapter exposing a D3D11Renderer through IRenderStatisticsSource.
// Snapshot() forwards D3D11Renderer::GetStatistics() unchanged (renderer CPU-generation
// fields remain invalid). SnapshotWithCpuGeneration() applies MapCpuGenerationIntoStatistics
// for consumers (generator Performance UI, C38 benchmark runner) that supply presenter latency.
class RendererStatisticsSource final : public IRenderStatisticsSource
{
public:
    explicit RendererStatisticsSource(D3D11Renderer& renderer) noexcept;

    RenderStatistics Snapshot() const noexcept override;
    RenderStatistics SnapshotWithCpuGeneration(
        double cpuGenerationTimeMs,
        bool cpuGenerationTimeValid) const noexcept;

private:
    D3D11Renderer* Renderer_;
};
} // namespace TheStars
