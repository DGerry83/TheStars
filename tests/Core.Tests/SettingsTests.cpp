#include "TheStars/Core/GenerationSettings.h"
#include "TheStars/Core/GenerationSettingsValidator.h"
#include "TheStars/Core/RenderSettings.h"
#include "TheStars/Core/RenderSettingsValidator.h"
#include "TheStars/Core/SettingDescriptor.h"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <numbers>
#include <string>
#include <string_view>

namespace
{
using namespace TheStars;

int Failures = 0;
int Checks = 0;

void Check(bool condition, const std::string& label)
{
    ++Checks;
    if (!condition)
    {
        ++Failures;
        std::cerr << "FAIL: " << label << '\n';
    }
}

bool IsAscii(const std::string& text)
{
    for (const unsigned char ch : text)
    {
        if (ch > 127)
        {
            return false;
        }
    }
    return true;
}

std::size_t CountFieldErrors(const ValidationReport& report, std::string_view field)
{
    std::size_t count = 0;
    for (const Error& error : report.Errors)
    {
        if (error.Field.has_value() && *error.Field == field)
        {
            ++count;
        }
    }
    return count;
}

bool HasUniqueFields(const ValidationReport& report)
{
    for (std::size_t i = 0; i < report.Errors.size(); ++i)
    {
        if (!report.Errors[i].Field.has_value())
        {
            return false;
        }
        for (std::size_t j = i + 1; j < report.Errors.size(); ++j)
        {
            if (report.Errors[j].Field == report.Errors[i].Field)
            {
                return false;
            }
        }
    }
    return true;
}

void CheckCommonReport(const ValidationReport& report, std::string_view expectedSource, const std::string& label)
{
    Check(report.Source == expectedSource, label + " Source");
    Check(report.AcceptedCount == 0 && report.RejectedCount == 0, label + " counts stay zero");
    Check(report.Warnings.empty(), label + " has no warnings");
    Check(HasUniqueFields(report), label + " has at most one error per field");
    for (const Error& error : report.Errors)
    {
        Check(error.Code == ErrorCode::InvalidSettings, label + " error code InvalidSettings");
        Check(error.Field.has_value() && !error.Field->empty(), label + " error field present");
        Check(!error.Message.empty() && IsAscii(error.Message), label + " message non-empty ASCII");
    }
}

void ExpectValid(const ValidationReport& report, std::string_view source, const std::string& label)
{
    CheckCommonReport(report, source, label);
    Check(report.IsValid() && !report.HasErrors() && report.ErrorCount() == 0, label + " valid");
}

void ExpectOnlyFieldError(const ValidationReport& report, std::string_view source, std::string_view field, const std::string& label)
{
    CheckCommonReport(report, source, label);
    Check(!report.IsValid() && report.HasErrors(), label + " invalid");
    Check(report.ErrorCount() == 1 && CountFieldErrors(report, field) == 1, label + " single field error on " + std::string(field));
}

void ExpectFieldError(const ValidationReport& report, std::string_view source, std::string_view field, const std::string& label)
{
    CheckCommonReport(report, source, label);
    Check(report.HasErrors() && CountFieldErrors(report, field) == 1, label + " field error on " + std::string(field));
}

struct GenFloatCase
{
    const char* Id;
    float GenerationSettings::* Member;
};

struct GenIntCase
{
    const char* Id;
    int GenerationSettings::* Member;
};

struct RenderFloatCase
{
    const char* Id;
    float RenderSettings::* Member;
};

void TestGenerationNumericFields()
{
    const GenFloatCase floats[] = {
        {"generation.minMagnitude", &GenerationSettings::MinMagnitude},
        {"generation.maxMagnitude", &GenerationSettings::MaxMagnitude},
        {"generation.mainSequenceStrength", &GenerationSettings::MainSequenceStrength},
        {"generation.redGiantFrequency", &GenerationSettings::RedGiantFrequency},
        {"generation.colorSaturation", &GenerationSettings::ColorSaturation},
        {"generation.magnitudeBias", &GenerationSettings::MagnitudeBias},
        {"generation.populationBias", &GenerationSettings::PopulationBias},
        {"generation.clustering", &GenerationSettings::Clustering},
        {"generation.discFlatness", &GenerationSettings::DiscFlatness},
        {"generation.discFalloff", &GenerationSettings::DiscFalloff},
        {"generation.bandBoost", &GenerationSettings::BandBoost},
        {"generation.bandSharpness", &GenerationSettings::BandSharpness},
        {"generation.bulgeIntensity", &GenerationSettings::BulgeIntensity},
        {"generation.bulgeWidth", &GenerationSettings::BulgeWidth},
        {"generation.bulgeHeight", &GenerationSettings::BulgeHeight},
        {"generation.bulgeSoftness", &GenerationSettings::BulgeSoftness},
        {"generation.bulgeNoiseScale", &GenerationSettings::BulgeNoiseScale},
        {"generation.bulgeNoiseStrength", &GenerationSettings::BulgeNoiseStrength},
    };

    const float nonFinite[] = {
        std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::infinity(),
        -std::numeric_limits<float>::infinity(),
    };

    for (const GenFloatCase& item : floats)
    {
        const SettingDescriptor* d = FindSettingDescriptor(item.Id);
        Check(d != nullptr, std::string(item.Id) + " descriptor exists");
        if (d == nullptr)
        {
            continue;
        }
        const float minValue = static_cast<float>(d->Minimum);
        const float maxValue = static_cast<float>(d->Maximum);
        const std::string label(item.Id);

        GenerationSettings atMin{};
        atMin.*(item.Member) = minValue;
        ExpectValid(GenerationSettingsValidator::Validate(atMin), "generation", label + " min boundary");

        GenerationSettings atMax{};
        atMax.*(item.Member) = maxValue;
        ExpectValid(GenerationSettingsValidator::Validate(atMax), "generation", label + " max boundary");

        GenerationSettings below{};
        below.*(item.Member) = std::nextafter(minValue, -std::numeric_limits<float>::infinity());
        ExpectOnlyFieldError(GenerationSettingsValidator::Validate(below), "generation", item.Id, label + " below min");

        GenerationSettings above{};
        above.*(item.Member) = std::nextafter(maxValue, std::numeric_limits<float>::infinity());
        ExpectOnlyFieldError(GenerationSettingsValidator::Validate(above), "generation", item.Id, label + " above max");

        for (const float bad : nonFinite)
        {
            GenerationSettings s{};
            s.*(item.Member) = bad;
            ExpectOnlyFieldError(GenerationSettingsValidator::Validate(s), "generation", item.Id, label + " non-finite");
        }
    }

    const GenIntCase integers[] = {
        {"generation.algorithmVersion", &GenerationSettings::AlgorithmVersion},
        {"generation.seed", &GenerationSettings::Seed},
        {"generation.count", &GenerationSettings::Count},
        {"generation.heroCount", &GenerationSettings::HeroCount},
    };
    for (const GenIntCase& item : integers)
    {
        const SettingDescriptor* d = FindSettingDescriptor(item.Id);
        Check(d != nullptr, std::string(item.Id) + " int descriptor exists");
        if (d == nullptr)
        {
            continue;
        }
        const std::string label(item.Id);
        GenerationSettings atMax{};
        atMax.*(item.Member) = static_cast<int>(d->Maximum);
        ExpectValid(GenerationSettingsValidator::Validate(atMax), "generation", label + " int max");

        GenerationSettings below{};
        below.*(item.Member) = static_cast<int>(static_cast<std::int64_t>(d->Minimum) - 1);
        ExpectOnlyFieldError(GenerationSettingsValidator::Validate(below), "generation", item.Id, label + " below min");

        if (static_cast<std::int64_t>(d->Maximum) < std::numeric_limits<int>::max())
        {
            GenerationSettings above{};
            above.*(item.Member) = static_cast<int>(static_cast<std::int64_t>(d->Maximum) + 1);
            ExpectFieldError(GenerationSettingsValidator::Validate(above), "generation", item.Id, label + " above max");
        }

        GenerationSettings negative{};
        negative.*(item.Member) = -1;
        ExpectOnlyFieldError(GenerationSettingsValidator::Validate(negative), "generation", item.Id, label + " negative");
    }

    GenerationSettings seedMin{};
    seedMin.Seed = 0;
    ExpectValid(GenerationSettingsValidator::Validate(seedMin), "generation", "seed zero min");

    GenerationSettings heroMin{};
    heroMin.HeroCount = 16;
    ExpectValid(GenerationSettingsValidator::Validate(heroMin), "generation", "heroCount min 16");

    GenerationSettings algoZero{};
    algoZero.AlgorithmVersion = 0;
    ExpectOnlyFieldError(GenerationSettingsValidator::Validate(algoZero), "generation", "generation.algorithmVersion", "algorithmVersion 0 rejected");
    algoZero.AlgorithmVersion = 2;
    ExpectOnlyFieldError(GenerationSettingsValidator::Validate(algoZero), "generation", "generation.algorithmVersion", "algorithmVersion 2 rejected");
}

void TestGenerationCrossFieldAndCanonicalCount()
{
    GenerationSettings defaults{};
    ExpectValid(GenerationSettingsValidator::Validate(defaults), "generation", "default generation settings");

    GenerationSettings lowCanonical{};
    lowCanonical.Count = 64;
    lowCanonical.HeroCount = 16;
    ExpectValid(GenerationSettingsValidator::Validate(lowCanonical), "generation", "Count 64 HeroCount 16 low canonical boundary");

    lowCanonical.Count = 999;
    ExpectValid(GenerationSettingsValidator::Validate(lowCanonical), "generation", "Count 999 canonical below UI min");

    lowCanonical.Count = 1;
    ExpectOnlyFieldError(GenerationSettingsValidator::Validate(lowCanonical), "generation", "generation.heroCount", "Count 1 passes canonical count range but fails hero ratio");

    lowCanonical.Count = 0;
    lowCanonical.HeroCount = 16;
    ExpectOnlyFieldError(GenerationSettingsValidator::Validate(lowCanonical), "generation", "generation.count", "Count 0 fails canonical count only");

    lowCanonical.Count = 63;
    lowCanonical.HeroCount = 15;
    ExpectOnlyFieldError(GenerationSettingsValidator::Validate(lowCanonical), "generation", "generation.heroCount", "HeroCount below 16 fails hero bounds");

    lowCanonical.Count = 64;
    lowCanonical.HeroCount = 17;
    ExpectOnlyFieldError(GenerationSettingsValidator::Validate(lowCanonical), "generation", "generation.heroCount", "HeroCount 17 exceeds Count 64 / 4");

    lowCanonical.Count = 63;
    lowCanonical.HeroCount = 16;
    ExpectOnlyFieldError(GenerationSettingsValidator::Validate(lowCanonical), "generation", "generation.heroCount", "HeroCount 16 exceeds integer 63 / 4");

    GenerationSettings canonicalMax{};
    canonicalMax.Count = 500000;
    canonicalMax.HeroCount = 1024;
    ExpectValid(GenerationSettingsValidator::Validate(canonicalMax), "generation", "canonical max Count 500000");

    canonicalMax.Count = 500001;
    ExpectOnlyFieldError(GenerationSettingsValidator::Validate(canonicalMax), "generation", "generation.count", "Count above canonical max");

    GenerationSettings aboveUiMax{};
    aboveUiMax.Count = 150000;
    aboveUiMax.HeroCount = 1024;
    aboveUiMax.Seed = 2000000;
    ExpectValid(GenerationSettingsValidator::Validate(aboveUiMax), "generation", "above UI count and seed canonical valid");

    GenerationSettings ratio{};
    ratio.Count = 4096;
    ratio.HeroCount = 1024;
    ExpectValid(GenerationSettingsValidator::Validate(ratio), "generation", "HeroCount exactly Count/4 valid");
    ratio.Count = 4095;
    ExpectOnlyFieldError(GenerationSettingsValidator::Validate(ratio), "generation", "generation.heroCount", "HeroCount 1024 exceeds 4095/4");

    GenerationSettings closeMagnitudes{};
    closeMagnitudes.MinMagnitude = 2.5F;
    closeMagnitudes.MaxMagnitude = 5.0F;
    ExpectValid(GenerationSettingsValidator::Validate(closeMagnitudes), "generation", "magnitudes 2.5 and 5 satisfy 1.17 separation");

    closeMagnitudes.MinMagnitude = 3.0F;
    closeMagnitudes.MaxMagnitude = 4.5F;
    const ValidationReport closeReport = GenerationSettingsValidator::Validate(closeMagnitudes);
    ExpectFieldError(closeReport, "generation", "generation.maxMagnitude", "MaxMagnitude below canonical 5 min reports maxMagnitude field");

    closeMagnitudes.MaxMagnitude = 2.0F;
    ExpectFieldError(GenerationSettingsValidator::Validate(closeMagnitudes), "generation", "generation.maxMagnitude", "inverted MaxMagnitude reports maxMagnitude field");
}

void TestRecipeValidation()
{
    GenerationRecipe recipe{};
    ExpectValid(GenerationSettingsValidator::Validate(recipe), "recipe", "default recipe");

    recipe.SchemaVersion = 0;
    ExpectOnlyFieldError(GenerationSettingsValidator::Validate(recipe), "recipe", "recipe.schemaVersion", "recipe schema 0");
    recipe.SchemaVersion = 2;
    ExpectOnlyFieldError(GenerationSettingsValidator::Validate(recipe), "recipe", "recipe.schemaVersion", "recipe schema 2");

    GenerationRecipe mismatch{};
    mismatch.AlgorithmVersion = 2;
    ExpectOnlyFieldError(GenerationSettingsValidator::Validate(mismatch), "recipe", "recipe.algorithmVersion", "recipe algorithm 2 with settings 1");

    mismatch = GenerationRecipe{};
    mismatch.Settings.AlgorithmVersion = 2;
    const ValidationReport mismatchReport = GenerationSettingsValidator::Validate(mismatch);
    CheckCommonReport(mismatchReport, "recipe", "settings algorithm mismatch report");
    Check(mismatchReport.ErrorCount() == 2
        && CountFieldErrors(mismatchReport, "recipe.algorithmVersion") == 1
        && CountFieldErrors(mismatchReport, "generation.algorithmVersion") == 1,
        "settings algorithm 2 with recipe algorithm 1 reports both fields");

    mismatch.AlgorithmVersion = 2;
    const ValidationReport bothTwo = GenerationSettingsValidator::Validate(mismatch);
    CheckCommonReport(bothTwo, "recipe", "both algorithm 2 report");
    Check(bothTwo.ErrorCount() == 2
        && CountFieldErrors(bothTwo, "recipe.algorithmVersion") == 1
        && CountFieldErrors(bothTwo, "generation.algorithmVersion") == 1,
        "both algorithm versions 2 report unsupported fields once each");

    GenerationRecipe badSettings{};
    badSettings.Settings.RedGiantFrequency = 1.5F;
    ExpectOnlyFieldError(GenerationSettingsValidator::Validate(badSettings), "recipe", "generation.redGiantFrequency", "recipe runs settings validation");

    GenerationRecipe unchanged{};
    unchanged.Settings.Count = 64;
    unchanged.Settings.HeroCount = 16;
    const GenerationRecipe before = unchanged;
    (void)GenerationSettingsValidator::Validate(unchanged);
    Check(unchanged == before, "recipe validation does not mutate input");
}

template <typename EnumT, typename Setter>
void TestEnumField(const char* id, Setter setter)
{
    const SettingDescriptor* d = FindSettingDescriptor(id);
    Check(d != nullptr, std::string(id) + " enum descriptor exists");
    if (d == nullptr)
    {
        return;
    }

    for (std::size_t i = 0; i < d->EnumValueCount; ++i)
    {
        RenderSettings valid{};
        setter(valid, d->EnumValues[i]);
        ExpectValid(RenderSettingsValidator::Validate(valid), "render", std::string(id) + " allowed enum value");
    }

    const std::int64_t invalidValues[] = {-100, -1, 2, 3, 17, std::numeric_limits<int>::max(), std::numeric_limits<int>::min()};
    for (const std::int64_t bad : invalidValues)
    {
        bool allowed = false;
        for (std::size_t i = 0; i < d->EnumValueCount; ++i)
        {
            if (d->EnumValues[i] == bad)
            {
                allowed = true;
            }
        }
        if (!allowed)
        {
            RenderSettings invalid{};
            setter(invalid, bad);
            ExpectOnlyFieldError(RenderSettingsValidator::Validate(invalid), "render", id, std::string(id) + " invalid enum value");
        }
    }
}

void TestRenderValidation()
{
    ExpectValid(RenderSettingsValidator::Validate(RenderSettings{}), "render", "default render settings");

    TestEnumField<StarSizeMode>("render.starSizeMode", [](RenderSettings& s, std::int64_t v) { s.SizeMode = static_cast<StarSizeMode>(v); });
    TestEnumField<BloomMode>("render.bloomMode", [](RenderSettings& s, std::int64_t v) { s.Bloom = static_cast<BloomMode>(v); });
    TestEnumField<ToneMapping>("render.toneMapping", [](RenderSettings& s, std::int64_t v) { s.Tonemapping = static_cast<ToneMapping>(v); });
    TestEnumField<OutputTransform>("render.outputTransform", [](RenderSettings& s, std::int64_t v) { s.Output = static_cast<OutputTransform>(v); });

    const RenderFloatCase floats[] = {
        {"render.exposure", &RenderSettings::Exposure},
        {"render.angularSigma", &RenderSettings::AngularSigma},
        {"render.legacyPixelSigma", &RenderSettings::LegacyPixelSigma},
        {"render.bloomThreshold", &RenderSettings::BloomThreshold},
        {"render.bloomIntensity", &RenderSettings::BloomIntensity},
        {"render.extinctionPreview", &RenderSettings::ExtinctionPreview},
        {"render.dimmingPreview", &RenderSettings::DimmingPreview},
    };
    const float nonFinite[] = {
        std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::infinity(),
        -std::numeric_limits<float>::infinity(),
    };

    for (const RenderFloatCase& item : floats)
    {
        const SettingDescriptor* d = FindSettingDescriptor(item.Id);
        Check(d != nullptr, std::string(item.Id) + " render descriptor exists");
        if (d == nullptr)
        {
            continue;
        }
        const float minValue = static_cast<float>(d->Minimum);
        const float maxValue = static_cast<float>(d->Maximum);
        const std::string label(item.Id);

        RenderSettings atMin{};
        atMin.*(item.Member) = minValue;
        ExpectValid(RenderSettingsValidator::Validate(atMin), "render", label + " min boundary");

        RenderSettings atMax{};
        atMax.*(item.Member) = maxValue;
        ExpectValid(RenderSettingsValidator::Validate(atMax), "render", label + " max boundary");

        RenderSettings below{};
        below.*(item.Member) = std::nextafter(minValue, -std::numeric_limits<float>::infinity());
        ExpectOnlyFieldError(RenderSettingsValidator::Validate(below), "render", item.Id, label + " below min");

        RenderSettings above{};
        above.*(item.Member) = std::nextafter(maxValue, std::numeric_limits<float>::infinity());
        ExpectOnlyFieldError(RenderSettingsValidator::Validate(above), "render", item.Id, label + " above max");

        for (const float bad : nonFinite)
        {
            RenderSettings s{};
            s.*(item.Member) = bad;
            ExpectOnlyFieldError(RenderSettingsValidator::Validate(s), "render", item.Id, label + " non-finite");
        }
    }

    RenderSettings bloomDisplay{};
    bloomDisplay.BloomThreshold = 8.0F;
    ExpectOnlyFieldError(RenderSettingsValidator::Validate(bloomDisplay), "render", "render.bloomThreshold", "bloom UI display 8 rejected as linear value");

    RenderSettings inactiveSigma{};
    inactiveSigma.LegacyPixelSigma = 4.0F;
    inactiveSigma.SizeMode = StarSizeMode::Angular;
    ExpectValid(RenderSettingsValidator::Validate(inactiveSigma), "render", "inactive legacy sigma still validated at bound");
    inactiveSigma.LegacyPixelSigma = 0.1F;
    ExpectOnlyFieldError(RenderSettingsValidator::Validate(inactiveSigma), "render", "render.legacyPixelSigma", "inactive legacy sigma out of range rejected");

    inactiveSigma.LegacyPixelSigma = 0.5F;
    inactiveSigma.Bloom = BloomMode::Classic;
    inactiveSigma.BloomThreshold = 0.05F;
    ExpectValid(RenderSettingsValidator::Validate(inactiveSigma), "render", "classic bloom threshold linear range");

    RenderSettings unchanged{};
    unchanged.Exposure = 0.0F;
    const RenderSettings before = unchanged;
    (void)RenderSettingsValidator::Validate(unchanged);
    Check(unchanged == before, "render validation does not mutate input");
}

void TestCameraValidation()
{
    const Camera defaults{};
    ExpectValid(RenderSettingsValidator::Validate(defaults), "camera", "default Camera");
    ExpectValid(RenderSettingsValidator::Validate(ViewportCameraState{37.0F, -23.0F, 80.0F}.ToCamera()), "camera", "oblique ToCamera basis");

    Camera c{};
    c.VerticalFovRadians = std::nextafter(0.0F, 1.0F);
    ExpectValid(RenderSettingsValidator::Validate(c), "camera", "tiny positive FOV inside open interval");

    c.VerticalFovRadians = std::nextafter(static_cast<float>(std::numbers::pi_v<double>), 0.0F);
    ExpectValid(RenderSettingsValidator::Validate(c), "camera", "float below pi inside open interval");

    c.VerticalFovRadians = 0.0F;
    ExpectOnlyFieldError(RenderSettingsValidator::Validate(c), "camera", "camera.verticalFovRadians", "FOV 0 rejected");
    c.VerticalFovRadians = -0.0F;
    ExpectOnlyFieldError(RenderSettingsValidator::Validate(c), "camera", "camera.verticalFovRadians", "FOV -0 rejected");
    c.VerticalFovRadians = -0.25F;
    ExpectOnlyFieldError(RenderSettingsValidator::Validate(c), "camera", "camera.verticalFovRadians", "negative FOV rejected");
    c.VerticalFovRadians = static_cast<float>(std::numbers::pi_v<double>);
    ExpectOnlyFieldError(RenderSettingsValidator::Validate(c), "camera", "camera.verticalFovRadians", "float pi rejected by double open bound");
    c.VerticalFovRadians = 3.2F;
    ExpectOnlyFieldError(RenderSettingsValidator::Validate(c), "camera", "camera.verticalFovRadians", "FOV above pi rejected");

    for (const float bad : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity()})
    {
        c.VerticalFovRadians = bad;
        ExpectOnlyFieldError(RenderSettingsValidator::Validate(c), "camera", "camera.verticalFovRadians", "non-finite camera FOV");
    }

