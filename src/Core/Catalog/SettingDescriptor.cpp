#include "TheStars/Core/SettingDescriptor.h"

#include "TheStars/Core/RenderSettings.h"

#include <initializer_list>

namespace TheStars
{
namespace
{
constexpr std::size_t kMaxEnumValues = 5;
constexpr std::int64_t kPngImageFormatValue = 0;

constexpr SettingDescriptor MakeFloat(
    const char* id,
    double defaultValue,
    double minimum,
    double maximum,
    double uiDefault,
    double uiMinimum,
    double uiMaximum,
    const char* unit,
    bool requiresRegeneration,
    const char* uiStringId) noexcept
{
    SettingDescriptor descriptor{};
    descriptor.Id = id;
    descriptor.Type = SettingValueType::Float;
    descriptor.DefaultValue = defaultValue;
    descriptor.Minimum = minimum;
    descriptor.Maximum = maximum;
    descriptor.UiDefaultValue = uiDefault;
    descriptor.UiMinimum = uiMinimum;
    descriptor.UiMaximum = uiMaximum;
    descriptor.Unit = unit;
    descriptor.RequiresRegeneration = requiresRegeneration;
    descriptor.UiStringId = uiStringId;
    return descriptor;
}

constexpr SettingDescriptor MakeFloat(
    const char* id,
    double defaultValue,
    double minimum,
    double maximum,
    const char* unit,
    bool requiresRegeneration,
    const char* uiStringId) noexcept
{
    return MakeFloat(id, defaultValue, minimum, maximum, defaultValue, minimum, maximum, unit, requiresRegeneration, uiStringId);
}

constexpr SettingDescriptor MakeInteger(
    const char* id,
    double defaultValue,
    double minimum,
    double maximum,
    double uiDefault,
    double uiMinimum,
    double uiMaximum,
    bool requiresRegeneration,
    const char* uiStringId) noexcept
{
    SettingDescriptor descriptor{};
    descriptor.Id = id;
    descriptor.Type = SettingValueType::Integer;
    descriptor.DefaultValue = defaultValue;
    descriptor.Minimum = minimum;
    descriptor.Maximum = maximum;
    descriptor.UiDefaultValue = uiDefault;
    descriptor.UiMinimum = uiMinimum;
    descriptor.UiMaximum = uiMaximum;
    descriptor.Unit = "";
    descriptor.RequiresRegeneration = requiresRegeneration;
    descriptor.UiStringId = uiStringId;
    return descriptor;
}

constexpr SettingDescriptor MakeInteger(
    const char* id,
    double defaultValue,
    double minimum,
    double maximum,
    bool requiresRegeneration,
    const char* uiStringId) noexcept
{
    return MakeInteger(id, defaultValue, minimum, maximum, defaultValue, minimum, maximum, requiresRegeneration, uiStringId);
}

constexpr SettingDescriptor MakeBoolean(
    const char* id,
    bool defaultValue,
    const char* uiStringId) noexcept
{
    const double stored = defaultValue ? 1.0 : 0.0;
    SettingDescriptor descriptor{};
    descriptor.Id = id;
    descriptor.Type = SettingValueType::Boolean;
    descriptor.DefaultValue = stored;
    descriptor.Minimum = 0.0;
    descriptor.Maximum = 1.0;
    descriptor.UiDefaultValue = stored;
    descriptor.UiMinimum = 0.0;
    descriptor.UiMaximum = 1.0;
    descriptor.Unit = "";
    descriptor.RequiresRegeneration = false;
    descriptor.UiStringId = uiStringId;
    return descriptor;
}

constexpr SettingDescriptor MakeEnum(
    const char* id,
    double defaultValue,
    double minimum,
    double maximum,
    const char* unit,
    const char* uiStringId,
    std::initializer_list<std::int64_t> values) noexcept
{
    SettingDescriptor descriptor{};
    descriptor.Id = id;
    descriptor.Type = SettingValueType::Enumeration;
    descriptor.DefaultValue = defaultValue;
    descriptor.Minimum = minimum;
    descriptor.Maximum = maximum;
    descriptor.UiDefaultValue = defaultValue;
    descriptor.UiMinimum = minimum;
    descriptor.UiMaximum = maximum;
    descriptor.Unit = unit;
    descriptor.RequiresRegeneration = false;
    descriptor.UiStringId = uiStringId;
    std::size_t index = 0;
    for (const std::int64_t value : values)
    {
        if (index < kMaxEnumValues)
        {
            descriptor.EnumValues[index] = value;
            ++index;
        }
    }
    descriptor.EnumValueCount = index;
    return descriptor;
}

constexpr std::array<SettingDescriptor, 44> kSettingDescriptors{{
    MakeInteger("generation.algorithmVersion", 1, 1, 1, true, ""),
    MakeInteger("generation.seed", 12345, 0, 2147483647, 12345, 0, 99999, true, "generation.seed"),
    MakeInteger("generation.count", 50000, 1, 500000, 50000, 1000, 100000, true, "generation.size"),
    MakeFloat("generation.minMagnitude", -1.0, -2.0, 3.0, "", true, "generation.minMagnitude"),
    MakeFloat("generation.maxMagnitude", 10.0, 5.0, 12.0, "", true, "generation.maxMagnitude"),
    MakeInteger("generation.heroCount", 128, 16, 1024, true, "generation.heroCount"),
    MakeFloat("generation.mainSequenceStrength", 0.8, 0.0, 1.0, "", true, "generation.mainSequence"),
    MakeFloat("generation.redGiantFrequency", 0.05, 0.0, 1.0, "", true, "generation.redGiant"),
    MakeFloat("generation.colorSaturation", 1.0, 0.5, 4.0, "", true, "generation.colorSaturation"),
    MakeFloat("generation.magnitudeBias", 0.25, 0.02, 0.5, "", true, "generation.magnitudeBias"),
    MakeFloat("generation.populationBias", 0.0, -1.0, 1.0, "", true, "generation.populationBias"),
    MakeFloat("generation.clustering", 0.6, 0.0, 1.0, "", true, "generation.clustering"),
    MakeFloat("generation.discFlatness", 0.85, 0.0, 1.0, "", true, "generation.discFlatness"),
    MakeFloat("generation.discFalloff", 3.0, 0.5, 10.0, "", true, "generation.discFalloff"),
    MakeFloat("generation.bandBoost", 0.0, 0.0, 10.0, "", true, "generation.bandBoost"),
    MakeFloat("generation.bandSharpness", 20.0, 1.0, 50.0, "", true, "generation.bandSharpness"),
    MakeFloat("generation.bulgeIntensity", 5.0, 0.0, 20.0, "", true, "generation.bulgeIntensity"),
    MakeFloat("generation.bulgeWidth", 0.50, 0.01, 1.57, "", true, "generation.bulgeWidth"),
    MakeFloat("generation.bulgeHeight", 0.50, 0.01, 1.0, "", true, "generation.bulgeHeight"),
    MakeFloat("generation.bulgeSoftness", 0.0, 0.0, 1.0, "", true, "generation.bulgeSoftness"),
    MakeFloat("generation.bulgeNoiseScale", 20.0, 0.0, 100.0, "", true, "generation.bulgeNoiseScale"),
    MakeFloat("generation.bulgeNoiseStrength", 0.0, 0.0, 1.0, "", true, "generation.bulgeNoiseStrength"),

    MakeFloat("render.exposure", 3.0, -2.0, 8.0, "EV", false, "render.exposure"),
    MakeEnum("render.starSizeMode", static_cast<double>(StarSizeMode::Angular), 0.0, 1.0, "", "render.starSizeMode", {0, 1}),
    MakeFloat("render.angularSigma", 1.0, 1.0, 2.0, "arcmin", false, "render.starSoftness"),
    MakeFloat("render.legacyPixelSigma", 0.5, 0.5, 4.0, "px", false, "render.starSoftness"),
    MakeFloat("render.bloomThreshold", 0.08, 0.0, 0.1, 8.0, 0.0, 10.0, "linear", false, "render.bloomThreshold"),
    MakeFloat("render.bloomIntensity", 0.5, 0.0, 2.0, 1.0, 0.0, 2.0, "linear", false, "render.bloomIntensity"),
    MakeEnum("render.bloomMode", static_cast<double>(BloomMode::SoftHdr), 0.0, 1.0, "", "render.bloomMode", {0, 1}),
    MakeEnum("render.toneMapping", static_cast<double>(ToneMapping::ACES), 0.0, 1.0, "", "render.toneMapping", {0, 1}),
    MakeEnum("render.outputTransform", static_cast<double>(OutputTransform::Srgb), 0.0, 1.0, "", "render.outputTransform", {0, 1}),
    MakeFloat("render.extinctionPreview", 0.0, 0.0, 2.0, "", false, "render.extinction"),
    MakeFloat("render.dimmingPreview", 0.0, 0.0, 2.0, "", false, "render.dimming"),
    MakeFloat("catalog.rotationX", 0.0, 0.0, 360.0, "deg", false, "render.rotationX"),
    MakeFloat("catalog.rotationY", 0.0, 0.0, 360.0, "deg", false, "render.rotationY"),
    MakeFloat("catalog.rotationZ", 0.0, 0.0, 360.0, "deg", false, "render.rotationZ"),
    MakeBoolean("catalog.readOnly", false, "catalog.readOnly"),

    MakeEnum("export.faceSize", 1024.0, 256.0, 4096.0, "px", "export.faceSize", {256, 512, 1024, 2048, 4096}),
    MakeEnum("export.format", static_cast<double>(kPngImageFormatValue), 0.0, 0.0, "", "export.format", {0}),
    MakeBoolean("export.includeRecipe", true, "export.includeRecipe"),
    MakeBoolean("performance.gpuTimings", true, "performance.gpuTimings"),
    MakeBoolean("application.vsync", true, "settings.vsync"),
    MakeEnum("application.uiScale", 100.0, 100.0, 200.0, "", "settings.uiScale", {100, 125, 150, 200}),
    MakeFloat("camera.verticalFov", 60.0, 20.0, 100.0, "deg", false, "")
}};

static_assert(kSettingDescriptors.size() == 44);
}

std::span<const SettingDescriptor> AllSettingDescriptors() noexcept
{
    return std::span<const SettingDescriptor>{kSettingDescriptors.data(), kSettingDescriptors.size()};
}

const SettingDescriptor* FindSettingDescriptor(std::string_view id) noexcept
{
    for (const SettingDescriptor& descriptor : kSettingDescriptors)
    {
        if (id == descriptor.Id)
        {
            return &descriptor;
        }
    }
    return nullptr;
}
}
