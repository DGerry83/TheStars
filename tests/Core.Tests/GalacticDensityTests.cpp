#include "../../src/Core/Generation/GalacticDensityField.h"
#include "../../src/Core/Generation/IntegerHash.h"
#include "../../src/Core/Generation/PcgStream.h"
#include "../../src/Core/Generation/SphereSampler.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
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

GenerationSettings MakeDensitySettings(
    float flat = 0.85F,
    float fall = 3.0F,
    float boost = 0.0F,
    float sharp = 20.0F,
    float bint = 5.0F,
    float bw = 0.5F,
    float bh = 0.5F,
    float bs = 0.0F,
    float ns = 20.0F,
    float nstr = 0.0F)
{
    GenerationSettings s{};
    s.DiscFlatness = flat;
    s.DiscFalloff = fall;
    s.BandBoost = boost;
    s.BandSharpness = sharp;
    s.BulgeIntensity = bint;
    s.BulgeWidth = bw;
    s.BulgeHeight = bh;
    s.BulgeSoftness = bs;
    s.BulgeNoiseScale = ns;
    s.BulgeNoiseStrength = nstr;
    return s;
}

struct VnCase { Vector3 Point; std::uint32_t Seed; std::uint32_t Bits; };
constexpr std::array<VnCase, 9> kVnGolden{{
    {{0.0F, 0.0F, 0.0F}, 0x00000000U, 0x3EFFBB69U},
    {{0.5F, 0.5F, 0.5F}, 0x00000000U, 0x3EFCB52CU},
    {{0.25F, 0.75F, -0.5F}, 0x00000000U, 0x3E73E2ACU},
    {{-1.3F, 2.7F, -0.9F}, 0x00003039U, 0x3F21985EU},
    {{0.123456F, -0.654321F, 0.333333F}, 0x0000002AU, 0x3F4DEA21U},
    {{15.5F, -16.25F, 31.75F}, 0xFFFFFFFFU, 0x3EA85A94U},
    {{1.0F, 2.0F, 3.0F}, 0x00000007U, 0x3E3C78D7U},
    {{-16777215.5F, 16777215.25F, 0.1F}, 0x00000063U, 0x3EC97104U},
    {{10.0F, 20.0F, 30.0F}, 0x00000000U, 0x3F425EF2U},
}};

struct FbmCase { Vector3 Point; int Octaves; float Lac; float Gain; std::uint32_t Seed; std::uint32_t Bits; };
constexpr std::array<FbmCase, 4> kFbmGolden{{
    {{2.5F, -1.25F, 3.75F}, 4, 2.0F, 0.5F, 0x00000000U, 0x3F0E4DBAU},
    {{0.5F, -0.25F, 0.125F}, 3, 2.0F, 0.5F, 0x00000000U, 0x3EAED888U},
    {{-3.2F, 7.1F, 0.4F}, 4, 2.0F, 0.5F, 0x0000002AU, 0x3EDCA43FU},
    {{1.1F, 2.2F, 3.3F}, 5, 2.5F, 0.4F, 0x00000309U, 0x3EF298C3U},
}};

struct EvalGoldenCase { const char* Name; Vector3 Dir; GenerationSettings Settings; std::uint32_t ExpectedBits; };
const std::array<EvalGoldenCase, 10> kEvalGolden{{
    {"default_bulge_center", {1.0F, 0.0F, 0.0F}, MakeDensitySettings(), 0x40C00000U},
    {"default_offcenter", {0.6F, 0.2F, 0.8F}, MakeDensitySettings(), 0x3F730439U},
    {"default_pole", {0.0F, 1.0F, 0.0F}, MakeDensitySettings(), 0x00000000U},
    {"default_antibulge", {-1.0F, 0.0F, 0.0F}, MakeDensitySettings(), 0x3F800000U},
    {"default_diag", {0.3F, -0.4F, 0.5F}, MakeDensitySettings(), 0x3F4CF903U},
    {"softness_half", {0.9F, 0.1F, 0.42F}, MakeDensitySettings(0.85F, 3.0F, 0.0F, 20.0F, 5.0F, 0.5F, 0.5F, 0.5F, 20.0F, 0.4F), 0x40636629U},
    {"noise_strength_1", {0.7F, 0.3F, -0.6F}, MakeDensitySettings(0.85F, 3.0F, 0.0F, 20.0F, 5.0F, 0.5F, 0.5F, 0.8F, 20.0F, 1.0F), 0x3FF8D1A8U},
    {"band_boost_4", {0.95F, 0.05F, 0.3F}, MakeDensitySettings(0.85F, 3.0F, 4.0F, 12.0F, 0.0F), 0x409DFD6EU},
    {"noise_scale_0", {0.6F, 0.1F, 0.79F}, MakeDensitySettings(0.85F, 3.0F, 0.0F, 20.0F, 5.0F, 0.5F, 0.5F, 0.0F, 0.0F, 0.6F), 0x3F7CBD91U},
    {"nonunit_ray", {1.2F, -0.3F, 0.4F}, MakeDensitySettings(), 0x3F62FEEBU},
}};

