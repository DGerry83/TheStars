#include "../../src/Core/Generation/BlackbodyColorMap.h"
#include "../../src/Core/Generation/CatalogColorizer.h"
#include "../../src/Core/Generation/IntegerHash.h"
#include "../../src/Core/Generation/PcgStream.h"
#include "../../src/Core/Generation/StellarPopulationModel.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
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

float BitsToFloat(std::uint32_t bits)
{
    return std::bit_cast<float>(bits);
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

template <typename T>
void ExpectInvalidResult(const Result<T>& result, const std::string& label)
{
    Check(result.HasError() && !result.HasValue(), label + " returns error Result without value");
    if (result.HasError())
    {
        Check(result.Error().Code == ErrorCode::InvalidInput, label + " error code InvalidInput");
        Check(result.Error().Field.has_value() && !result.Error().Field->empty(), label + " error field set");
        Check(!result.Error().Message.empty() && IsAscii(result.Error().Message), label + " ASCII message");
    }
}

GenerationSettings MakePopSettings(
    float minMag = -1.0F,
    float maxMag = 10.0F,
    float mss = 0.8F,
    float rgf = 0.05F,
    float sat = 1.0F,
    float mb = 0.25F,
    float pb = 0.0F)
{
    GenerationSettings s{};
    s.MinMagnitude = minMag;
    s.MaxMagnitude = maxMag;
    s.MainSequenceStrength = mss;
    s.RedGiantFrequency = rgf;
    s.ColorSaturation = sat;
    s.MagnitudeBias = mb;
    s.PopulationBias = pb;
    return s;
}

struct BbGolden { float Temp; std::array<std::uint32_t, 3> Bits; };
constexpr std::array<BbGolden, 14> kBbGolden{{
    {500.0F, {0x3F800000U, 0x3E885FA1U, 0x00000000U}},
    {1000.0F, {0x3F800000U, 0x3E885FA1U, 0x00000000U}},
    {1900.0F, {0x3F800000U, 0x3F04486AU, 0x00000000U}},
    {2000.0F, {0x3F800000U, 0x3F0967B2U, 0x3D5F5669U}},
    {3500.0F, {0x3F800000U, 0x3F4149EEU, 0x3F0D60FCU}},
    {5778.0F, {0x3F800000U, 0x3F735938U, 0x3F6773F6U}},
    {6600.0F, {0x3F800000U, 0x3F800000U, 0x3F800000U}},
    {6700.0F, {0x3F7F6A2DU, 0x3F79B928U, 0x3F800000U}},
    {7200.0F, {0x3F6DB837U, 0x3F6FC357U, 0x3F800000U}},
    {9500.0F, {0x3F4E211DU, 0x3F5D2506U, 0x3F800000U}},
    {10000.0F, {0x3F4A7ECFU, 0x3F5AED08U, 0x3F800000U}},
    {20000.0F, {0x3F2B5F82U, 0x3F472A1DU, 0x3F800000U}},
    {40000.0F, {0x3F1844E9U, 0x3F3A41C0U, 0x3F800000U}},
    {50000.0F, {0x3F1844E9U, 0x3F3A41C0U, 0x3F800000U}},
}};

struct ColGolden { Color3 Base; float Slider; std::uint32_t Index; std::uint32_t Seed; std::array<std::uint32_t, 3> Bits; };
constexpr std::array<ColGolden, 6> kColGolden{{
    {{1.0F, 0.5F, 0.3F}, 0.5F, 1U, 12345U, {0x3F800000U, 0x3F400000U, 0x3F266666U}},
    {{1.0F, 0.5F, 0.3F}, 1.0F, 2U, 12345U, {0x3F800000U, 0x3F000000U, 0x3E99999AU}},
    {{1.0F, 0.5F, 0.3F}, 4.0F, 3U, 12345U, {0x3F800000U, 0x3DA19CD8U, 0x00000000U}},
    {{0.928592F, 0.936574F, 1.0F}, 4.0F, 4U, 0U, {0x00000000U, 0x00000000U, 0x3F800000U}},
    {{0.3F, 0.6F, 1.0F}, 2.2F, 99U, 777U, {0x3D1CACF0U, 0x3EE69EA4U, 0x3F800000U}},
    {{0.9F, 0.4F, 0.2F}, 10.0F, 5U, 42U, {0x3F518AA8U, 0x00000000U, 0x00000000U}},
}};

void TestBlackbodyMap()
{
    for (const BbGolden& g : kBbGolden)
    {
        const Result<Color3> r = BlackbodyColorMap::FromTemperatureK(g.Temp);
        Check(r.HasValue(), "Blackbody finite temperature returns value");
        if (r.HasValue())
        {
            Check(std::fabs(r.Value().R - BitsToFloat(g.Bits[0])) <= 1e-5F
                && std::fabs(r.Value().G - BitsToFloat(g.Bits[1])) <= 1e-5F
                && std::fabs(r.Value().B - BitsToFloat(g.Bits[2])) <= 1e-5F,
                "Blackbody golden within 1e-5F of C11 Python");
            Check(r.Value().IsFinite() && r.Value().R >= 0.0F && r.Value().R <= 1.0F
                && r.Value().G >= 0.0F && r.Value().G <= 1.0F && r.Value().B >= 0.0F && r.Value().B <= 1.0F,
                "Blackbody components in [0,1]");
        }
    }

    const Color3 lowA = BlackbodyColorMap::FromTemperatureK(500.0F).Value();
    const Color3 lowB = BlackbodyColorMap::FromTemperatureK(1000.0F).Value();
    Check(lowA == lowB, "Temperature below 1000 clamps identically to 1000 K");
    const Color3 highA = BlackbodyColorMap::FromTemperatureK(50000.0F).Value();
    const Color3 highB = BlackbodyColorMap::FromTemperatureK(40000.0F).Value();
    Check(highA == highB, "Temperature above 40000 clamps identically to 40000 K");

    for (const float bad : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity()})
    {
        ExpectInvalidResult(BlackbodyColorMap::FromTemperatureK(bad), "Blackbody non-finite temperature");
    }
}

