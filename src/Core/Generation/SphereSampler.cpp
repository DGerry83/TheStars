#include "SphereSampler.h"

#include <cmath>

namespace TheStars
{
namespace
{
constexpr float kUnitTolerance = 1e-4F;
}

std::optional<Vector3> SphereSampler::TryMarsaglia(float u, float v) noexcept
{
    if (!std::isfinite(u) || !std::isfinite(v))
    {
        return std::nullopt;
    }
    if (u < 0.0F || u > 1.0F || v < 0.0F || v > 1.0F)
    {
        return std::nullopt;
    }

    const float x = -1.0F + u * 2.0F;
    const float y = -1.0F + v * 2.0F;
    const float s = x * x + y * y;
    if (s == 0.0F || s >= 1.0F)
    {
        return std::nullopt;
    }

    const float root = std::sqrt(1.0F - s);
    const Vector3 direction{2.0F * x * root, 2.0F * y * root, 1.0F - 2.0F * s};
    if (!direction.IsFinite() || std::fabs(direction.LengthSquared() - 1.0F) > kUnitTolerance)
    {
        return std::nullopt;
    }
    return direction;
}

Vector3 SphereSampler::Sample(PcgStream& stream)
{
    while (true)
    {
        const float u = stream.NextFloat();
        const float v = stream.NextFloat();
        const std::optional<Vector3> direction = TryMarsaglia(u, v);
        if (direction.has_value())
        {
            return *direction;
        }
    }
}
}