void TestNamedConstantsAndFlatness()
{
    Check(kDefaultGalacticPlaneNormal == Vector3(0.0F, 1.0F, 0.0F), "default plane normal (0,1,0)");
    Check(kDefaultBulgeCenterDirection == Vector3(1.0F, 0.0F, 0.0F), "default bulge center (1,0,0)");

    for (const float flat : {0.0F, 0.0005F, 0.001F})
    {
        GenerationSettings s = MakeDensitySettings(flat);
        Check(GalacticDensityField::Evaluate(Vector3{1.0F, 0.0F, 0.0F}, s) == 1.0F, "flatness <= 0.001 early-out 1.0F");
        Check(GalacticDensityField::Evaluate(Vector3{0.0F, 1.0F, 0.0F}, s) == 1.0F, "flatness early-out at pole 1.0F");
        Check(GalacticDensityField::Evaluate(Vector3{1.0F, 0.0F, 0.0F}, s, Vector3{0.0F, 0.0F, 0.0F}, Vector3{std::numeric_limits<float>::quiet_NaN(), 0.0F, 0.0F}) == 1.0F,
            "flatness early-out precedes normal guards");
    }
    Check(GalacticDensityField::Evaluate(Vector3{1.0F, 0.0F, 0.0F}, MakeDensitySettings(std::nextafter(0.001F, 1.0F))) != 1.0F,
        "flatness just above 0.001 not uniform on plane direction with default bulge/noise");

    const std::array<float, 3> nonFinite{std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity()};
    for (const float bad : nonFinite)
    {
        for (int field = 0; field < 10; ++field)
        {
            GenerationSettings s{};
            float* fields[10] = {
                &s.DiscFlatness, &s.DiscFalloff, &s.BandBoost, &s.BandSharpness, &s.BulgeIntensity,
                &s.BulgeWidth, &s.BulgeHeight, &s.BulgeSoftness, &s.BulgeNoiseScale, &s.BulgeNoiseStrength};
            *fields[field] = bad;
            Check(GalacticDensityField::Evaluate(Vector3{0.6F, 0.2F, 0.8F}, s) == 1.0F, "non-finite density setting returns 1.0F fallback");
        }
    }
}