void TestSpectralAndLuminosity()
{
    struct SpecCase { float Temp; SpectralType Expected; };
    const std::array<SpecCase, 14> specCases{{
        {3499.99F, SpectralType::M}, {3500.0F, SpectralType::K},
        {4499.99F, SpectralType::K}, {4500.0F, SpectralType::G},
        {5777.99F, SpectralType::G}, {5778.0F, SpectralType::F},
        {7199.99F, SpectralType::F}, {7200.0F, SpectralType::A},
        {9499.99F, SpectralType::A}, {9500.0F, SpectralType::B},
        {19999.99F, SpectralType::B}, {20000.0F, SpectralType::O},
        {-100.0F, SpectralType::M}, {0.0F, SpectralType::M},
    }};
    for (const SpecCase& c : specCases)
    {
        const Result<SpectralType> r = StellarPopulationModel::TemperatureToSpectralType(c.Temp);
        Check(r.HasValue() && r.Value() == c.Expected, "TemperatureToSpectralType boundary exact enum");
    }
    for (const float bad : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity()})
    {
        ExpectInvalidResult(StellarPopulationModel::TemperatureToSpectralType(bad), "TemperatureToSpectralType non-finite");
    }

    const std::array<float, 7> msTable{-4.0F, -1.5F, 0.7F, 2.5F, 4.8F, 6.5F, 9.0F};
    const std::array<float, 7> giantTable{-6.5F, -4.0F, -0.5F, 1.0F, 2.5F, 4.0F, 5.5F};
    const std::array<float, 7> sgTable{-7.5F, -6.5F, -3.0F, -1.0F, 1.0F, 2.5F, 4.0F};
    for (int i = 0; i < 7; ++i)
    {
        const SpectralType sp = static_cast<SpectralType>(i);
        Check(StellarPopulationModel::GetAbsoluteMagnitude(sp, LuminosityClass::Dwarf) == msTable[static_cast<std::size_t>(i)], "MS table entry exact");
        Check(StellarPopulationModel::GetAbsoluteMagnitude(sp, LuminosityClass::Giant) == giantTable[static_cast<std::size_t>(i)], "Giant table entry exact");
        Check(StellarPopulationModel::GetAbsoluteMagnitude(sp, LuminosityClass::Supergiant) == sgTable[static_cast<std::size_t>(i)], "Supergiant table entry exact");
        Check(StellarPopulationModel::GetAbsoluteMagnitude(sp, LuminosityClass::Subgiant)
            == (msTable[static_cast<std::size_t>(i)] + giantTable[static_cast<std::size_t>(i)]) * 0.5F, "Subgiant average exact");
        Check(StellarPopulationModel::GetAbsoluteMagnitude(sp, LuminosityClass::Count) == msTable[static_cast<std::size_t>(i)], "Count switch default uses MS table");
    }
    Check(StellarPopulationModel::GetAbsoluteMagnitude(SpectralType::L, LuminosityClass::Dwarf) == msTable[6], "L spectral clamps to index 6 M table");
    Check(StellarPopulationModel::GetAbsoluteMagnitude(SpectralType::Unknown, LuminosityClass::Dwarf) == msTable[6], "Unknown spectral clamps to index 6 M table");

    Check(static_cast<std::uint32_t>(LuminosityClass::Supergiant) == 0U
        && static_cast<std::uint32_t>(LuminosityClass::Giant) == 1U
        && static_cast<std::uint32_t>(LuminosityClass::Subgiant) == 2U
        && static_cast<std::uint32_t>(LuminosityClass::Dwarf) == 3U
        && static_cast<std::uint32_t>(LuminosityClass::Count) == 4U, "LuminosityClass underlying values locked");

    struct LumCase { float R; int Sp; float Bright; LuminosityClass Expected; };
    const std::array<LumCase, 12> lumCases{{
        {0.05F, 5, 0.1F, LuminosityClass::Supergiant},
        {0.1F, 5, 0.1F, LuminosityClass::Giant},
        {0.09F, 6, 0.19F, LuminosityClass::Supergiant},
        {0.2F, 6, 0.2F, LuminosityClass::Dwarf},
        {0.25F, 6, 0.1F, LuminosityClass::Giant},
        {0.5F, 6, 0.1F, LuminosityClass::Dwarf},
        {0.5F, 4, 0.1F, LuminosityClass::Dwarf},
        {0.89F, 2, 0.5F, LuminosityClass::Dwarf},
        {0.9F, 2, 0.5F, LuminosityClass::Giant},
        {0.989F, 2, 0.5F, LuminosityClass::Giant},
        {0.99F, 2, 0.5F, LuminosityClass::Supergiant},
        {0.5F, 7, 0.1F, LuminosityClass::Dwarf},
    }};
    for (const LumCase& c : lumCases)
    {
        const Result<LuminosityClass> r = StellarPopulationModel::AssignLuminosityClass(
            c.R, static_cast<SpectralType>(c.Sp), c.Bright);
        Check(r.HasValue() && r.Value() == c.Expected, "AssignLuminosityClass boundary/fall-through rule");
    }
    ExpectInvalidResult(StellarPopulationModel::AssignLuminosityClass(std::numeric_limits<float>::quiet_NaN(), SpectralType::G, 0.5F), "AssignLum NaN random");
    ExpectInvalidResult(StellarPopulationModel::AssignLuminosityClass(0.5F, SpectralType::G, std::numeric_limits<float>::infinity()), "AssignLum inf brightness");
}

