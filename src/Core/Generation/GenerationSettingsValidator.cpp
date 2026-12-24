#include "TheStars/Core/GenerationSettingsValidator.h"

#include "TheStars/Core/SettingDescriptor.h"

#include <cmath>
#include <string>
#include <string_view>

namespace TheStars
{
namespace
{
constexpr double kHeroMagnitudeSeparation = 1.17;

void AddFieldError(ValidationReport& report, std::string_view field, std::string_view message)
{
    Error error{ErrorCode::InvalidSettings, std::string(message)};
    error.Field = std::string(field);
    report.AddError(error);
}

bool CheckFloatField(ValidationReport& report, std::string_view field, float value)
{
    if (!std::isfinite(value))
    {
        AddFieldError(report, field, "Value must be finite.");
        return false;
    }

    const SettingDescriptor* descriptor = FindSettingDescriptor(field);
    if (descriptor == nullptr)
    {
        AddFieldError(report, field, "Setting descriptor is missing.");
        return false;
    }

    if (value < static_cast<float>(descriptor->Minimum)
        || value > static_cast<float>(descriptor->Maximum))
    {
        AddFieldError(report, field, "Value is outside canonical bounds.");
        return false;
    }
    return true;
}

bool CheckIntegerField(ValidationReport& report, std::string_view field, int value)
{
    const SettingDescriptor* descriptor = FindSettingDescriptor(field);
    if (descriptor == nullptr)
    {
        AddFieldError(report, field, "Setting descriptor is missing.");
        return false;
    }

    const double numericValue = static_cast<double>(value);
    if (numericValue < descriptor->Minimum || numericValue > descriptor->Maximum)
    {
        AddFieldError(report, field, "Value is outside canonical bounds.");
        return false;
    }
    return true;
}
}

ValidationReport GenerationSettingsValidator::Validate(const GenerationSettings& settings)
{
    ValidationReport report{};
    report.Source = "generation";

    CheckIntegerField(report, "generation.algorithmVersion", settings.AlgorithmVersion);
    CheckIntegerField(report, "generation.seed", settings.Seed);
    const bool countValid = CheckIntegerField(report, "generation.count", settings.Count);
    const bool minMagnitudeValid = CheckFloatField(report, "generation.minMagnitude", settings.MinMagnitude);
    const bool maxMagnitudeValid = CheckFloatField(report, "generation.maxMagnitude", settings.MaxMagnitude);
    const bool heroCountValid = CheckIntegerField(report, "generation.heroCount", settings.HeroCount);
    CheckFloatField(report, "generation.mainSequenceStrength", settings.MainSequenceStrength);
    CheckFloatField(report, "generation.redGiantFrequency", settings.RedGiantFrequency);
    CheckFloatField(report, "generation.colorSaturation", settings.ColorSaturation);
    CheckFloatField(report, "generation.magnitudeBias", settings.MagnitudeBias);
    CheckFloatField(report, "generation.populationBias", settings.PopulationBias);
    CheckFloatField(report, "generation.clustering", settings.Clustering);
    CheckFloatField(report, "generation.discFlatness", settings.DiscFlatness);
    CheckFloatField(report, "generation.discFalloff", settings.DiscFalloff);
    CheckFloatField(report, "generation.bandBoost", settings.BandBoost);
    CheckFloatField(report, "generation.bandSharpness", settings.BandSharpness);
    CheckFloatField(report, "generation.bulgeIntensity", settings.BulgeIntensity);
    CheckFloatField(report, "generation.bulgeWidth", settings.BulgeWidth);
    CheckFloatField(report, "generation.bulgeHeight", settings.BulgeHeight);
    CheckFloatField(report, "generation.bulgeSoftness", settings.BulgeSoftness);
    CheckFloatField(report, "generation.bulgeNoiseScale", settings.BulgeNoiseScale);
    CheckFloatField(report, "generation.bulgeNoiseStrength", settings.BulgeNoiseStrength);

    if (minMagnitudeValid && maxMagnitudeValid
        && !(static_cast<double>(settings.MaxMagnitude)
            > static_cast<double>(settings.MinMagnitude) + kHeroMagnitudeSeparation))
    {
        AddFieldError(report, "generation.maxMagnitude", "MaxMagnitude does not exceed MinMagnitude by hero separation.");
    }

    if (countValid && heroCountValid && settings.HeroCount > settings.Count / 4)
    {
        AddFieldError(report, "generation.heroCount", "HeroCount exceeds Count divided by four.");
    }

    return report;
}

ValidationReport GenerationSettingsValidator::Validate(const GenerationRecipe& recipe)
{
    ValidationReport report = Validate(recipe.Settings);
    report.Source = "recipe";

    if (recipe.SchemaVersion != 1)
    {
        AddFieldError(report, "recipe.schemaVersion", "Recipe schema version is not supported.");
    }

    if (recipe.AlgorithmVersion != 1 || recipe.AlgorithmVersion != recipe.Settings.AlgorithmVersion)
    {
        AddFieldError(report, "recipe.algorithmVersion", "Recipe algorithm version is unsupported or does not match settings.");
    }

    return report;
}
}