void TestDiscBandAndPlaneOrientation()
{
    GenerationSettings noBulge = MakeDensitySettings(0.85F, 3.0F, 0.0F, 20.0F, 0.0F);
    Check(GalacticDensityField::Evaluate(Vector3{1.0F, 0.0F, 0.0F}, noBulge) == 1.0F, "in-plane direction cosLat=1 base exact 1.0F");
    Check(GalacticDensityField::Evaluate(Vector3{0.0F, 1.0F, 0.0F}, noBulge) == 0.0F, "plane pole cosLat=0 positive exponent base exact 0.0F");
    Check(GalacticDensityField::Evaluate(Vector3{-1.0F, 0.0F, 0.0F}, noBulge) == 1.0F, "opposite plane direction base exact 1.0F");

    GenerationSettings coreBoost = MakeDensitySettings(0.85F, 3.0F, 4.0F, 7.0F, 0.0F);
    Check(GalacticDensityField::Evaluate(Vector3{1.0F, 0.0F, 0.0F}, coreBoost) == 5.0F, "in-plane core adds exact BandBoost to base 1");
    Check(GalacticDensityField::Evaluate(Vector3{0.0F, 1.0F, 0.0F}, coreBoost) == 0.0F, "pole core pow(0, positive sharpness) exact 0");

    const Vector3 dPlusY{0.6F, 0.25F, -0.8F};
    const Vector3 dMinusY{0.6F, -0.25F, -0.8F};
    Check(GalacticDensityField::Evaluate(dPlusY, noBulge) == GalacticDensityField::Evaluate(dMinusY, noBulge), "disc density symmetric across fixed Y plane");

    const Vector3 rotatedAroundY{0.8F, 0.25F, 0.6F};
    Check(GalacticDensityField::Evaluate(dPlusY, noBulge) == GalacticDensityField::Evaluate(rotatedAroundY, noBulge), "fixed plane normal ignores X/Z yaw rotation in disc/base/core");

    const Vector3 midLat{0.8F, 0.6F, 0.0F};
    Check(GalacticDensityField::Evaluate(midLat, MakeDensitySettings(0.9F, 3.0F, 0.0F, 20.0F, 0.0F))
        < GalacticDensityField::Evaluate(midLat, MakeDensitySettings(0.3F, 3.0F, 0.0F, 20.0F, 0.0F)),
        "higher discFlatness sharpens plane concentration (lower mid-latitude base density)");
    Check(GalacticDensityField::Evaluate(Vector3{0.6F, 0.8F, 0.0F}, MakeDensitySettings(0.85F, 10.0F, 0.0F, 20.0F, 0.0F))
        < GalacticDensityField::Evaluate(Vector3{0.6F, 0.8F, 0.0F}, MakeDensitySettings(0.85F, 1.0F, 0.0F, 20.0F, 0.0F)),
        "higher discFalloff reduces off-plane base density");
}