void TestMagnitudeDistanceAndBallesteros()
{
    const Result<float> fluxZero = StellarPopulationModel::MagnitudeToFlux(0.0F);
    Check(fluxZero.HasValue() && fluxZero.Value() == 1.0F, "Magnitude 0 flux exact 1.0F");
    const Result<float> fluxFive = StellarPopulationModel::MagnitudeToFlux(5.0F);
    Check(fluxFive.HasValue() && std::fabs(fluxFive.Value() - 0.01F) < 1e-7F, "Magnitude 5 flux 0.01");
    ExpectInvalidResult(StellarPopulationModel::MagnitudeToFlux(std::numeric_limits<float>::quiet_NaN()), "Flux NaN");
    ExpectInvalidResult(StellarPopulationModel::MagnitudeToFlux(-1e38F), "Flux overflow inf fails");

    struct DistCase { float M; int Sp; float R; float NB; LuminosityClass Forced; std::uint32_t Bits; };
    const std::array<DistCase, 6> distCases{{
        {2.0F, 4, 0.3F, 0.5F, LuminosityClass::Count, 0x404146E2U},
        {-1.0F, 0, 0.5F, 0.2F, LuminosityClass::Count, 0x421F3E2DU},
        {8.0F, 6, 0.05F, 0.1F, LuminosityClass::Count, 0x429B3FDAU},
        {5.0F, 3, 0.5F, 0.5F, LuminosityClass::Giant, 0x427C6206U},
        {-50.0F, 0, 0.5F, 0.5F, LuminosityClass::Dwarf, 0x3F000000U},
        {200.0F, 6, 0.5F, 0.5F, LuminosityClass::Dwarf, 0x47435000U},
    }};
    for (const DistCase& c : distCases)
    {
        const Result<float> d = StellarPopulationModel::CalculateDistancePc(
            c.M, static_cast<SpectralType>(c.Sp), c.R, c.NB, c.Forced);
        Check(d.HasValue(), "Distance golden returns value");
        if (d.HasValue())
        {
            const float expected = BitsToFloat(c.Bits);
            Check(std::fabs(d.Value() - expected) <= std::max(1e-4F, expected * 1e-4F), "Distance modulus golden within relative 1e-4");
        }
    }
    Check(StellarPopulationModel::CalculateDistancePc(-1000.0F, SpectralType::O, 0.5F, 0.5F, LuminosityClass::Supergiant).Value() == 0.5F,
        "Distance lower clamp exact 0.5 pc for very bright apparent magnitude");
    Check(StellarPopulationModel::CalculateDistancePc(1000.0F, SpectralType::M, 0.5F, 0.5F, LuminosityClass::Dwarf).Value() == 50000.0F,
        "Distance upper clamp exact 50000 pc for very dim apparent magnitude");

    ExpectInvalidResult(StellarPopulationModel::CalculateDistancePc(std::numeric_limits<float>::infinity(), SpectralType::G, 0.5F, 0.5F), "Distance inf magnitude");
    ExpectInvalidResult(StellarPopulationModel::CalculateDistancePc(1.0F, SpectralType::G, std::numeric_limits<float>::quiet_NaN(), 0.5F), "Distance NaN random");
    ExpectInvalidResult(StellarPopulationModel::CalculateDistancePc(1.0F, SpectralType::G, 0.5F, std::numeric_limits<float>::infinity()), "Distance inf brightness");

    const std::array<float, 7> bvInputs{-0.5F, -0.2F, 0.0F, 0.65F, 1.5F, 3.0F, 4.0F};
    const std::array<float, 7> bvExpected{32459.6777F, 13584.7598F, 10125.2373F, 5778.42383F, 3793.50659F, 2392.33691F, 2392.33691F};
    for (std::size_t i = 0; i < bvInputs.size(); ++i)
    {
        const Result<float> t = StellarPopulationModel::ColorIndexToTemperatureK(bvInputs[i]);
        Check(t.HasValue() && std::fabs(t.Value() - bvExpected[i]) <= 1e-2F, "Ballesteros golden within 1e-2 K of Python color.py");
    }
    Check(StellarPopulationModel::ColorIndexToTemperatureK(-5.0F).Value() == StellarPopulationModel::ColorIndexToTemperatureK(-0.5F).Value(),
        "B-V lower clamp -0.5 exact");
    Check(StellarPopulationModel::ColorIndexToTemperatureK(5.0F).Value() == StellarPopulationModel::ColorIndexToTemperatureK(3.0F).Value(),
        "B-V upper clamp 3.0 exact");
    ExpectInvalidResult(StellarPopulationModel::ColorIndexToTemperatureK(std::numeric_limits<float>::quiet_NaN()), "B-V NaN fails");
}

