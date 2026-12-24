#include "StellarPopulationModel.h"

#include "BlackbodyColorMap.h"
#include "CatalogColorizer.h"
#include "IntegerHash.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>

namespace TheStars
{
namespace
{
constexpr std::array<float, 7> kAbsMagMainSequence{-4.0F, -1.5F, 0.7F, 2.5F, 4.8F, 6.5F, 9.0F};
constexpr std::array<float, 7> kAbsMagGiant{-6.5F, -4.0F, -0.5F, 1.0F, 2.5F, 4.0F, 5.5F};
constexpr std::array<float, 7> kAbsMagSupergiant{-7.5F, -6.5F, -3.0F, -1.0F, 1.0F, 2.5F, 4.0F};

template <typename T>
Result<T> InvalidResult(std::string_view field, std::string_view message)
{
    Error error{ErrorCode::InvalidInput, std::string(message)};
    error.Field = std::string(field);
    return Result<T>::Failure(error);
}

float Clamp01(float value) noexcept
{
    return std::max(0.0F, std::min(1.0F, value));
}

float BaseTempFromHash(float tempHash) noexcept
{
    if (tempHash < 0.10F) return 1500.0F;
    if (tempHash < 0.25F) return 3500.0F;
    if (tempHash < 0.45F) return 4500.0F;
    if (tempHash < 0.55F) return 5778.0F;
    if (tempHash < 0.75F) return 7200.0F;
    if (tempHash < 0.90F) return 9500.0F;
    return 20000.0F;
}

float TargetTempFromMagnitude(float magnitude) noexcept
{
    if (magnitude < -2.0F) return 25000.0F;
    if (magnitude < 0.0F) return 15000.0F;
    if (magnitude < 1.5F) return 8500.0F;
    if (magnitude < 3.0F) return 6500.0F;
    if (magnitude < 5.0F) return 5500.0F;
    if (magnitude < 7.0F) return 4000.0F;
    return 3000.0F;
}

std::optional<Error> ValidateCommonInputs(const GenerationSettings& settings, const StellarRandomDraws& draws)
{
    const float drawValues[] = {draws.Hx, draws.Hy, draws.Hz};
    for (const float value : drawValues)
    {
        if (!std::isfinite(value) || value < 0.0F || value > 1.0F)
        {
            Error error{ErrorCode::InvalidInput, "Random draws must be finite and in [0, 1]."};
            error.Field = std::string("draws");
            return error;
        }
    }

    struct NamedFloat { const char* Name; float Value; };
    const NamedFloat settingsFields[] = {
        {"minMagnitude", settings.MinMagnitude},
        {"maxMagnitude", settings.MaxMagnitude},
        {"mainSequenceStrength", settings.MainSequenceStrength},
        {"redGiantFrequency", settings.RedGiantFrequency},
        {"colorSaturation", settings.ColorSaturation},
        {"magnitudeBias", settings.MagnitudeBias},
        {"populationBias", settings.PopulationBias},
    };
    for (const NamedFloat& item : settingsFields)
    {
        if (!std::isfinite(item.Value))
        {
            Error error{ErrorCode::InvalidInput, "Population setting must be finite."};
            error.Field = std::string(item.Name);
            return error;
        }
    }
    return std::nullopt;
}

bool ArePropertiesFinite(const StellarPopulationProperties& props) noexcept
{
    return std::isfinite(props.ApparentMagnitude) && std::isfinite(props.TemperatureK)
        && std::isfinite(props.DistancePc) && props.Color.IsFinite()
        && std::isfinite(props.ExistenceProbability);
}

Result<StellarPopulationProperties> FinishProperties(
    float apparentMagnitude,
    float temperatureK,
    float brightnessNormalized,
    float distanceRandomHash,
    LuminosityClass forcedLuminosity,
    const Color3& color,
    float existenceProbability)
{
    const Result<SpectralType> spectralResult = StellarPopulationModel::TemperatureToSpectralType(temperatureK);
    if (spectralResult.HasError())
    {
        return Result<StellarPopulationProperties>::Failure(spectralResult.Error());
    }
    const SpectralType spectralClass = spectralResult.Value();

    const Result<float> distanceResult = StellarPopulationModel::CalculateDistancePc(
        apparentMagnitude, spectralClass, distanceRandomHash, brightnessNormalized, forcedLuminosity);
    if (distanceResult.HasError())
    {
        return Result<StellarPopulationProperties>::Failure(distanceResult.Error());
    }

    LuminosityClass effectiveLuminosity = forcedLuminosity;
    if (effectiveLuminosity == LuminosityClass::Count)
    {
        const Result<LuminosityClass> assigned = StellarPopulationModel::AssignLuminosityClass(
            distanceRandomHash, spectralClass, brightnessNormalized);
        if (assigned.HasError())
        {
            return Result<StellarPopulationProperties>::Failure(assigned.Error());
        }
        effectiveLuminosity = assigned.Value();
    }

    StellarPopulationProperties props{};
    props.ApparentMagnitude = apparentMagnitude;
    props.TemperatureK = temperatureK;
    props.SpectralClass = spectralClass;
    props.Luminosity = effectiveLuminosity;
    props.DistancePc = distanceResult.Value();
    props.Color = color;
    props.ExistenceProbability = Clamp01(existenceProbability);
    if (!ArePropertiesFinite(props))
    {
        return InvalidResult<StellarPopulationProperties>("settings", "Computed population values are not finite.");
    }
    return Result<StellarPopulationProperties>::Success(props);
}
}

Result<SpectralType> StellarPopulationModel::TemperatureToSpectralType(float temperatureK)
{
    if (!std::isfinite(temperatureK))
    {
        return InvalidResult<SpectralType>("temperatureK", "Temperature must be finite.");
    }
    if (temperatureK < 3500.0F) return Result<SpectralType>::Success(SpectralType::M);
    if (temperatureK < 4500.0F) return Result<SpectralType>::Success(SpectralType::K);
    if (temperatureK < 5778.0F) return Result<SpectralType>::Success(SpectralType::G);
    if (temperatureK < 7200.0F) return Result<SpectralType>::Success(SpectralType::F);
    if (temperatureK < 9500.0F) return Result<SpectralType>::Success(SpectralType::A);
    if (temperatureK < 20000.0F) return Result<SpectralType>::Success(SpectralType::B);
    return Result<SpectralType>::Success(SpectralType::O);
}

Result<LuminosityClass> StellarPopulationModel::AssignLuminosityClass(float randomHash, SpectralType spectral, float normalizedBrightness)
{
    if (!std::isfinite(randomHash))
    {
        return InvalidResult<LuminosityClass>("randomHash", "Luminosity random hash must be finite.");
    }
    if (!std::isfinite(normalizedBrightness))
    {
        return InvalidResult<LuminosityClass>("normalizedBrightness", "Normalized brightness must be finite.");
    }

    if (static_cast<int>(spectral) >= 5 && normalizedBrightness < 0.2F && randomHash < 0.3F)
    {
        return Result<LuminosityClass>::Success(randomHash < 0.1F ? LuminosityClass::Supergiant : LuminosityClass::Giant);
    }
    if (randomHash < 0.90F) return Result<LuminosityClass>::Success(LuminosityClass::Dwarf);
    if (randomHash < 0.99F) return Result<LuminosityClass>::Success(LuminosityClass::Giant);
    return Result<LuminosityClass>::Success(LuminosityClass::Supergiant);
}

float StellarPopulationModel::GetAbsoluteMagnitude(SpectralType spectral, LuminosityClass lumClass) noexcept
{
    const std::uint32_t rawIndex = static_cast<std::uint32_t>(spectral);
    const int index = rawIndex > 6U ? 6 : static_cast<int>(rawIndex);
    switch (lumClass)
    {
    case LuminosityClass::Supergiant:
        return kAbsMagSupergiant[static_cast<std::size_t>(index)];
    case LuminosityClass::Giant:
        return kAbsMagGiant[static_cast<std::size_t>(index)];
    case LuminosityClass::Subgiant:
        return (kAbsMagMainSequence[static_cast<std::size_t>(index)] + kAbsMagGiant[static_cast<std::size_t>(index)]) * 0.5F;
    case LuminosityClass::Dwarf:
    default:
        return kAbsMagMainSequence[static_cast<std::size_t>(index)];
    }
}

Result<float> StellarPopulationModel::MagnitudeToFlux(float apparentMagnitude)
{
    if (!std::isfinite(apparentMagnitude))
    {
        return InvalidResult<float>("apparentMagnitude", "Apparent magnitude must be finite.");
    }
    const float flux = std::pow(10.0F, -0.4F * apparentMagnitude);
    if (!std::isfinite(flux))
    {
        return InvalidResult<float>("apparentMagnitude", "Magnitude flux is outside finite range.");
    }
    return Result<float>::Success(flux);
}

Result<float> StellarPopulationModel::CalculateDistancePc(
    float apparentMagnitude,
    SpectralType spectral,
    float randomHash,
    float normalizedBrightness,
    LuminosityClass forcedLuminosity)
{
    if (!std::isfinite(apparentMagnitude))
    {
        return InvalidResult<float>("apparentMagnitude", "Apparent magnitude must be finite.");
    }
    if (!std::isfinite(randomHash))
    {
        return InvalidResult<float>("randomHash", "Distance random hash must be finite.");
    }
    if (!std::isfinite(normalizedBrightness))
    {
        return InvalidResult<float>("normalizedBrightness", "Normalized brightness must be finite.");
    }

    LuminosityClass lumClass = forcedLuminosity;
    if (forcedLuminosity == LuminosityClass::Count)
    {
        const Result<LuminosityClass> assigned = AssignLuminosityClass(randomHash, spectral, normalizedBrightness);
        if (assigned.HasError())
        {
            return Result<float>::Failure(assigned.Error());
        }
        lumClass = assigned.Value();
    }

    float absoluteMag = GetAbsoluteMagnitude(spectral, lumClass);
    absoluteMag += (randomHash - 0.5F) * 1.0F;
    const float distanceModulus = apparentMagnitude - absoluteMag + 5.0F;
    const float distance = std::pow(10.0F, distanceModulus / 5.0F);
    if (std::isnan(distance))
    {
        return InvalidResult<float>("apparentMagnitude", "Distance modulus produced an undefined value.");
    }
    return Result<float>::Success(std::max(0.5F, std::min(50000.0F, distance)));
}

Result<float> StellarPopulationModel::ColorIndexToTemperatureK(float colorIndexBV)
{
    if (!std::isfinite(colorIndexBV))
    {
        return InvalidResult<float>("colorIndexBV", "B-V color index must be finite.");
    }
    const float bv = std::max(-0.5F, std::min(3.0F, colorIndexBV));
    const float temperature = 4600.0F * (1.0F / (0.92F * bv + 1.7F) + 1.0F / (0.92F * bv + 0.62F));
    return Result<float>::Success(std::max(1000.0F, std::min(40000.0F, temperature)));
}

StellarRandomDraws StellarPopulationModel::DeriveRandomDraws(std::uint32_t starIndex, std::uint32_t seed) noexcept
{
    StellarRandomDraws draws{};
    draws.Hx = HashToUnitFloat(HashIndex(starIndex, kDrawChannelHx, seed));
    draws.Hy = HashToUnitFloat(HashIndex(starIndex, kDrawChannelHy, seed));
    draws.Hz = HashToUnitFloat(HashIndex(starIndex, kDrawChannelHz, seed));
    return draws;
}

Result<StellarPopulationProperties> StellarPopulationModel::AssignHero(
    const GenerationSettings& settings,
    const StellarRandomDraws& draws,
    std::uint32_t starIndex,
    std::uint32_t seed)
{
    if (const std::optional<Error> error = ValidateCommonInputs(settings, draws); error.has_value())
    {
        return Result<StellarPopulationProperties>::Failure(*error);
    }

    constexpr float heroMagRange = 1.5F;
    const float heroMag = settings.MinMagnitude + draws.Hy * heroMagRange;
    const float brightnessNormalized = (heroMag - settings.MinMagnitude) / heroMagRange;
    const bool isRedGiant = draws.Hx < settings.RedGiantFrequency;

    LuminosityClass forcedLuminosity = LuminosityClass::Count;
    float temperature = 0.0F;
    Color3 color{};

    if (isRedGiant)
    {
        temperature = 3500.0F;
        const Result<Color3> colored = CatalogColorizer::Apply(
            Color3{1.0F, 0.5F, 0.3F}, settings.ColorSaturation, starIndex, seed);
        if (colored.HasError())
        {
            return Result<StellarPopulationProperties>::Failure(colored.Error());
        }
        color = colored.Value();
    }
    else
    {
        const float sequenceComponent = 1.0F - brightnessNormalized;
        float tempHash = draws.Hz * (1.0F - settings.MainSequenceStrength) + sequenceComponent * settings.MainSequenceStrength;
        tempHash = tempHash + settings.PopulationBias * 0.3F;
        tempHash = Clamp01(tempHash);

        const float baseTemp = BaseTempFromHash(tempHash);
        const float targetTemp = TargetTempFromMagnitude(heroMag);
        temperature = baseTemp * (1.0F - settings.MainSequenceStrength) + targetTemp * settings.MainSequenceStrength;

        if (settings.MainSequenceStrength > 0.9F && heroMag < -1.0F)
        {
            forcedLuminosity = LuminosityClass::Supergiant;
        }
        else if (settings.MainSequenceStrength > 0.7F && heroMag < 1.0F && temperature < 6000.0F)
        {
            forcedLuminosity = LuminosityClass::Giant;
        }

        temperature = temperature * (0.9F + draws.Hx * 0.2F);
        temperature = std::max(1000.0F, std::min(40000.0F, temperature));

        const Result<Color3> blackbody = BlackbodyColorMap::FromTemperatureK(temperature);
        if (blackbody.HasError())
        {
            return Result<StellarPopulationProperties>::Failure(blackbody.Error());
        }
        const Result<Color3> colored = CatalogColorizer::Apply(blackbody.Value(), settings.ColorSaturation, starIndex, seed);
        if (colored.HasError())
        {
            return Result<StellarPopulationProperties>::Failure(colored.Error());
        }
        color = colored.Value();
    }

    return FinishProperties(heroMag, temperature, brightnessNormalized, draws.Hx, forcedLuminosity, color, 1.0F);
}

Result<StellarPopulationProperties> StellarPopulationModel::AssignRegular(
    const GenerationSettings& settings,
    const StellarRandomDraws& draws,
    std::uint32_t starIndex,
    std::uint32_t seed)
{
    if (const std::optional<Error> error = ValidateCommonInputs(settings, draws); error.has_value())
    {
        return Result<StellarPopulationProperties>::Failure(*error);
    }
    if (settings.MagnitudeBias <= 0.0F)
    {
        return InvalidResult<StellarPopulationProperties>("magnitudeBias", "Magnitude bias must be positive for power curves.");
    }

    const float regularMinMag = settings.MinMagnitude + 1.17F;
    const float regularSpan = settings.MaxMagnitude - regularMinMag;
    if (!std::isfinite(regularMinMag) || !std::isfinite(regularSpan) || !(regularSpan > 0.0F))
    {
        return InvalidResult<StellarPopulationProperties>("maxMagnitude", "MaxMagnitude must exceed regular minimum magnitude span.");
    }

    const float normalizedBrightness = std::pow(draws.Hy, settings.MagnitudeBias);
    const float magnitude = regularMinMag + regularSpan * normalizedBrightness;
    const float brightnessNormalized = (magnitude - regularMinMag) / regularSpan;

    float tempHash = draws.Hz * (1.0F - settings.MainSequenceStrength) + (1.0F - brightnessNormalized) * settings.MainSequenceStrength;
    tempHash = tempHash + settings.PopulationBias * 0.3F;
    tempHash = Clamp01(tempHash);

    const bool isRedGiant = draws.Hx < settings.RedGiantFrequency && normalizedBrightness < 0.3F;
    LuminosityClass forcedLuminosity = LuminosityClass::Count;
    float temperature = 0.0F;
    Color3 color{};

    if (isRedGiant)
    {
        temperature = 3500.0F;
        const Result<Color3> colored = CatalogColorizer::Apply(
            Color3{1.0F, 0.5F, 0.3F}, settings.ColorSaturation, starIndex, seed);
        if (colored.HasError())
        {
            return Result<StellarPopulationProperties>::Failure(colored.Error());
        }
        color = colored.Value();
    }
    else
    {
        const float maxRealisticSpectral = std::max(0.0F, std::min(6.0F, (magnitude + 4.0F) / 2.0F));
        const float maxAllowedHash = maxRealisticSpectral / 6.0F;
        const float clampedTempHash = std::min(tempHash, maxAllowedHash);
        const bool wasClamped = tempHash > maxAllowedHash;
        tempHash = tempHash * (1.0F - settings.MainSequenceStrength) + clampedTempHash * settings.MainSequenceStrength;
        tempHash = Clamp01(tempHash);

        if (wasClamped && settings.MainSequenceStrength > 0.7F)
        {
            forcedLuminosity = (settings.MainSequenceStrength > 0.9F && magnitude < 0.0F)
                ? LuminosityClass::Supergiant
                : LuminosityClass::Giant;
        }

        temperature = BaseTempFromHash(tempHash);
        temperature = temperature * (0.9F + draws.Hx * 0.2F);
        temperature = std::max(1000.0F, std::min(40000.0F, temperature));

        const Result<Color3> blackbody = BlackbodyColorMap::FromTemperatureK(temperature);
        if (blackbody.HasError())
        {
            return Result<StellarPopulationProperties>::Failure(blackbody.Error());
        }
        const Result<Color3> colored = CatalogColorizer::Apply(blackbody.Value(), settings.ColorSaturation, starIndex, seed);
        if (colored.HasError())
        {
            return Result<StellarPopulationProperties>::Failure(colored.Error());
        }
        color = colored.Value();
    }

    const float existenceProbability = std::pow(brightnessNormalized, settings.MagnitudeBias);
    return FinishProperties(magnitude, temperature, brightnessNormalized, draws.Hx, forcedLuminosity, color, existenceProbability);
}
}
