#pragma once

#include "PcgStream.h"
#include "TheStars/Core/MathTypes.h"

#include <optional>

namespace TheStars
{
class SphereSampler
{
public:
    // Pure Marsaglia trial on uniform inputs in closed [0, 1]; rejects non-finite/out-of-domain and s == 0 or s >= 1.
    static std::optional<Vector3> TryMarsaglia(float u, float v) noexcept;
    static Vector3 Sample(PcgStream& stream);
};
}