void TestColorizer()
{
    for (const ColGolden& g : kColGolden)
    {
        const Result<Color3> r = CatalogColorizer::Apply(g.Base, g.Slider, g.Index, g.Seed);
        Check(r.HasValue(), "Colorizer golden returns value");
        if (r.HasValue())
        {
            Check(std::bit_cast<std::uint32_t>(r.Value().R) == g.Bits[0]
                && std::bit_cast<std::uint32_t>(r.Value().G) == g.Bits[1]
                && std::bit_cast<std::uint32_t>(r.Value().B) == g.Bits[2],
                "Colorizer bit-exact golden");
        }
    }

    const Color3 redOrange{1.0F, 0.5F, 0.3F};
    Check(CatalogColorizer::Apply(redOrange, 1.0F, 10U, 5U).Value() == redOrange, "Saturation 1.0 preserves original color");
    const Color3 gray{0.5F, 0.5F, 0.5F};
    Check(CatalogColorizer::Apply(gray, 0.5F, 10U, 5U).Value() == Color3(0.75F, 0.75F, 0.75F), "Saturation 0.5 on mid gray gives 0.75");
    const Color3 sat4 = CatalogColorizer::Apply(redOrange, 4.0F, 10U, 5U).Value();
    const Color3 sat1 = CatalogColorizer::Apply(redOrange, 1.0F, 10U, 5U).Value();
    Check(sat4.G < sat1.G && sat4.B < sat1.B, "Saturation 4.0 stronger away from white than 1.0");
    Check(CatalogColorizer::Apply(Color3{1.0F, 1.0F, 1.0F}, 4.0F, 3U, 9U).Value() == Color3(1.0F, 1.0F, 1.0F), "Pure white stays pure white at max saturation");

    Check(CatalogColorizer::Apply(redOrange, 10.0F, 3U, 5U).Value() == CatalogColorizer::Apply(redOrange, 4.0F, 3U, 5U).Value(),
        "Finite slider above 4 clamps to 4");
    Check(CatalogColorizer::Apply(redOrange, 0.0F, 3U, 5U).Value() == CatalogColorizer::Apply(redOrange, 0.5F, 3U, 5U).Value(),
        "Finite slider below 0.5 clamps to 0.5");

    for (std::uint32_t i = 1; i < 8U; ++i)
    {
        const Color3 overshoot = CatalogColorizer::Apply(redOrange, 4.0F, i, 12345U).Value();
        Check(overshoot.R == 1.0F && overshoot.G >= 0.0F && overshoot.G <= 0.1F && overshoot.B == 0.0F,
            "Saturation 4 overshoot bounds red channel 1, blue 0, green in [0, 0.1]");
    }

    const Color3 variationBase{0.98F, 0.99F, 1.0F};
    int distinctHighSat = 0;
    const Color3 first = CatalogColorizer::Apply(variationBase, 4.0F, 0U, 12345U).Value();
    for (std::uint32_t i = 1; i < 64U; ++i)
    {
        const Color3 c = CatalogColorizer::Apply(variationBase, 4.0F, i, 12345U).Value();
        Check(c.IsFinite() && c.R >= 0.0F && c.R <= 1.0F && c.G >= 0.0F && c.G <= 1.0F && c.B >= 0.0F && c.B <= 1.0F,
            "Colorizer output bounded [0,1]");
        if (c != first)
        {
            ++distinctHighSat;
        }
    }
    Check(distinctHighSat > 32, "Per-star variation produces diverse saturated colors at slider 4 for unclipped channels");
    Check(CatalogColorizer::Apply(variationBase, 4.0F, 3U, 100U).Value() != CatalogColorizer::Apply(variationBase, 4.0F, 3U, 200U).Value(),
        "Different seeds change per-star saturation variation");

    const float nan = std::numeric_limits<float>::quiet_NaN();
    ExpectInvalidResult(CatalogColorizer::Apply(Color3{nan, 0.5F, 0.5F}, 1.0F, 1U, 1U), "Colorizer NaN base component");
    ExpectInvalidResult(CatalogColorizer::Apply(redOrange, nan, 1U, 1U), "Colorizer NaN slider");
    ExpectInvalidResult(CatalogColorizer::Apply(redOrange, std::numeric_limits<float>::infinity(), 1U, 1U), "Colorizer inf slider");
}

