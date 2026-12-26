#pragma once

#include <cmath>

namespace TheStars
{
enum class StarSizeMode
{
    Angular = 0,
    Legacy = 1
};

enum class BloomMode
{
    Classic = 0,
    SoftHdr = 1
};

enum class ToneMapping
{
    Off = 0,
    ACES = 1
};

enum class OutputTransform
{
    Linear = 0,
    Srgb = 1
};

struct RenderSettings
{
    // Struct defaults below are the C++ baseline values (SizeMode Legacy, LegacyPixelSigma 0.5 px,
    // SoftHdr bloom, ACES tonemapping, sRGB output); SizeMode Legacy 0.5 px is also the generator's
    // fresh-session default after user-approved updates (supersedes older spec Section 9 Angular text).
    // Sigma values are Gaussian point-spread kernel widths, never a star's physical disk diameter.
    // Linear bloom values, EV exposure, arcminute angular sigma, pixel legacy sigma.
    // Catalog rotation and read-only state live in CatalogMetadata.
    float Exposure = 3.0F;
    StarSizeMode SizeMode = StarSizeMode::Legacy;
    float AngularSigma = 1.0F;
    float LegacyPixelSigma = 0.5F;
    float BloomThreshold = 0.08F;
    float BloomIntensity = 0.5F;
    BloomMode Bloom = BloomMode::SoftHdr;
    ToneMapping Tonemapping = ToneMapping::ACES;
    OutputTransform Output = OutputTransform::Srgb;
    float ExtinctionPreview = 0.0F;
    float DimmingPreview = 0.0F;

    bool IsFinite() const noexcept
    {
        return std::isfinite(Exposure) && std::isfinite(AngularSigma)
            && std::isfinite(LegacyPixelSigma) && std::isfinite(BloomThreshold)
            && std::isfinite(BloomIntensity) && std::isfinite(ExtinctionPreview)
            && std::isfinite(DimmingPreview);
    }

    bool operator==(const RenderSettings&) const = default;
};

// Bloom UI mappings: threshold display = linear * 100, intensity display = sqrt(2 * linear).
constexpr float BloomThresholdToUi(float linear) noexcept
{
    return linear * 100.0F;
}

constexpr float BloomThresholdFromUi(float display) noexcept
{
    return display / 100.0F;
}

inline float BloomIntensityToUi(float linear) noexcept
{
    return std::sqrt(2.0F * linear);
}

constexpr float BloomIntensityFromUi(float display) noexcept
{
    return display * display * 0.5F;
}
}
