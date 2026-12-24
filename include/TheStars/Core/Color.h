#pragma once

#include <cmath>

namespace TheStars
{
struct Color3
{
    // Linear RGB components (unitless linear-light values, unclamped for HDR).
    float R = 0.0F;
    float G = 0.0F;
    float B = 0.0F;

    Color3() = default;
    constexpr Color3(float r, float g, float b) noexcept : R(r), G(g), B(b) {}

    bool IsFinite() const noexcept
    {
        return std::isfinite(R) && std::isfinite(G) && std::isfinite(B);
    }

    bool operator==(const Color3&) const = default;
};
}
