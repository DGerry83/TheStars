#pragma once

#include "TheStars/Core/GenerationSettings.h"
#include "TheStars/Core/MathTypes.h"

#include <cstdint>

namespace TheStars
{
inline constexpr Vector3 kDefaultGalacticPlaneNormal{0.0F, 1.0F, 0.0F};
inline constexpr Vector3 kDefaultBulgeCenterDirection{1.0F, 0.0F, 0.0F};

class GalacticDensityField
{
public:
    // Deterministic guards: non-finite settings/direction or degenerate/non-finite planeNormal and finite
    // DiscFlatness <= 0.001 return 1.0F; degenerate bulge inputs omit bulge only; final non-finite/negative sum is 0.0F.
    // Density noise uses fixed seed 0 (independent of settings.Seed).
    static float Evaluate(
        const Vector3& direction,
        const GenerationSettings& settings,
        const Vector3& planeNormal = kDefaultGalacticPlaneNormal,
        const Vector3& bulgeCenter = kDefaultBulgeCenterDirection) noexcept;

    // Trilinear smoothstep value noise in [0, 1] using C14 hashes; returns 0.5F for non-finite or out-of-range lattice coords.
    static float ValueNoise(const Vector3& point, std::uint32_t seed = 0U) noexcept;
    static float Fbm(
        const Vector3& point,
        int octaves,
        float lacunarity = 2.0F,
        float gain = 0.5F,
        std::uint32_t seed = 0U) noexcept;
};
}