void TestBulgeAndNoiseBehavior()
{
    const Vector3 bulgeCenter = kDefaultBulgeCenterDirection;
    const Vector3 dir{0.93F, 0.12F, 0.34F};
    const GenerationSettings baseNoiseless = MakeDensitySettings(0.85F, 3.0F, 0.0F, 20.0F, 5.0F, 0.5F, 0.5F, 0.2F, 20.0F, 0.0F);

    Check(GalacticDensityField::Evaluate(bulgeCenter, MakeDensitySettings()) == 6.0F, "bulge center noiseless density exact base 1 + bulge 5 = 6");

    const float centerVal = GalacticDensityField::Evaluate(Vector3{1.0F, 0.0F, 0.0F}, baseNoiseless);
    const float nearVal = GalacticDensityField::Evaluate(Vector3{0.96F, 0.05F, 0.27F}, baseNoiseless);
    const float farVal = GalacticDensityField::Evaluate(Vector3{0.0F, 0.0F, 1.0F}, baseNoiseless);
    Check(centerVal > nearVal && nearVal > farVal, "bulge center > mid bulge falloff > far falloff monotonic");

    Check(GalacticDensityField::Evaluate(dir, MakeDensitySettings(0.85F, 3.0F, 0.0F, 20.0F, 5.0F, 0.5F, 0.5F, 0.9F, 20.0F, 0.0F))
        > GalacticDensityField::Evaluate(dir, MakeDensitySettings(0.85F, 3.0F, 0.0F, 20.0F, 5.0F, 0.5F, 0.5F, 0.0F, 20.0F, 0.0F)),
        "higher bulgeSoftness widens edge falloff at mid-edge point");

    const GenerationSettings disabledBulge = MakeDensitySettings(0.85F, 3.0F, 0.0F, 20.0F, 0.0F);
    const float baseline = GalacticDensityField::Evaluate(dir, disabledBulge);
    const GenerationSettings zeroWidth = MakeDensitySettings(0.85F, 3.0F, 0.0F, 20.0F, 5.0F, 0.0F);
    const GenerationSettings zeroHeight = MakeDensitySettings(0.85F, 3.0F, 0.0F, 20.0F, 5.0F, 0.5F, 0.0F);
    const GenerationSettings negativeWidth = MakeDensitySettings(0.85F, 3.0F, 0.0F, 20.0F, 5.0F, -0.5F);
    Check(GalacticDensityField::Evaluate(dir, zeroWidth) == baseline, "zero bulgeWidth omits bulge cleanly without NaN");
    Check(GalacticDensityField::Evaluate(dir, zeroHeight) == baseline, "zero bulgeHeight omits bulge cleanly without NaN");
    Check(GalacticDensityField::Evaluate(dir, negativeWidth) == baseline, "negative bulgeWidth omits bulge");
    Check(GalacticDensityField::Evaluate(dir, MakeDensitySettings(), kDefaultGalacticPlaneNormal, Vector3{0.0F, 1.0F, 0.0F}) == baseline,
        "bulgeCenter parallel to planeNormal degeneracy omits bulge only");
    Check(GalacticDensityField::Evaluate(dir, MakeDensitySettings(), kDefaultGalacticPlaneNormal, Vector3{0.0F, 0.0F, 0.0F}) == baseline,
        "zero bulgeCenter omits bulge only");
    Check(GalacticDensityField::Evaluate(dir, MakeDensitySettings(), kDefaultGalacticPlaneNormal, Vector3{std::numeric_limits<float>::quiet_NaN(), 0.0F, 0.0F}) == baseline,
        "non-finite bulgeCenter omits bulge only");
    Check(GalacticDensityField::Evaluate(bulgeCenter, MakeDensitySettings(0.85F, 3.0F, 0.0F, 20.0F, 5.0F, 0.0F, 0.5F, 0.0F, 20.0F, 0.0F)) == 1.0F,
        "zero width at exact bulge center (longDist=0, 0/0 guard) omits bulge cleanly");

    GenerationSettings noiseOffScaleA = MakeDensitySettings(0.85F, 3.0F, 0.0F, 20.0F, 5.0F, 0.5F, 0.5F, 0.3F, 5.0F, 0.0F);
    GenerationSettings noiseOffScaleB = MakeDensitySettings(0.85F, 3.0F, 0.0F, 20.0F, 5.0F, 0.5F, 0.5F, 0.3F, 80.0F, 0.0F);
    Check(GalacticDensityField::Evaluate(dir, noiseOffScaleA) == GalacticDensityField::Evaluate(dir, noiseOffScaleB),
        "bulgeNoiseStrength=0 cancels noise exactly regardless of bulgeNoiseScale");

    int noiseChanged = 0;
    const GenerationSettings noisyA = MakeDensitySettings(0.85F, 3.0F, 0.0F, 20.0F, 5.0F, 0.5F, 0.5F, 0.4F, 20.0F, 0.8F);
    const GenerationSettings noisyB = MakeDensitySettings(0.85F, 3.0F, 0.0F, 20.0F, 5.0F, 0.5F, 0.5F, 0.4F, 60.0F, 0.8F);
    PcgStream stream(777U);
    for (int i = 0; i < 64; ++i)
    {
        const float y = (stream.NextFloat() - 0.5F) * 0.2F;
        const float z = (stream.NextFloat() - 0.5F) * 0.2F;
        const Vector3 d{1.0F, y, z};
        const float a = GalacticDensityField::Evaluate(d, noisyA);
        const float b = GalacticDensityField::Evaluate(d, noisyB);
        Check(std::isfinite(a) && std::isfinite(b) && a >= 0.0F && b >= 0.0F, "noisy density finite non-negative");
        if (a != b)
        {
            ++noiseChanged;
        }
    }
    Check(noiseChanged == 64, "bulgeNoiseScale variation changes all 64 fixed in-bulge directions");
}