    Camera badFovBadBasis{};
    badFovBadBasis.VerticalFovRadians = std::numeric_limits<float>::quiet_NaN();
    badFovBadBasis.Right = Vector3{2.0F, 0.0F, 0.0F};
    const ValidationReport fovAndBasis = RenderSettingsValidator::Validate(badFovBadBasis);
    CheckCommonReport(fovAndBasis, "camera", "non-finite FOV with invalid basis");
    Check(fovAndBasis.ErrorCount() == 2
        && CountFieldErrors(fovAndBasis, "camera.verticalFovRadians") == 1
        && CountFieldErrors(fovAndBasis, "camera.basis") == 1,
        "non-finite FOV does not mask independent basis failure");

    Camera basis{};
    basis.Right = Vector3{2.0F, 0.0F, 0.0F};
    ExpectOnlyFieldError(RenderSettingsValidator::Validate(basis), "camera", "camera.basis", "non-unit right vector basis error");

    basis = Camera{};
    basis.Up = Vector3{1.0F, 0.0F, 0.0F};
    ExpectOnlyFieldError(RenderSettingsValidator::Validate(basis), "camera", "camera.basis", "parallel up basis error");

    basis = Camera{};
    basis.Forward = Vector3{0.0F, 0.0F, -1.0F};
    ExpectOnlyFieldError(RenderSettingsValidator::Validate(basis), "camera", "camera.basis", "left-handed basis error");

