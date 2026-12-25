#include "TheStars/Core/Camera.h"
#include "TheStars/Core/GenerationSettings.h"
#include "TheStars/Core/MathTypes.h"
#include "TheStars/Core/RenderSettings.h"
#include "TheStars/Core/SettingDescriptor.h"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <numbers>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using namespace TheStars;

int Failures = 0;

void Check(bool condition, const std::string& label)
{
    if (!condition)
    {
        ++Failures;
        std::cerr << "FAIL: " << label << '\n';
    }
}

bool Near(double a, double b, double tolerance = 1e-5)
{
    return std::fabs(a - b) <= tolerance;
}

bool NearVector(const Vector3& a, const Vector3& b, float tolerance = 1e-5F)
{
    return Near(a.X, b.X, tolerance) && Near(a.Y, b.Y, tolerance) && Near(a.Z, b.Z, tolerance);
}

struct ExpectedDescriptor
{
    std::string_view Id;
    SettingValueType Type;
    double DefaultValue;
    double Minimum;
    double Maximum;
    double UiDefaultValue;
    double UiMinimum;
    double UiMaximum;
    std::string_view Unit;
    bool RequiresRegeneration;
    std::string_view UiStringId;
    std::vector<std::int64_t> EnumValues;
};

ExpectedDescriptor FloatExpected(
    std::string_view id, double def, double minV, double maxV,
    std::string_view unit, bool regen, std::string_view uiStr)
{
    return ExpectedDescriptor{id, SettingValueType::Float, def, minV, maxV, def, minV, maxV, unit, regen, uiStr, {}};
}