void TestNoiseGuardsAndContinuity()
{
    for (const VnCase& c : kVnGolden)
    {
        const float v = GalacticDensityField::ValueNoise(c.Point, c.Seed);
        Check(std::bit_cast<std::uint32_t>(v) == c.Bits, "ValueNoise bit-exact golden");
        Check(v >= 0.0F && v <= 1.0F, "ValueNoise range [0,1]");
    }

    Check(GalacticDensityField::ValueNoise(Vector3{1.0F, 2.0F, 3.0F}, 7U) == HashToUnitFloat(Hash3D(1, 2, 3, 7U)),
        "ValueNoise at exact integer lattice equals corner Hash3D value");

    const Vector3 a = Vector3{3.25F, -1.5F, 0.75F};
    const float va = GalacticDensityField::ValueNoise(a, 42U);
    const float vb = GalacticDensityField::ValueNoise(Vector3{a.X + 0.0001F, a.Y, a.Z}, 42U);
    Check(std::fabs(va - vb) < 0.01F, "trilinear value noise smooth small step inside cell");

    const float leftBoundary = GalacticDensityField::ValueNoise(Vector3{2.0F - 1e-4F, 0.3F, 0.7F}, 42U);
    const float rightBoundary = GalacticDensityField::ValueNoise(Vector3{2.0F + 1e-4F, 0.3F, 0.7F}, 42U);
    Check(std::fabs(leftBoundary - rightBoundary) < 0.01F, "trilinear value noise continuous across integer lattice boundary");

    const std::array<float, 3> nonFinite{std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity()};
    for (const float bad : nonFinite)
    {
        Check(GalacticDensityField::ValueNoise(Vector3{bad, 0.0F, 0.0F}, 1U) == 0.5F, "ValueNoise non-finite X returns 0.5F");
        Check(GalacticDensityField::ValueNoise(Vector3{0.0F, bad, 0.0F}, 1U) == 0.5F, "ValueNoise non-finite Y returns 0.5F");
        Check(GalacticDensityField::ValueNoise(Vector3{0.0F, 0.0F, bad}, 1U) == 0.5F, "ValueNoise non-finite Z returns 0.5F");
    }
    Check(GalacticDensityField::ValueNoise(Vector3{16777218.0F, 0.0F, 0.0F}, 0U) == 0.5F, "ValueNoise floor beyond +2^24 guard returns 0.5F");
    Check(GalacticDensityField::ValueNoise(Vector3{-16777218.0F, 0.0F, 0.0F}, 0U) == 0.5F, "ValueNoise floor below -2^24 guard returns 0.5F");
    Check(GalacticDensityField::ValueNoise(Vector3{16777216.0F, 0.0F, 0.0F}, 0U)
        == HashToUnitFloat(Hash3D(16777216, 0, 0, 0U)), "ValueNoise at +2^24 lattice bound accepted");

    for (const FbmCase& c : kFbmGolden)
    {
        const float f = GalacticDensityField::Fbm(c.Point, c.Octaves, c.Lac, c.Gain, c.Seed);
        Check(std::bit_cast<std::uint32_t>(f) == c.Bits, "Fbm bit-exact golden");
    }
    Check(GalacticDensityField::Fbm(Vector3{1.0F, 2.0F, 3.0F}, 0) == 0.0F, "Fbm octaves 0 returns 0.0F");
    Check(GalacticDensityField::Fbm(Vector3{1.0F, 2.0F, 3.0F}, -4) == 0.0F, "Fbm negative octaves returns 0.0F");
    Check(GalacticDensityField::Fbm(Vector3{std::numeric_limits<float>::infinity(), 0.0F, 0.0F}, 4) == 0.0F, "Fbm non-finite point returns 0.0F");
    Check(GalacticDensityField::Fbm(Vector3{0.1F, 0.2F, 0.3F}, 4, std::numeric_limits<float>::quiet_NaN()) == 0.0F, "Fbm NaN lacunarity returns 0.0F");
    Check(GalacticDensityField::Fbm(Vector3{0.1F, 0.2F, 0.3F}, 4, 2.0F, std::numeric_limits<float>::infinity()) == 0.0F, "Fbm infinite gain returns 0.0F");
    Check(GalacticDensityField::Fbm(Vector3{1.3F, -0.7F, 2.1F}, 64) == GalacticDensityField::Fbm(Vector3{1.3F, -0.7F, 2.1F}, 16), "Fbm octaves clamp to 16");
    Check(GalacticDensityField::Fbm(Vector3{1.3F, -0.7F, 2.1F}, 4, 2.0F, 0.5F, 1U)
        != GalacticDensityField::Fbm(Vector3{1.3F, -0.7F, 2.1F}, 4, 2.0F, 0.5F, 2U), "Fbm seed changes noise");

    PcgStream stream(99U);
    for (int i = 0; i < 5000; ++i)
    {
        const Vector3 p{stream.NextFloat() * 20.0F - 10.0F, stream.NextFloat() * 20.0F - 10.0F, stream.NextFloat() * 20.0F - 10.0F};
        const float f4 = GalacticDensityField::Fbm(p, 4, 2.0F, 0.5F, 3U);
        const float f3 = GalacticDensityField::Fbm(p, 3, 2.0F, 0.5F, 3U);
        Check(f4 >= 0.0F && f4 <= 0.9376F, "4-octave Fbm within raw source amplitude bound 0.9375");
        Check(f3 >= 0.0F && f3 <= 0.8751F, "3-octave Fbm within raw source amplitude bound 0.875");
    }
}