    basis = Camera{};
    basis.Forward = Vector3{0.0F, 0.0F, 0.0F};
    ExpectOnlyFieldError(RenderSettingsValidator::Validate(basis), "camera", "camera.basis", "zero forward basis error");

    basis = Camera{};
    basis.Right = Vector3{1.00002F, 0.0F, 0.0F};
    ExpectValid(RenderSettingsValidator::Validate(basis), "camera", "small basis perturbation within C05 tolerance");

    basis.Right = Vector3{1.001F, 0.0F, 0.0F};
    ExpectOnlyFieldError(RenderSettingsValidator::Validate(basis), "camera", "camera.basis", "basis perturbation outside tolerance");

    basis = Camera{};
    basis.Right.X = std::numeric_limits<float>::quiet_NaN();
    ExpectOnlyFieldError(RenderSettingsValidator::Validate(basis), "camera", "camera.right", "non-finite right vector field");

    basis = Camera{};
    basis.Up.Y = std::numeric_limits<float>::infinity();
    ExpectOnlyFieldError(RenderSettingsValidator::Validate(basis), "camera", "camera.up", "infinite up vector field");

    basis = Camera{};
    basis.Forward.Z = -std::numeric_limits<float>::infinity();
    ExpectOnlyFieldError(RenderSettingsValidator::Validate(basis), "camera", "camera.forward", "infinite forward vector field");