struct PerStarGolden
{
    float Hx; float Hy; float Hz;
    std::uint32_t ExpectedSp;
    std::uint32_t ExpectedLum;
    float Mag; float Temp; float Dist; float CR; float CG; float CB; float EP;
};

const std::array<PerStarGolden, 4> kHeroGolden{{
    {0.2F, 0.3F, 0.5F, 5U, 3U, -0.55F, 3500.0F, 0.5F, 1.0F, 0.5F, 0.3F, 1.0F},
    {0.7F, 0.1F, 0.8F, 1U, 0U, -1.85F, 15314.0F, 77.624733F, 0.626084745F, 0.747901559F, 1.0F, 1.0F},
    {0.9F, 0.4F, 0.05F, 1U, 1U, -0.4F, 13932.0F, 43.6515808F, 0.777644038F, 0.849673152F, 1.0F, 1.0F},
    {0.95F, 0.9F, 0.92F, 1U, 1U, 1.35F, 19293.0F, 95.4992371F, 0.0F, 0.255265534F, 1.0F, 1.0F},
}};

const std::array<PerStarGolden, 4> kRegularGolden{{
    {0.3F, 0.004F, 0.5F, 5U, 3U, 2.64211416F, 3500.0F, 1.8553369F, 1.0F, 0.5F, 0.3F, 0.708155692F},
    {0.8F, 0.0001F, 0.99F, 4U, 0U, -0.447000027F, 4769.99951F, 4.47301149F, 1.0F, 0.867087543F, 0.759652376F, 0.562341332F},
    {0.9F, 0.0002F, 0.95F, 3U, 1U, 1.33899057F, 6240.23975F, 9.72295094F, 1.0F, 0.990300596F, 0.977137864F, 0.587238312F},
    {0.7F, 0.6F, 0.7F, 4U, 3U, 8.60332584F, 4680.0F, 52.5611916F, 1.0F, 0.191146195F, 0.0F, 0.955066502F},
}};

void CheckPerStarMatch(const StellarPopulationProperties& actual, const PerStarGolden& expected, const std::string& label)
{
    Check(actual.SpectralClass == static_cast<SpectralType>(expected.ExpectedSp), label + " SpectralClass matches");
    Check(actual.Luminosity == static_cast<LuminosityClass>(expected.ExpectedLum), label + " Luminosity matches");
    Check(std::fabs(actual.ApparentMagnitude - expected.Mag) <= 1e-5F, label + " magnitude matches");
    Check(std::fabs(actual.TemperatureK - expected.Temp) <= 1e-1F, label + " temperature matches");
    Check(std::fabs(actual.DistancePc - expected.Dist) <= std::max(1e-3F, expected.Dist * 1e-4F), label + " distance matches");
    Check(std::fabs(actual.Color.R - expected.CR) <= 1e-4F
        && std::fabs(actual.Color.G - expected.CG) <= 1e-4F
        && std::fabs(actual.Color.B - expected.CB) <= 1e-4F, label + " saturated color matches");
    Check(std::fabs(actual.ExistenceProbability - expected.EP) <= 1e-5F, label + " existence probability matches");
}