void TestEvaluateGoldensAndInputGuards()
{
    for (const EvalGoldenCase& c : kEvalGolden)
    {
        const GenerationSettings before = c.Settings;
        const float value = GalacticDensityField::Evaluate(c.Dir, c.Settings);
        Check(std::isfinite(value) && value >= 0.0F, std::string(c.Name) + " finite non-negative");
        Check(std::fabs(value - BitsToFloat(c.ExpectedBits)) <= 1e-5F, std::string(c.Name) + " within 1e-5F of independent Python golden");
        Check(c.Settings == before, std::string(c.Name) + " settings not mutated");
    }

    const GenerationSettings s = MakeDensitySettings(0.85F, 3.0F, 2.0F, 20.0F, 5.0F);
    Check(GalacticDensityField::Evaluate(Vector3{0.0F, 0.0F, 0.0F}, s) == 3.0F, "zero finite direction deterministic formula gives base 1 + core 2 = 3");
    for (const Vector3 badDir : {
             Vector3{std::numeric_limits<float>::quiet_NaN(), 0.0F, 0.0F},
             Vector3{0.0F, std::numeric_limits<float>::infinity(), 0.0F},
             Vector3{0.0F, 0.0F, -std::numeric_limits<float>::infinity()}})
    {
        Check(GalacticDensityField::Evaluate(badDir, s) == 1.0F, "non-finite direction returns 1.0F guard");
    }
    for (const Vector3 badNormal : {
             Vector3{0.0F, 0.0F, 0.0F},
             Vector3{0.0F, 0.00005F, 0.0F},
             Vector3{std::numeric_limits<float>::quiet_NaN(), 0.0F, 0.0F},
             Vector3{0.0F, std::numeric_limits<float>::infinity(), 0.0F}})
    {
        Check(GalacticDensityField::Evaluate(Vector3{1.0F, 0.0F, 0.0F}, s, badNormal) == 1.0F, "degenerate/non-finite planeNormal returns 1.0F guard");
    }

    Check(GalacticDensityField::Evaluate(Vector3{1e30F, 0.0F, 0.0F}, s) >= 0.0F, "extreme finite direction returns finite non-negative result");
    Check(std::isfinite(GalacticDensityField::Evaluate(Vector3{0.9F, 0.1F, 0.4F}, MakeDensitySettings(0.85F, 3.0F, 0.0F, 20.0F, 5.0F, 0.5F, 0.5F, 0.5F, 1e30F, 0.8F))),
        "extreme finite noiseScale guarded to finite density");

    GenerationSettings nonNegativeExp = MakeDensitySettings(0.5F, -2.0F, 0.0F, -5.0F, 0.0F);
    Check(GalacticDensityField::Evaluate(Vector3{0.0F, 1.0F, 0.0F}, nonNegativeExp) == 1.0F, "negative finite exponents clamped to 0 so pow(0,0)=1 at pole");

    GenerationSettings seedIndependent = MakeDensitySettings(0.85F, 3.0F, 0.0F, 20.0F, 5.0F, 0.5F, 0.5F, 0.4F, 20.0F, 0.9F);
    const float vSeedA = GalacticDensityField::Evaluate(Vector3{0.8F, 0.2F, -0.5F}, seedIndependent);
    seedIndependent.Seed = 987654;
    const float vSeedB = GalacticDensityField::Evaluate(Vector3{0.8F, 0.2F, -0.5F}, seedIndependent);
    Check(vSeedA == vSeedB, "density field independent of settings.Seed");
}

void TestCanonicalSphereDistribution()
{
    const GenerationSettings s{};
    PcgStream stream(12345U);
    double sumDensity = 0.0;
    double sumNearPlane = 0.0;
    int countNearPlane = 0;
    double sumFarPlane = 0.0;
    int countFarPlane = 0;
    for (int i = 0; i < 16384; ++i)
    {
        const Vector3 d = SphereSampler::Sample(stream);
        const float density = GalacticDensityField::Evaluate(d, s);
        Check(std::isfinite(density) && density >= 0.0F && density <= 32.0F, "canonical Evaluate bounded in [0,32] on unit sphere samples");
        sumDensity += static_cast<double>(density);
        const float ay = std::fabs(d.Y);
        if (ay < 0.2F)
        {
            sumNearPlane += static_cast<double>(density);
            ++countNearPlane;
        }
        else if (ay > 0.8F)
        {
            sumFarPlane += static_cast<double>(density);
            ++countFarPlane;
        }
    }
    Check(countNearPlane > 0 && countFarPlane > 0, "near-plane and far-plane subsets non-empty");
    Check(sumNearPlane / countNearPlane > sumFarPlane / countFarPlane, "mean density higher near galactic plane than high latitude");
    Check(sumDensity / 16384.0 > 0.0, "overall mean canonical density positive");
}