    basis.Right.X = std::numeric_limits<float>::quiet_NaN();
    basis.Up.Y = std::numeric_limits<float>::quiet_NaN();
    basis.Forward.Z = std::numeric_limits<float>::quiet_NaN();
    const ValidationReport allNonFinite = RenderSettingsValidator::Validate(basis);
    CheckCommonReport(allNonFinite, "camera", "three non-finite basis vectors");
    Check(allNonFinite.ErrorCount() == 3
        && CountFieldErrors(allNonFinite, "camera.right") == 1
        && CountFieldErrors(allNonFinite, "camera.up") == 1
        && CountFieldErrors(allNonFinite, "camera.forward") == 1
        && CountFieldErrors(allNonFinite, "camera.basis") == 0,
        "non-finite basis fields skip basis cross-check");

    Camera unchanged{};
    unchanged.VerticalFovRadians = 1.0F;
    const Camera before = unchanged;
    (void)RenderSettingsValidator::Validate(unchanged);
    Check(unchanged == before, "camera validation does not mutate input");
}

void TestViewportCameraValidation()
{
    ExpectValid(RenderSettingsValidator::Validate(ViewportCameraState{}), "viewportCamera", "default ViewportCameraState");

    ViewportCameraState s{};
    s.VerticalFovDegrees = 1.0F;
    ExpectValid(RenderSettingsValidator::Validate(s), "viewportCamera", "viewport FOV 1 inclusive min");
    s.VerticalFovDegrees = 20.0F;
    ExpectValid(RenderSettingsValidator::Validate(s), "viewportCamera", "viewport FOV 20 interior valid");
    s.VerticalFovDegrees = 100.0F;
    ExpectValid(RenderSettingsValidator::Validate(s), "viewportCamera", "viewport FOV 100 inclusive max");

    s.VerticalFovDegrees = std::nextafter(1.0F, 0.0F);
    ExpectOnlyFieldError(RenderSettingsValidator::Validate(s), "viewportCamera", "camera.verticalFov", "viewport FOV just below 1");
    s.VerticalFovDegrees = std::nextafter(100.0F, 200.0F);
    ExpectOnlyFieldError(RenderSettingsValidator::Validate(s), "viewportCamera", "camera.verticalFov", "viewport FOV just above 100");

    for (const float bad : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity()})
    {
        ViewportCameraState fovBad{};
        fovBad.VerticalFovDegrees = bad;
        ExpectOnlyFieldError(RenderSettingsValidator::Validate(fovBad), "viewportCamera", "camera.verticalFov", "viewport non-finite FOV");

        ViewportCameraState yawBad{};
        yawBad.YawDegrees = bad;
        ExpectOnlyFieldError(RenderSettingsValidator::Validate(yawBad), "viewportCamera", "camera.yawDegrees", "viewport non-finite yaw");

        ViewportCameraState pitchBad{};
        pitchBad.PitchDegrees = bad;
        ExpectOnlyFieldError(RenderSettingsValidator::Validate(pitchBad), "viewportCamera", "camera.pitchDegrees", "viewport non-finite pitch");
    }

    ViewportCameraState wideAngles{};
    wideAngles.YawDegrees = -3600.5F;
    wideAngles.PitchDegrees = 1000000.0F;
    ExpectValid(RenderSettingsValidator::Validate(wideAngles), "viewportCamera", "finite yaw and pitch outside wrap range allowed");

    ViewportCameraState unchanged{};
    unchanged.VerticalFovDegrees = 75.0F;
    const ViewportCameraState before = unchanged;
    (void)RenderSettingsValidator::Validate(unchanged);
    Check(unchanged == before, "viewport camera validation does not mutate input");
}
}

int main()
{
    TestGenerationNumericFields();
    TestGenerationCrossFieldAndCanonicalCount();
    TestRecipeValidation();
    TestRenderValidation();
    TestCameraValidation();
    TestViewportCameraValidation();

    if (Failures != 0)
    {
        std::cerr << Failures << " SettingsTests checks failed\n";
        return 1;
    }

    std::cout << "SettingsTests: all checks passed (" << Checks << " checks)\n";
    return 0;
}