void TestPerStarAssignment()
{
    const GenerationSettings heroSettings[4] = {
        MakePopSettings(-1.0F, 10.0F, 0.8F, 0.5F, 1.0F, 0.25F, 0.0F),
        MakePopSettings(-2.0F, 10.0F, 0.95F, 0.0F, 1.5F, 0.25F, 0.0F),
        MakePopSettings(-1.0F, 10.0F, 0.8F, 0.0F, 0.8F, 0.25F, -0.5F),
        MakePopSettings(0.0F, 10.0F, 0.2F, 0.1F, 3.0F, 0.25F, 0.6F),
    };
    for (std::size_t i = 0; i < kHeroGolden.size(); ++i)
    {
        const PerStarGolden& g = kHeroGolden[i];
        const Result<StellarPopulationProperties> r = StellarPopulationModel::AssignHero(
            heroSettings[i], StellarRandomDraws{g.Hx, g.Hy, g.Hz}, 17U, 12345U);
        Check(r.HasValue(), "Hero golden case returns value");
        if (r.HasValue())
        {
            CheckPerStarMatch(r.Value(), g, "Hero golden " + std::to_string(i));
        }
    }

    const GenerationSettings regularSettings[4] = {
        MakePopSettings(-1.0F, 10.0F, 0.8F, 0.6F, 1.0F, 0.25F, 0.0F),
        MakePopSettings(-3.0F, 12.0F, 0.95F, 0.0F, 1.2F, 0.25F, 0.0F),
        MakePopSettings(-1.0F, 10.0F, 0.8F, 0.0F, 0.5F, 0.25F, 0.0F),
        MakePopSettings(-1.0F, 10.0F, 0.5F, 0.2F, 4.0F, 0.3F, -0.4F),
    };
    for (std::size_t i = 0; i < kRegularGolden.size(); ++i)
    {
        const PerStarGolden& g = kRegularGolden[i];
        const Result<StellarPopulationProperties> r = StellarPopulationModel::AssignRegular(
            regularSettings[i], StellarRandomDraws{g.Hx, g.Hy, g.Hz}, 23U, 999U);
        Check(r.HasValue(), "Regular golden case returns value");
        if (r.HasValue())
        {
            CheckPerStarMatch(r.Value(), g, "Regular golden " + std::to_string(i));
        }
    }

    Check(kHeroGolden[0].ExpectedSp == 5U && kRegularGolden[0].ExpectedSp == 5U, "3500 K red giants map to SpectralType K (5) at <3500 boundary");

    GenerationSettings directFreq = MakePopSettings(-1.0F, 10.0F, 0.0F, 0.5F, 1.0F, 0.25F, 0.0F);
    const Result<StellarPopulationProperties> belowThreshold = StellarPopulationModel::AssignHero(directFreq, StellarRandomDraws{0.499F, 0.5F, 0.5F}, 1U, 1U);
    const Result<StellarPopulationProperties> atThreshold = StellarPopulationModel::AssignHero(directFreq, StellarRandomDraws{0.5F, 0.5F, 0.5F}, 1U, 1U);
    Check(belowThreshold.HasValue() && belowThreshold.Value().TemperatureK == 3500.0F, "Direct red frequency Hx < threshold selects red giant");
    Check(atThreshold.HasValue() && atThreshold.Value().TemperatureK != 3500.0F, "Direct red frequency Hx == threshold not red giant");
    directFreq.RedGiantFrequency = 0.0F;
    bool anyZeroFreqRed = false;
    for (int i = 0; i < 100; ++i)
    {
        const float hx = static_cast<float>(i) / 100.0F;
        const Result<StellarPopulationProperties> r = StellarPopulationModel::AssignHero(directFreq, StellarRandomDraws{hx, 0.5F, 0.5F}, static_cast<std::uint32_t>(i), 7U);
        if (r.HasValue() && r.Value().TemperatureK == 3500.0F && r.Value().Color == Color3(1.0F, 0.5F, 0.3F))
        {
            anyZeroFreqRed = true;
        }
    }
    Check(!anyZeroFreqRed, "RedGiantFrequency 0 produces zero red giants (direct semantics)");

    GenerationSettings regGate = MakePopSettings(-1.0F, 10.0F, 0.0F, 0.9F, 1.0F, 0.5F, 0.0F);
    const Result<StellarPopulationProperties> gateLow = StellarPopulationModel::AssignRegular(regGate, StellarRandomDraws{0.1F, 0.088F, 0.5F}, 1U, 1U);
    const Result<StellarPopulationProperties> gateHigh = StellarPopulationModel::AssignRegular(regGate, StellarRandomDraws{0.1F, 0.092F, 0.5F}, 1U, 1U);
    Check(gateLow.HasValue() && gateLow.Value().TemperatureK == 3500.0F, "Regular red giant below 0.3 normalizedBrightness gate applies");
    Check(gateHigh.HasValue() && gateHigh.Value().TemperatureK != 3500.0F, "Regular red giant above 0.3 normalizedBrightness gate does not apply");

    struct DrawGolden { std::uint32_t Index; std::uint32_t Seed; std::uint32_t Hx; std::uint32_t Hy; std::uint32_t Hz; };
    const std::array<DrawGolden, 3> drawGoldens{{
        {0U, 12345U, 0x3EAAD998U, 0x3F28378AU, 0x3F38C67DU},
        {7U, 0U, 0x3EB624E0U, 0x3EC56465U, 0x3EE6824EU},
        {12345U, 0xFFFFFFFFU, 0x3F6763A2U, 0x3F77F297U, 0x3E957AA8U},
    }};
    for (const DrawGolden& dg : drawGoldens)
    {
        const StellarRandomDraws d = StellarPopulationModel::DeriveRandomDraws(dg.Index, dg.Seed);
        Check(std::bit_cast<std::uint32_t>(d.Hx) == dg.Hx && std::bit_cast<std::uint32_t>(d.Hy) == dg.Hy
            && std::bit_cast<std::uint32_t>(d.Hz) == dg.Hz, "DeriveRandomDraws C14 HashIndex channels 0,1,2 golden");
    }

    for (const StellarRandomDraws badDraw : {
             StellarRandomDraws{std::numeric_limits<float>::quiet_NaN(), 0.5F, 0.5F},
             StellarRandomDraws{0.5F, std::numeric_limits<float>::infinity(), 0.5F},
             StellarRandomDraws{0.5F, 0.5F, -0.001F},
             StellarRandomDraws{1.001F, 0.5F, 0.5F}})
    {
        ExpectInvalidResult(StellarPopulationModel::AssignHero(MakePopSettings(), badDraw, 1U, 1U), "AssignHero bad draw");
        ExpectInvalidResult(StellarPopulationModel::AssignRegular(MakePopSettings(), badDraw, 1U, 1U), "AssignRegular bad draw");
    }

    GenerationSettings badRegMag = MakePopSettings(-1.0F, -1.0F + 1.17F);
    ExpectInvalidResult(StellarPopulationModel::AssignRegular(badRegMag, StellarRandomDraws{}, 1U, 1U), "Regular zero span rejected");
    GenerationSettings zeroBias = MakePopSettings();
    zeroBias.MagnitudeBias = 0.0F;
    ExpectInvalidResult(StellarPopulationModel::AssignRegular(zeroBias, StellarRandomDraws{}, 1U, 1U), "Regular zero magnitudeBias rejected");
    GenerationSettings nanSat = MakePopSettings();
    nanSat.ColorSaturation = std::numeric_limits<float>::quiet_NaN();
    ExpectInvalidResult(StellarPopulationModel::AssignHero(nanSat, StellarRandomDraws{}, 1U, 1U), "Hero NaN saturation rejected");
    ExpectInvalidResult(StellarPopulationModel::AssignRegular(nanSat, StellarRandomDraws{}, 1U, 1U), "Regular NaN saturation rejected");

    const GenerationSettings defaultSettings{};
    for (int i = 0; i < 4096; ++i)
    {
        const StellarRandomDraws draws = StellarPopulationModel::DeriveRandomDraws(
            static_cast<std::uint32_t>(i), static_cast<std::uint32_t>(defaultSettings.Seed));
        const Result<StellarPopulationProperties> h = StellarPopulationModel::AssignHero(
            defaultSettings, draws, static_cast<std::uint32_t>(i), 12345U);
        const Result<StellarPopulationProperties> r = StellarPopulationModel::AssignRegular(
            defaultSettings, draws, static_cast<std::uint32_t>(i), 12345U);
        Check(h.HasValue() && h.Value().SpectralClass != SpectralType::L && h.Value().SpectralClass != SpectralType::Unknown,
            "Hero broad sample valid non-L spectral");
        Check(r.HasValue() && r.Value().SpectralClass != SpectralType::L && r.Value().SpectralClass != SpectralType::Unknown,
            "Regular broad sample valid non-L spectral");
    }
}