std::vector<ExpectedDescriptor> MakeExpectedDescriptors()
{
    return {
        ExpectedDescriptor{"generation.algorithmVersion", SettingValueType::Integer, 1, 1, 1, 1, 1, 1, "", true, "", {}},
        ExpectedDescriptor{"generation.seed", SettingValueType::Integer, 12345, 0, 2147483647, 12345, 0, 99999, "", true, "generation.seed", {}},
        ExpectedDescriptor{"generation.count", SettingValueType::Integer, 50000, 1, 500000, 50000, 1000, 100000, "", true, "generation.size", {}},
        FloatExpected("generation.minMagnitude", -1.0, -2.0, 3.0, "", true, "generation.minMagnitude"),
        FloatExpected("generation.maxMagnitude", 10.0, 5.0, 12.0, "", true, "generation.maxMagnitude"),
        ExpectedDescriptor{"generation.heroCount", SettingValueType::Integer, 128, 16, 1024, 128, 16, 1024, "", true, "generation.heroCount", {}},
        FloatExpected("generation.mainSequenceStrength", 0.8, 0.0, 1.0, "", true, "generation.mainSequence"),
        FloatExpected("generation.redGiantFrequency", 0.05, 0.0, 1.0, "", true, "generation.redGiant"),
        FloatExpected("generation.colorSaturation", 1.0, 0.5, 4.0, "", true, "generation.colorSaturation"),
        FloatExpected("generation.magnitudeBias", 0.25, 0.02, 0.5, "", true, "generation.magnitudeBias"),
        FloatExpected("generation.populationBias", 0.0, -1.0, 1.0, "", true, "generation.populationBias"),
        FloatExpected("generation.clustering", 0.6, 0.0, 1.0, "", true, "generation.clustering"),
        FloatExpected("generation.discFlatness", 0.85, 0.0, 1.0, "", true, "generation.discFlatness"),
        FloatExpected("generation.discFalloff", 3.0, 0.5, 10.0, "", true, "generation.discFalloff"),
        FloatExpected("generation.bandBoost", 0.0, 0.0, 10.0, "", true, "generation.bandBoost"),
        FloatExpected("generation.bandSharpness", 20.0, 1.0, 50.0, "", true, "generation.bandSharpness"),
        FloatExpected("generation.bulgeIntensity", 5.0, 0.0, 20.0, "", true, "generation.bulgeIntensity"),
        FloatExpected("generation.bulgeWidth", 0.50, 0.01, 1.57, "", true, "generation.bulgeWidth"),
        FloatExpected("generation.bulgeHeight", 0.50, 0.01, 1.0, "", true, "generation.bulgeHeight"),
        FloatExpected("generation.bulgeSoftness", 0.0, 0.0, 1.0, "", true, "generation.bulgeSoftness"),
        FloatExpected("generation.bulgeNoiseScale", 20.0, 0.0, 100.0, "", true, "generation.bulgeNoiseScale"),
        FloatExpected("generation.bulgeNoiseStrength", 0.0, 0.0, 1.0, "", true, "generation.bulgeNoiseStrength"),

        FloatExpected("render.exposure", 3.0, -2.0, 8.0, "EV", false, "render.exposure"),
        ExpectedDescriptor{"render.starSizeMode", SettingValueType::Enumeration, 1, 0, 1, 1, 0, 1, "", false, "render.starSizeMode", {0, 1}},
        FloatExpected("render.angularSigma", 1.0, 1.0, 2.0, "arcmin", false, "render.starSoftness"),
        FloatExpected("render.legacyPixelSigma", 0.5, 0.5, 4.0, "px", false, "render.starSoftness"),
        ExpectedDescriptor{"render.bloomThreshold", SettingValueType::Float, 0.08, 0.0, 0.1, 8.0, 0.0, 10.0, "linear", false, "render.bloomThreshold", {}},
        ExpectedDescriptor{"render.bloomIntensity", SettingValueType::Float, 0.5, 0.0, 2.0, 1.0, 0.0, 2.0, "linear", false, "render.bloomIntensity", {}},
        ExpectedDescriptor{"render.bloomMode", SettingValueType::Enumeration, 1, 0, 1, 1, 0, 1, "", false, "render.bloomMode", {0, 1}},
        ExpectedDescriptor{"render.toneMapping", SettingValueType::Enumeration, 1, 0, 1, 1, 0, 1, "", false, "render.toneMapping", {0, 1}},
        ExpectedDescriptor{"render.outputTransform", SettingValueType::Enumeration, 1, 0, 1, 1, 0, 1, "", false, "render.outputTransform", {0, 1}},
        FloatExpected("render.extinctionPreview", 0.0, 0.0, 2.0, "", false, "render.extinction"),
        FloatExpected("render.dimmingPreview", 0.0, 0.0, 2.0, "", false, "render.dimming"),
        FloatExpected("catalog.rotationX", 0.0, 0.0, 360.0, "deg", false, "render.rotationX"),
        FloatExpected("catalog.rotationY", 0.0, 0.0, 360.0, "deg", false, "render.rotationY"),
        FloatExpected("catalog.rotationZ", 0.0, 0.0, 360.0, "deg", false, "render.rotationZ"),
        ExpectedDescriptor{"catalog.readOnly", SettingValueType::Boolean, 0, 0, 1, 0, 0, 1, "", false, "catalog.readOnly", {}},

        ExpectedDescriptor{"export.faceSize", SettingValueType::Enumeration, 1024, 256, 4096, 1024, 256, 4096, "px", false, "export.faceSize", {256, 512, 1024, 2048, 4096}},
        ExpectedDescriptor{"export.format", SettingValueType::Enumeration, 0, 0, 0, 0, 0, 0, "", false, "export.format", {0}},
        ExpectedDescriptor{"export.includeRecipe", SettingValueType::Boolean, 1, 0, 1, 1, 0, 1, "", false, "export.includeRecipe", {}},
        ExpectedDescriptor{"performance.gpuTimings", SettingValueType::Boolean, 1, 0, 1, 1, 0, 1, "", false, "performance.gpuTimings", {}},
        ExpectedDescriptor{"application.vsync", SettingValueType::Boolean, 1, 0, 1, 1, 0, 1, "", false, "settings.vsync", {}},
        ExpectedDescriptor{"application.uiScale", SettingValueType::Enumeration, 100, 100, 200, 100, 100, 200, "", false, "settings.uiScale", {100, 125, 150, 200}},
        FloatExpected("camera.verticalFov", 60.0, 1.0, 100.0, "deg", false, "")
    };
}

