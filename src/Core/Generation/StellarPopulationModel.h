#pragma once

#include "TheStars/Core/Color.h"
#include "TheStars/Core/GenerationSettings.h"
#include "TheStars/Core/Result.h"
#include "TheStars/Core/StarRecord.h"

#include <cstdint>

namespace TheStars
{
enum class LuminosityClass : std::uint32_t
{
    Supergiant = 0,
    Giant = 1,
    Subgiant = 2,
    Dwarf = 3,
    Count = 4
};

inline constexpr std::uint32_t kDrawChannelHx = 0U;
inline constexpr std::uint32_t kDrawChannelHy = 1U;
inline constexpr std::uint32_t kDrawChannelHz = 2U;

struct StellarRandomDraws
{
    float Hx = 0.5F;
    float Hy = 0.5F;
    float Hz = 0.5F;

    bool operator==(const StellarRandomDraws&) const = default;
};

struct StellarPopulationProperties
{
    float ApparentMagnitude = 0.0F;
    float TemperatureK = 0.0F;
    SpectralType SpectralClass = SpectralType::Unknown;
    LuminosityClass Luminosity = LuminosityClass::Dwarf;
    float DistancePc = 0.0F;
    Color3 Color{};
    float ExistenceProbability = 1.0F;

    bool operator==(const StellarPopulationProperties&) const = default;
};

class StellarPopulationModel
{
public:
    static Result<SpectralType> TemperatureToSpectralType(float temperatureK);
    static Result<LuminosityClass> AssignLuminosityClass(float randomHash, SpectralType spectral, float normalizedBrightness);
    static float GetAbsoluteMagnitude(SpectralType spectral, LuminosityClass lumClass) noexcept;
    static Result<float> MagnitudeToFlux(float apparentMagnitude);
    static Result<float> CalculateDistancePc(
        float apparentMagnitude,
        SpectralType spectral,
        float randomHash,
        float normalizedBrightness,
        LuminosityClass forcedLuminosity = LuminosityClass::Count);
    static Result<float> ColorIndexToTemperatureK(float colorIndexBV);

    static StellarRandomDraws DeriveRandomDraws(std::uint32_t starIndex, std::uint32_t seed) noexcept;
    static Result<StellarPopulationProperties> AssignHero(
        const GenerationSettings& settings,
        const StellarRandomDraws& draws,
        std::uint32_t starIndex,
        std::uint32_t seed);
    // C17 regular acceptance rule for algorithm-v1 source parity: reject when draws.Hx > ExistenceProbability.
    static Result<StellarPopulationProperties> AssignRegular(
        const GenerationSettings& settings,
        const StellarRandomDraws& draws,
        std::uint32_t starIndex,
        std::uint32_t seed);
};
}