const std::array<float, 24> kProbeTemperatures{
    500.0F, 1000.0F, 1100.0F, 1500.0F, 1899.5F, 1900.0F, 1900.5F, 2000.0F,
    2500.0F, 3500.0F, 4500.0F, 5778.0F, 6000.0F, 6599.0F, 6600.0F, 6601.0F,
    7000.0F, 7200.0F, 9000.0F, 9500.0F, 12000.0F, 20000.0F, 40000.0F, 40000.5F};

void PrintBlackbodyProbe()
{
    for (const float temperature : kProbeTemperatures)
    {
        const Color3 c = BlackbodyColorMap::FromTemperatureK(temperature).Value();
        std::cout << "BB " << std::hex << std::bit_cast<std::uint32_t>(temperature)
            << ' ' << std::bit_cast<std::uint32_t>(c.R)
            << ' ' << std::bit_cast<std::uint32_t>(c.G)
            << ' ' << std::bit_cast<std::uint32_t>(c.B) << std::dec << '\n';
    }
}

void PrintPropertiesLine(const char* tag, const StellarPopulationProperties& p)
{
    std::cout << tag
        << ' ' << static_cast<std::uint32_t>(p.SpectralClass)
        << ' ' << static_cast<std::uint32_t>(p.Luminosity)
        << ' ' << std::hex << std::bit_cast<std::uint32_t>(p.ApparentMagnitude)
        << ' ' << std::bit_cast<std::uint32_t>(p.TemperatureK)
        << ' ' << std::bit_cast<std::uint32_t>(p.DistancePc)
        << ' ' << std::bit_cast<std::uint32_t>(p.Color.R)
        << ' ' << std::bit_cast<std::uint32_t>(p.Color.G)
        << ' ' << std::bit_cast<std::uint32_t>(p.Color.B)
        << ' ' << std::bit_cast<std::uint32_t>(p.ExistenceProbability) << std::dec << '\n';
}