void CheckDescriptorMatches(const SettingDescriptor& actual, const ExpectedDescriptor& expected)
{
    const std::string id(expected.Id);
    Check(actual.Id != nullptr && expected.Id == actual.Id, "Id match " + id);
    Check(actual.Type == expected.Type, "Type match " + id);
    Check(Near(actual.DefaultValue, expected.DefaultValue, 1e-12), "DefaultValue match " + id);
    Check(Near(actual.Minimum, expected.Minimum, 1e-12), "Minimum match " + id);
    Check(Near(actual.Maximum, expected.Maximum, 1e-12), "Maximum match " + id);
    Check(Near(actual.UiDefaultValue, expected.UiDefaultValue, 1e-12), "UiDefaultValue match " + id);
    Check(Near(actual.UiMinimum, expected.UiMinimum, 1e-12), "UiMinimum match " + id);
    Check(Near(actual.UiMaximum, expected.UiMaximum, 1e-12), "UiMaximum match " + id);
    Check(actual.Unit != nullptr && expected.Unit == actual.Unit, "Unit match " + id);
    Check(actual.RequiresRegeneration == expected.RequiresRegeneration, "RequiresRegeneration match " + id);
    Check(actual.UiStringId != nullptr && expected.UiStringId == actual.UiStringId, "UiStringId match " + id);
    Check(actual.EnumValueCount == expected.EnumValues.size(), "EnumValueCount match " + id);
    if (actual.EnumValueCount == expected.EnumValues.size())
    {
        for (std::size_t i = 0; i < actual.EnumValueCount; ++i)
        {
            Check(actual.EnumValues[i] == expected.EnumValues[i], "EnumValues element match " + id);
        }
    }
}

void CheckGenerationFieldDefault(int value, std::string_view descriptorId)
{
    const SettingDescriptor* descriptor = FindSettingDescriptor(descriptorId);
    Check(descriptor != nullptr && Near(descriptor->DefaultValue, value, 1e-12), "Generation int default matches struct " + std::string(descriptorId));
}

void CheckGenerationFieldDefault(float value, std::string_view descriptorId)
{
    const SettingDescriptor* descriptor = FindSettingDescriptor(descriptorId);
    Check(descriptor != nullptr && Near(descriptor->DefaultValue, static_cast<double>(value), 1e-6), "Generation float default matches struct " + std::string(descriptorId));
}
}

