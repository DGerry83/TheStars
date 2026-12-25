#pragma once

#include "TheStars/Core/RenderStatistics.h"

namespace TheStars
{
// Framework-neutral profiling snapshot source. Depends only on Core RenderStatistics
// (no D3D11, Windows, or ImGui headers). Snapshot values carry explicit validity flags;
// callers must not treat values behind a false validity flag as measured timings.
class IRenderStatisticsSource
{
public:
    virtual ~IRenderStatisticsSource() = default;

    virtual RenderStatistics Snapshot() const noexcept = 0;
};
} // namespace TheStars