void PrintGolden()
{
    PrintBlackbodyProbe();
    for (std::uint32_t i = 0; i < 32U; ++i)
    {
        const Color3 base{0.2F + 0.01F * static_cast<float>(i % 70U), 0.4F, 0.9F};
        const float slider = 0.5F + 3.5F * (static_cast<float>(i % 8U) / 7.0F);
        const Color3 c = CatalogColorizer::Apply(base, slider, i * 13U, 4242U).Value();
        std::cout << "COL " << std::hex << std::bit_cast<std::uint32_t>(c.R)
            << ' ' << std::bit_cast<std::uint32_t>(c.G)
            << ' ' << std::bit_cast<std::uint32_t>(c.B) << std::dec << '\n';
    }

    const GenerationSettings custom = MakePopSettings(-2.0F, 11.5F, 0.85F, 0.2F, 2.5F, 0.3F, -0.25F);
    std::uint64_t digest = 0xCBF29CE484222325ULL;
    const auto mix = [&digest](std::uint32_t word) {
        digest = (digest ^ static_cast<std::uint64_t>(word)) * 0x100000001B3ULL;
    };
    for (std::uint32_t i = 0; i < 2048U; ++i)
    {
        const StellarRandomDraws draws = StellarPopulationModel::DeriveRandomDraws(i, 12345U);
        mix(std::bit_cast<std::uint32_t>(draws.Hx));
        mix(std::bit_cast<std::uint32_t>(draws.Hy));
        mix(std::bit_cast<std::uint32_t>(draws.Hz));
        const StellarPopulationProperties h = StellarPopulationModel::AssignHero(custom, draws, i, 12345U).Value();
        const StellarPopulationProperties r = StellarPopulationModel::AssignRegular(custom, draws, i, 12345U).Value();
        if (i < 8U)
        {
            PrintPropertiesLine("HERO", h);
            PrintPropertiesLine("REG", r);
        }
        for (const float value : {h.ApparentMagnitude, h.TemperatureK, h.DistancePc, h.Color.R, h.Color.G, h.Color.B,
                                  r.ApparentMagnitude, r.TemperatureK, r.DistancePc, r.Color.R, r.Color.G, r.Color.B, r.ExistenceProbability})
        {
            mix(std::bit_cast<std::uint32_t>(value));
        }
        mix(static_cast<std::uint32_t>(h.SpectralClass));
        mix(static_cast<std::uint32_t>(r.Luminosity));
    }
    std::cout << "DIGEST " << std::hex << digest << std::dec << '\n';
}
}

int main(int argc, char** argv)
{
    if (argc == 2 && std::string_view(argv[1]) == "--golden")
    {
        PrintGolden();
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--blackbody-probe")
    {
        PrintBlackbodyProbe();
        return 0;
    }
    if (argc != 1)
    {
        std::cerr << "Usage: StellarPopulationTests.exe [--golden|--blackbody-probe]\n";
        return 2;
    }

    TestBlackbodyMap();
    TestSpectralAndLuminosity();
    TestMagnitudeDistanceAndBallesteros();
    TestColorizer();
    TestPerStarAssignment();

    if (Failures != 0)
    {
        std::cerr << Failures << " StellarPopulationTests checks failed\n";
        return 1;
    }
    std::cout << "StellarPopulationTests: all checks passed (" << Checks << " checks)\n";
    return 0;
}
