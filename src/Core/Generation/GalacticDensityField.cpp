#include "GalacticDensityField.h"

#include "IntegerHash.h"

#include <array>
#include <cmath>
#include <optional>

namespace TheStars
{
namespace
{
constexpr float kFlatnessUniformThreshold = 0.001F;
constexpr float kMinNormalLength = 0.0001F;
constexpr float kMinProjectedCenterLength = 0.001F;
constexpr float kMaxLatticeCoordinate = 16777216.0F;
constexpr float kNeutralNoiseValue = 0.5F;
constexpr std::uint32_t kDensityNoiseSeed = 0U;
constexpr int kMaxFbmOctaves = 16;

std::optional<Vector3> SourceNormalize(const Vector3& value) noexcept
{
    if (!value.IsFinite())
    {
        return std::nullopt;
    }
    const float length = std::sqrt(value.X * value.X + value.Y * value.Y + value.Z * value.Z);
    if (!std::isfinite(length) || length < kMinNormalLength)
    {
        return std::nullopt;
    }
    const float inv = 1.0F / length;
    return Vector3{value.X * inv, value.Y * inv, value.Z * inv};
}

float Lerp(float a, float b, float t) noexcept
{
    return a + t * (b - a);
}
}

float GalacticDensityField::ValueNoise(const Vector3& point, std::uint32_t seed) noexcept
{
    if (!point.IsFinite())
    {
        return kNeutralNoiseValue;
    }

    const float ixF = std::floor(point.X);
    const float iyF = std::floor(point.Y);
    const float izF = std::floor(point.Z);
    if (ixF < -kMaxLatticeCoordinate || ixF > kMaxLatticeCoordinate
        || iyF < -kMaxLatticeCoordinate || iyF > kMaxLatticeCoordinate
        || izF < -kMaxLatticeCoordinate || izF > kMaxLatticeCoordinate)
    {
        return kNeutralNoiseValue;
    }

    const float fx0 = point.X - ixF;
    const float fy0 = point.Y - iyF;
    const float fz0 = point.Z - izF;
    const float ux = fx0 * fx0 * (3.0F - 2.0F * fx0);
    const float uy = fy0 * fy0 * (3.0F - 2.0F * fy0);
    const float uz = fz0 * fz0 * (3.0F - 2.0F * fz0);

    const std::int32_t x0 = static_cast<std::int32_t>(ixF);
    const std::int32_t y0 = static_cast<std::int32_t>(iyF);
    const std::int32_t z0 = static_cast<std::int32_t>(izF);
    const std::int32_t x1 = x0 + 1;
    const std::int32_t y1 = y0 + 1;
    const std::int32_t z1 = z0 + 1;

    const auto corner = [seed](std::int32_t x, std::int32_t y, std::int32_t z) noexcept {
        return HashToUnitFloat(Hash3D(x, y, z, seed));
    };

    const float c000 = corner(x0, y0, z0);
    const float c100 = corner(x1, y0, z0);
    const float c010 = corner(x0, y1, z0);
    const float c110 = corner(x1, y1, z0);
    const float c001 = corner(x0, y0, z1);
    const float c101 = corner(x1, y0, z1);
    const float c011 = corner(x0, y1, z1);
    const float c111 = corner(x1, y1, z1);

    return Lerp(
        Lerp(Lerp(c000, c100, ux), Lerp(c010, c110, ux), uy),
        Lerp(Lerp(c001, c101, ux), Lerp(c011, c111, ux), uy),
        uz);
}

float GalacticDensityField::Fbm(
    const Vector3& point,
    int octaves,
    float lacunarity,
    float gain,
    std::uint32_t seed) noexcept
{
    if (octaves <= 0 || !point.IsFinite() || !std::isfinite(lacunarity) || !std::isfinite(gain))
    {
        return 0.0F;
    }

    const int count = octaves > kMaxFbmOctaves ? kMaxFbmOctaves : octaves;
    float value = 0.0F;
    float amplitude = 0.5F;
    float frequency = 1.0F;
    for (int i = 0; i < count; ++i)
    {
        const Vector3 scaled{point.X * frequency, point.Y * frequency, point.Z * frequency};
        value += amplitude * ValueNoise(scaled, seed);
        amplitude *= gain;
        frequency *= lacunarity;
    }
    if (!std::isfinite(value))
    {
        return 0.0F;
    }
    return value;
}

float GalacticDensityField::Evaluate(
    const Vector3& direction,
    const GenerationSettings& settings,
    const Vector3& planeNormal,
    const Vector3& bulgeCenter) noexcept
{
    const std::array<float, 10> settingsValues{
        settings.DiscFlatness,
        settings.DiscFalloff,
        settings.BandBoost,
        settings.BandSharpness,
        settings.BulgeIntensity,
        settings.BulgeWidth,
        settings.BulgeHeight,
        settings.BulgeSoftness,
        settings.BulgeNoiseScale,
        settings.BulgeNoiseStrength};
    for (const float value : settingsValues)
    {
        if (!std::isfinite(value))
        {
            return 1.0F;
        }
    }

    if (settings.DiscFlatness <= kFlatnessUniformThreshold)
    {
        return 1.0F;
    }

    if (!direction.IsFinite())
    {
        return 1.0F;
    }
    const std::optional<Vector3> nOption = SourceNormalize(planeNormal);
    if (!nOption.has_value())
    {
        return 1.0F;
    }
    const Vector3 n = *nOption;

    const float sinLatitude = direction.Dot(n);
    const float absSinLat = std::fabs(sinLatitude);
    const float cosLatitude = std::sqrt(std::max(0.0F, 1.0F - sinLatitude * sinLatitude));

    const float exponent = std::max(0.0F, settings.DiscFalloff * settings.DiscFlatness);
    const float coreExponent = std::max(0.0F, settings.BandSharpness);
    const float baseDensity = std::pow(std::max(cosLatitude, 0.0F), exponent);
    const float coreDensity = settings.BandBoost * std::pow(std::max(cosLatitude, 0.0F), coreExponent);

    float bulgeDensity = 0.0F;
    if (settings.BulgeIntensity > 0.0F)
    {
        const Vector3 projectedRay{
            direction.X - sinLatitude * n.X,
            direction.Y - sinLatitude * n.Y,
            direction.Z - sinLatitude * n.Z};
        const std::optional<Vector3> centerDirOption = SourceNormalize(bulgeCenter);
        if (centerDirOption.has_value())
        {
            const Vector3 centerDir = *centerDirOption;
            const float centerDotN = centerDir.Dot(n);
            const Vector3 projectedCenter{
                centerDir.X - centerDotN * n.X,
                centerDir.Y - centerDotN * n.Y,
                centerDir.Z - centerDotN * n.Z};
            const float centerLen = std::sqrt(
                projectedCenter.X * projectedCenter.X
                + projectedCenter.Y * projectedCenter.Y
                + projectedCenter.Z * projectedCenter.Z);

            if (centerLen > kMinProjectedCenterLength
                && settings.BulgeWidth > 0.0F
                && settings.BulgeHeight > 0.0F)
            {
                const Vector3 normProjCenter{
                    projectedCenter.X / centerLen,
                    projectedCenter.Y / centerLen,
                    projectedCenter.Z / centerLen};
                const Vector3 normProjRay = SourceNormalize(projectedRay).value_or(Vector3{0.0F, 0.0F, 0.0F});

                const float cosLong = normProjRay.Dot(normProjCenter);
                const float longDist = 1.0F - cosLong;
                const float latDist = absSinLat;
                const float dx = longDist / settings.BulgeWidth;
                const float dy = latDist / settings.BulgeHeight;
                const float t = std::sqrt(dx * dx + dy * dy);

                if (std::isfinite(t))
                {
                    const float softnessCurve = std::pow(std::max(settings.BulgeSoftness, 0.0F), 0.1F);
                    const float edgeExponent = 20.0F * (1.0F - softnessCurve) + 0.1F * softnessCurve;
                    const float baseFalloff = std::pow(std::max(0.0F, 1.0F - t), edgeExponent);

                    const Vector3 noisePos{
                        direction.X * settings.BulgeNoiseScale * 0.1F,
                        direction.Y * settings.BulgeNoiseScale * 0.1F,
                        direction.Z * settings.BulgeNoiseScale * 0.1F};
                    const float noise = Fbm(noisePos, 4, 2.0F, 0.5F, kDensityNoiseSeed);
                    const Vector3 detailPos{noisePos.X * 2.0F, noisePos.Y * 2.0F, noisePos.Z * 2.0F};
                    const float fbmDetail = Fbm(detailPos, 3, 2.0F, 0.5F, kDensityNoiseSeed);
                    const float detailNoise = fbmDetail * 0.5F;
                    const float combinedNoise = (noise + detailNoise) * 0.6667F;
                    const float densityMod = 1.0F - (combinedNoise * settings.BulgeNoiseStrength);
                    const float falloffBulge = baseFalloff * densityMod;
                    bulgeDensity = settings.BulgeIntensity * falloffBulge;
                }
            }
        }
    }

    const float total = baseDensity + coreDensity + bulgeDensity;
    if (!std::isfinite(total) || total < 0.0F)
    {
        return 0.0F;
    }
    return total;
}
}