int main()
{
    using namespace TheStars;

    const GenerationSettings gen{};
    Check(gen.AlgorithmVersion == 1 && gen.Seed == 12345 && gen.Count == 50000, "Generation defaults version/seed/count");
    Check(Near(gen.MinMagnitude, -1.0) && Near(gen.MaxMagnitude, 10.0) && gen.HeroCount == 128, "Generation defaults magnitude/hero");
    Check(Near(gen.MainSequenceStrength, 0.8) && Near(gen.RedGiantFrequency, 0.05) && Near(gen.ColorSaturation, 1.0), "Generation defaults main sequence/red giant/saturation");
    Check(Near(gen.MagnitudeBias, 0.25) && Near(gen.PopulationBias, 0.0) && Near(gen.Clustering, 0.6), "Generation defaults bias/clustering");
    Check(Near(gen.DiscFlatness, 0.85) && Near(gen.DiscFalloff, 3.0) && Near(gen.BandBoost, 0.0) && Near(gen.BandSharpness, 20.0), "Generation defaults disc/band");
    Check(Near(gen.BulgeIntensity, 5.0) && Near(gen.BulgeWidth, 0.50) && Near(gen.BulgeHeight, 0.50), "Generation defaults bulge intensity/width/height");
    Check(Near(gen.BulgeSoftness, 0.0) && Near(gen.BulgeNoiseScale, 20.0) && Near(gen.BulgeNoiseStrength, 0.0), "Generation defaults bulge softness/noise");
    Check(gen.IsFinite(), "Default GenerationSettings IsFinite");
    Check(!GenerationSettings{1, 1, 1, std::numeric_limits<float>::quiet_NaN()}.IsFinite(), "GenerationSettings NaN rejected by IsFinite");

    CheckGenerationFieldDefault(gen.AlgorithmVersion, "generation.algorithmVersion");
    CheckGenerationFieldDefault(gen.Seed, "generation.seed");
    CheckGenerationFieldDefault(gen.Count, "generation.count");
    CheckGenerationFieldDefault(gen.MinMagnitude, "generation.minMagnitude");
    CheckGenerationFieldDefault(gen.MaxMagnitude, "generation.maxMagnitude");
    CheckGenerationFieldDefault(gen.HeroCount, "generation.heroCount");
    CheckGenerationFieldDefault(gen.MainSequenceStrength, "generation.mainSequenceStrength");
    CheckGenerationFieldDefault(gen.RedGiantFrequency, "generation.redGiantFrequency");
    CheckGenerationFieldDefault(gen.ColorSaturation, "generation.colorSaturation");
    CheckGenerationFieldDefault(gen.MagnitudeBias, "generation.magnitudeBias");
    CheckGenerationFieldDefault(gen.PopulationBias, "generation.populationBias");
    CheckGenerationFieldDefault(gen.Clustering, "generation.clustering");
    CheckGenerationFieldDefault(gen.DiscFlatness, "generation.discFlatness");
    CheckGenerationFieldDefault(gen.DiscFalloff, "generation.discFalloff");
    CheckGenerationFieldDefault(gen.BandBoost, "generation.bandBoost");
    CheckGenerationFieldDefault(gen.BandSharpness, "generation.bandSharpness");
    CheckGenerationFieldDefault(gen.BulgeIntensity, "generation.bulgeIntensity");
    CheckGenerationFieldDefault(gen.BulgeWidth, "generation.bulgeWidth");
    CheckGenerationFieldDefault(gen.BulgeHeight, "generation.bulgeHeight");
    CheckGenerationFieldDefault(gen.BulgeSoftness, "generation.bulgeSoftness");
    CheckGenerationFieldDefault(gen.BulgeNoiseScale, "generation.bulgeNoiseScale");
    CheckGenerationFieldDefault(gen.BulgeNoiseStrength, "generation.bulgeNoiseStrength");

    GenerationSettings modifiedGen = gen;
    modifiedGen.RedGiantFrequency = 0.5F;
    Check(modifiedGen != gen && !(modifiedGen == gen), "GenerationSettings equality inequality");

    const GenerationRecipe recipe{};
    Check(recipe.SchemaVersion == 1 && recipe.AlgorithmVersion == 1 && recipe.Settings == gen, "GenerationRecipe defaults");
    GenerationRecipe modifiedRecipe = recipe;
    modifiedRecipe.SchemaVersion = 2;
    Check(modifiedRecipe != recipe, "GenerationRecipe inequality");

    const RenderSettings render{};
    Check(Near(render.Exposure, 3.0) && render.SizeMode == StarSizeMode::Legacy, "Render defaults exposure and size mode");
    const SettingDescriptor* modeDefaultDescriptor = FindSettingDescriptor("render.starSizeMode");
    Check(modeDefaultDescriptor != nullptr && Near(modeDefaultDescriptor->DefaultValue, static_cast<double>(render.SizeMode), 1e-12),
          "render.starSizeMode descriptor default matches RenderSettings default");
    Check(Near(render.AngularSigma, 1.0) && Near(render.LegacyPixelSigma, 0.5), "Render defaults both sigma fields");
    Check(Near(render.BloomThreshold, 0.08) && Near(render.BloomIntensity, 0.5), "Render linear bloom defaults");
    Check(render.Bloom == BloomMode::SoftHdr && render.Tonemapping == ToneMapping::ACES && render.Output == OutputTransform::Srgb, "Render enum defaults");
    Check(Near(render.ExtinctionPreview, 0.0) && Near(render.DimmingPreview, 0.0) && render.IsFinite(), "Render preview defaults and IsFinite");
    RenderSettings nanRender = render;
    nanRender.BloomIntensity = std::numeric_limits<float>::infinity();
    Check(!nanRender.IsFinite(), "RenderSettings IsFinite rejects infinity");

    Check(static_cast<int>(StarSizeMode::Angular) == 0 && static_cast<int>(StarSizeMode::Legacy) == 1, "StarSizeMode underlying values");
    Check(static_cast<int>(BloomMode::Classic) == 0 && static_cast<int>(BloomMode::SoftHdr) == 1, "BloomMode underlying values");
    Check(static_cast<int>(ToneMapping::Off) == 0 && static_cast<int>(ToneMapping::ACES) == 1, "ToneMapping underlying values");
    Check(static_cast<int>(OutputTransform::Linear) == 0 && static_cast<int>(OutputTransform::Srgb) == 1, "OutputTransform underlying values");

    Check(Near(BloomThresholdToUi(0.08F), 8.0, 1e-5) && Near(BloomThresholdFromUi(8.0F), 0.08, 1e-6), "Bloom threshold UI mapping");
    Check(Near(BloomThresholdFromUi(10.0F), 0.1, 1e-6) && Near(BloomThresholdToUi(0.0F), 0.0), "Bloom threshold UI bounds");
    Check(Near(BloomIntensityToUi(0.5F), 1.0) && Near(BloomIntensityFromUi(1.0F), 0.5), "Bloom intensity UI mapping default");
    Check(Near(BloomIntensityFromUi(2.0F), 2.0) && Near(BloomIntensityToUi(2.0F), 2.0), "Bloom intensity UI mapping upper bound");

    const std::vector<ExpectedDescriptor> expected = MakeExpectedDescriptors();
    Check(expected.size() == 44, "Expected descriptor table has 44 entries");
    const auto all = AllSettingDescriptors();
    Check(all.size() == 44, "AllSettingDescriptors returns 44 descriptors");

    std::set<std::string_view> seenIds;
    bool allInvariantsHold = true;
    for (const SettingDescriptor& descriptor : all)
    {
        if (!seenIds.insert(descriptor.Id).second)
        {
            allInvariantsHold = false;
        }
        if (!(descriptor.Minimum <= descriptor.DefaultValue && descriptor.DefaultValue <= descriptor.Maximum
            && descriptor.UiMinimum <= descriptor.UiDefaultValue && descriptor.UiDefaultValue <= descriptor.UiMaximum
            && descriptor.Id != nullptr && descriptor.Unit != nullptr && descriptor.UiStringId != nullptr))
        {
            allInvariantsHold = false;
        }
        if (descriptor.Type == SettingValueType::Enumeration)
        {
            if (descriptor.EnumValueCount == 0 || descriptor.EnumValueCount > 5)
            {
                allInvariantsHold = false;
            }
            bool defaultInEnum = false;
            for (std::size_t i = 0; i < descriptor.EnumValueCount; ++i)
            {
                if (static_cast<double>(descriptor.EnumValues[i]) == descriptor.DefaultValue)
                {
                    defaultInEnum = true;
                }
            }
            if (!defaultInEnum)
            {
                allInvariantsHold = false;
            }
        }
    }
    Check(allInvariantsHold, "Descriptor range/uniqueness/enum invariants hold across all 44 entries");
    Check(seenIds.size() == 44, "No duplicate setting IDs");

    std::set<std::string_view> expectedIds;
    for (const ExpectedDescriptor& item : expected)
    {
        expectedIds.insert(item.Id);
        const SettingDescriptor* actual = FindSettingDescriptor(item.Id);
        Check(actual != nullptr, "FindSettingDescriptor found " + std::string(item.Id));
        if (actual != nullptr)
        {
            CheckDescriptorMatches(*actual, item);
        }
    }
    for (const SettingDescriptor& descriptor : all)
    {
        Check(expectedIds.count(descriptor.Id) == 1, "Enumerated ID in expected set " + std::string(descriptor.Id));
    }

    Check(FindSettingDescriptor("does.not.exist") == nullptr, "Unknown setting ID returns nullptr");
    Check(FindSettingDescriptor("") == nullptr, "Empty setting ID returns nullptr");
    Check(FindSettingDescriptor("export.fov") == nullptr && FindSettingDescriptor("export.faceSuffixes") == nullptr && FindSettingDescriptor("export.outputFolder") == nullptr, "Fixed/path export entries excluded");
    Check(FindSettingDescriptor("render.enableStarfield") == nullptr && FindSettingDescriptor("render.enabled") == nullptr && FindSettingDescriptor("starfield.enabled") == nullptr, "No starfield enable setting descriptor");

    const Camera defaultCamera{};
    Check(NearVector(defaultCamera.Right, Vector3{1.0F, 0.0F, 0.0F}), "Camera default Right");
    Check(NearVector(defaultCamera.Up, Vector3{0.0F, 1.0F, 0.0F}), "Camera default Up");
    Check(NearVector(defaultCamera.Forward, Vector3{0.0F, 0.0F, 1.0F}), "Camera default Forward");
    Check(Near(defaultCamera.VerticalFovRadians, std::numbers::pi_v<double> / 3.0, 1e-6), "Camera default vertical FOV in radians (60 deg)");
    Check(defaultCamera.IsFinite() && defaultCamera.IsOrthonormal(), "Default Camera finite and orthonormal");

    const ViewportCameraState defaultViewport{};
    Check(defaultViewport.YawDegrees == 0.0F && defaultViewport.PitchDegrees == 0.0F && defaultViewport.VerticalFovDegrees == 60.0F, "ViewportCameraState degree defaults");
    Check(defaultViewport.IsFinite(), "Default ViewportCameraState IsFinite");
    const Camera fromDefaultViewport = defaultViewport.ToCamera();
    Check(NearVector(fromDefaultViewport.Right, defaultCamera.Right) && NearVector(fromDefaultViewport.Up, defaultCamera.Up) && NearVector(fromDefaultViewport.Forward, defaultCamera.Forward), "Default viewport conversion basis");
    Check(Near(fromDefaultViewport.VerticalFovRadians, defaultCamera.VerticalFovRadians, 1e-6), "Default viewport conversion FOV");

    const Camera yaw90 = ViewportCameraState{90.0F, 0.0F, 90.0F}.ToCamera();
    Check(NearVector(yaw90.Right, Vector3{0.0F, 0.0F, -1.0F}) && NearVector(yaw90.Up, Vector3{0.0F, 1.0F, 0.0F}) && NearVector(yaw90.Forward, Vector3{1.0F, 0.0F, 0.0F}), "Yaw +90 degrees basis");
    Check(Near(yaw90.VerticalFovRadians, std::numbers::pi_v<double> / 2.0, 1e-6) && yaw90.IsOrthonormal(), "Yaw +90 FOV radians and orthonormality");

    const Camera pitch30 = ViewportCameraState{0.0F, 30.0F, 90.0F}.ToCamera();
    const float cos30 = static_cast<float>(std::cos(std::numbers::pi_v<double> / 6.0));
    Check(NearVector(pitch30.Forward, Vector3{0.0F, 0.5F, cos30}) && NearVector(pitch30.Up, Vector3{0.0F, cos30, -0.5F}) && NearVector(pitch30.Right, Vector3{1.0F, 0.0F, 0.0F}), "Pitch +30 tilts toward +Y");
    Check(pitch30.IsOrthonormal(), "Pitch +30 orthonormal");

    const Camera oblique = ViewportCameraState{-123.0F, 41.0F, 45.0F}.ToCamera();
    Check(oblique.IsOrthonormal() && Near(oblique.VerticalFovRadians, std::numbers::pi_v<double> / 4.0, 1e-6), "Oblique viewport conversion orthonormal and FOV pi/4");

    Camera scaledRight = defaultCamera;
    scaledRight.Right = Vector3{2.0F, 0.0F, 0.0F};
    Check(!scaledRight.IsOrthonormal(), "IsOrthonormal rejects non-unit basis vector");
    Camera nonPerpendicular = defaultCamera;
    nonPerpendicular.Up = Vector3{1.0F, 0.0F, 0.0F};
    Check(!nonPerpendicular.IsOrthonormal(), "IsOrthonormal rejects non-perpendicular basis");
    Camera leftHanded = defaultCamera;
    leftHanded.Forward = Vector3{0.0F, 0.0F, -1.0F};
    Check(!leftHanded.IsOrthonormal(), "IsOrthonormal rejects left-handed basis");
    Camera nanCamera = defaultCamera;
    nanCamera.Forward.X = std::numeric_limits<float>::quiet_NaN();
    Check(!nanCamera.IsFinite() && !nanCamera.IsOrthonormal(), "Camera IsFinite and IsOrthonormal reject NaN");
    Camera infFovCamera = defaultCamera;
    infFovCamera.VerticalFovRadians = std::numeric_limits<float>::infinity();
    Check(!infFovCamera.IsFinite(), "Camera IsFinite rejects infinite FOV");
    Check(!ViewportCameraState{std::numeric_limits<float>::infinity(), 0.0F, 60.0F}.IsFinite(), "ViewportCameraState IsFinite rejects infinity");

    if (Failures != 0)
    {
        std::cerr << Failures << " SettingsContractTests checks failed\n";
        return 1;
    }

    std::cout << "SettingsContractTests: all checks passed (44 descriptors)\n";
    return 0;
}