std::string HexU32(std::uint32_t value)
{
    constexpr char digits[] = "0123456789ABCDEF";
    std::string text(10, '0');
    text[0] = '0';
    text[1] = 'x';
    for (int i = 0; i < 8; ++i)
    {
        text[static_cast<std::size_t>(2 + i)] = digits[(value >> ((7 - i) * 4)) & 0xFU];
    }
    return text;
}

std::string HexU64(std::uint64_t value)
{
    constexpr char digits[] = "0123456789ABCDEF";
    std::string text(18, '0');
    text[0] = '0';
    text[1] = 'x';
    for (int i = 0; i < 16; ++i)
    {
        text[static_cast<std::size_t>(2 + i)] = digits[(value >> ((15 - i) * 4)) & 0xFU];
    }
    return text;
}

void PrintGolden()
{
    for (const VnCase& c : kVnGolden)
    {
        std::cout << "VN_GOLDEN " << HexU32(std::bit_cast<std::uint32_t>(GalacticDensityField::ValueNoise(c.Point, c.Seed))) << '\n';
    }
    for (const FbmCase& c : kFbmGolden)
    {
        std::cout << "FBM_GOLDEN " << HexU32(std::bit_cast<std::uint32_t>(GalacticDensityField::Fbm(c.Point, c.Octaves, c.Lac, c.Gain, c.Seed))) << '\n';
    }
    for (const EvalGoldenCase& c : kEvalGolden)
    {
        std::cout << "EVAL_GOLDEN " << HexU32(std::bit_cast<std::uint32_t>(GalacticDensityField::Evaluate(c.Dir, c.Settings))) << '\n';
    }

    std::uint64_t digest = 0xCBF29CE484222325ULL;
    const auto mix = [&digest](std::uint32_t w) {
        digest = (digest ^ static_cast<std::uint64_t>(w)) * 0x100000001B3ULL;
    };
    PcgStream stream(424242U);
    const GenerationSettings settings = MakeDensitySettings(0.85F, 3.0F, 2.5F, 25.0F, 6.0F, 0.4F, 0.3F, 0.6F, 35.0F, 0.7F);
    for (int i = 0; i < 8192; ++i)
    {
        const Vector3 d = SphereSampler::Sample(stream);
        mix(std::bit_cast<std::uint32_t>(GalacticDensityField::Evaluate(d, settings)));
        const Vector3 p{stream.NextFloat() * 16.0F - 8.0F, stream.NextFloat() * 16.0F - 8.0F, stream.NextFloat() * 16.0F - 8.0F};
        mix(std::bit_cast<std::uint32_t>(GalacticDensityField::ValueNoise(p, 123U)));
        mix(std::bit_cast<std::uint32_t>(GalacticDensityField::Fbm(p, 4, 2.0F, 0.5F, 456U)));
    }
    std::cout << "CORPUS_DIGEST " << HexU64(digest) << '\n';
}
}

int main(int argc, char** argv)
{
    if (argc == 2 && std::string_view(argv[1]) == "--golden")
    {
        PrintGolden();
        return 0;
    }
    if (argc != 1)
    {
        std::cerr << "Usage: GalacticDensityTests.exe [--golden]\n";
        return 2;
    }

    TestNamedConstantsAndFlatness();
    TestDiscBandAndPlaneOrientation();
    TestBulgeAndNoiseBehavior();
    TestNoiseGuardsAndContinuity();
    TestEvaluateGoldensAndInputGuards();
    TestCanonicalSphereDistribution();

    if (Failures != 0)
    {
        std::cerr << Failures << " GalacticDensityTests checks failed\n";
        return 1;
    }

    std::cout << "GalacticDensityTests: all checks passed (" << Checks << " checks)\n";
    return 0;
}
