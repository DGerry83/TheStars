#include "TheStars/Core/CatalogValidator.h"
#include "TheStars/Core/GenerationSettings.h"
#include "TheStars/Core/ProceduralCatalogGenerator.h"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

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

constexpr std::uint64_t kSmallGoldenDigest = 0x88700DAA40A7A724ULL;

void Mix64(std::uint64_t& digest, std::uint64_t word) noexcept
{
    digest = (digest ^ word) * 0x100000001B3ULL;
}

void MixFloat(std::uint64_t& digest, float value) noexcept
{
    Mix64(digest, static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(value)));
}

void MixString(std::uint64_t& digest, const std::string& text)
{
    for (const unsigned char ch : text)
    {
        Mix64(digest, static_cast<std::uint64_t>(ch));
    }
    Mix64(digest, 0xFFULL);
}

std::uint64_t ComputeCatalogDigest(const Catalog& catalog)
{
    std::uint64_t digest = 0xCBF29CE484222325ULL;
    Mix64(digest, catalog.Id().High);
    Mix64(digest, catalog.Id().Low);
    const bool hasRecipeVersion = catalog.RecipeVersion().has_value();
    Mix64(digest, hasRecipeVersion ? 1U : 0U);
    Mix64(digest, catalog.RecipeVersion().value_or(0U));

    const CatalogMetadata& m = catalog.Metadata();
    MixString(digest, m.DisplayName);
    Mix64(digest, static_cast<std::uint32_t>(m.Origin));
    Mix64(digest, m.ReadOnly ? 1U : 0U);
    Mix64(digest, m.HeroCount);
    MixFloat(digest, m.Rotation.X);
    MixFloat(digest, m.Rotation.Y);
    MixFloat(digest, m.Rotation.Z);
    MixString(digest, m.CreatedUtc);
    MixString(digest, m.SourceName);
    MixString(digest, m.SourceVersion);
    MixString(digest, m.DataLicense);
    Mix64(digest, static_cast<std::uint32_t>(m.GenerationSeed));
    for (const float p : m.GenerationParams)
    {
        MixFloat(digest, p);
    }
    Mix64(digest, m.HasCustomName ? 1U : 0U);
    Mix64(digest, catalog.Size());

    for (const StarRecord& star : catalog.Stars())
    {
        Mix64(digest, static_cast<std::uint32_t>(star.Id.Origin));
        Mix64(digest, star.Id.Value);
        Mix64(digest, static_cast<std::uint32_t>(star.SpectralType));
        Mix64(digest, static_cast<std::uint32_t>(star.Flags));
        MixFloat(digest, star.Direction.X);
        MixFloat(digest, star.Direction.Y);
        MixFloat(digest, star.Direction.Z);
        MixFloat(digest, star.ApparentMagnitude);
        MixFloat(digest, star.Color.R);
        MixFloat(digest, star.Color.G);
        MixFloat(digest, star.Color.B);
        MixFloat(digest, star.TemperatureK);
        Mix64(digest, star.DistancePc.has_value() ? 1U : 0U);
        MixFloat(digest, star.DistancePc.value_or(0.0F));
    }
    return digest;
}

std::string HexU64(std::uint64_t value)
{
    std::ostringstream stream;
    stream << "0x" << std::hex << std::nouppercase << value;
    return stream.str();
}

void CheckStarRecordNonPadded(const StarRecord& star)
{
    Check(star.Id.Origin == CatalogOrigin::Procedural, "star source ID origin Procedural");
    Check(star.Direction.IsFinite() && std::fabs(star.Direction.LengthSquared() - 1.0F) <= 1e-4F, "star unit finite direction");
    Check(star.DistancePc.has_value() && std::isfinite(*star.DistancePc) && *star.DistancePc > 0.0F, "star positive distance present");
    Check(std::isfinite(star.TemperatureK) && star.TemperatureK > 0.0F, "star positive temperature");
    Check(star.Color.IsFinite() && star.Color.R >= 0.0F && star.Color.G >= 0.0F && star.Color.B >= 0.0F, "star non-negative color");
    Check(std::isfinite(star.ApparentMagnitude), "star finite magnitude");
}

void CheckCatalogContract(const Catalog& cat, const GenerationRecipe& recipe, bool expectFullCount)
{
    const CatalogMetadata& m = cat.Metadata();
    const GenerationSettings& s = recipe.Settings;
    Check(cat.Id() == CatalogId{0, 0}, "CatalogId unassigned {0,0}");
    Check(cat.RecipeVersion().has_value() && *cat.RecipeVersion() == static_cast<std::uint32_t>(recipe.AlgorithmVersion),
        "Catalog RecipeVersion holds algorithm version 1");
    Check(cat.Size() <= static_cast<std::size_t>(s.Count), "Actual count never exceeds requested Count");
    if (expectFullCount)
    {
        Check(cat.Size() == static_cast<std::size_t>(s.Count), "Full requested count reached");
    }

    Check(m.DisplayName == "Procedural Sky", "Metadata DisplayName Procedural Sky");
    Check(m.Origin == CatalogOrigin::Procedural, "Metadata origin Procedural");
    Check(!m.ReadOnly, "Metadata ReadOnly false");
    Check(m.HasCustomName, "Metadata HasCustomName true");
    Check(m.HeroCount == static_cast<std::uint32_t>(std::count_if(cat.Stars().begin(), cat.Stars().end(), [](const StarRecord& st) { return st.IsHero(); })),
        "Metadata HeroCount equals actual hero flags");
    Check(m.Rotation == EulerDegrees(0.0F, 0.0F, 0.0F), "Metadata zero rotation");
    Check(m.CreatedUtc.empty(), "Metadata empty CreatedUtc");
    Check(m.SourceName == "TheStars", "Metadata SourceName TheStars");
    Check(m.SourceVersion == "1", "Metadata SourceVersion 1");
    Check(m.DataLicense.empty(), "Metadata empty DataLicense");
    Check(m.GenerationSeed == s.Seed, "Metadata GenerationSeed matches settings");
    const std::array<float, 8> expectedParams{
        s.MinMagnitude, s.MaxMagnitude, s.MagnitudeBias, s.Clustering,
        s.PopulationBias, s.MainSequenceStrength, s.RedGiantFrequency, s.DiscFlatness};
    Check(m.GenerationParams == expectedParams, "Metadata GenerationParams in C03 order");

    const std::size_t heroes = m.HeroCount;
    Check(heroes <= cat.Size(), "Hero partition size <= catalog size");
    std::vector<std::uint64_t> ids;
    ids.reserve(cat.Size());
    for (std::size_t i = 0; i < cat.Size(); ++i)
    {
        const StarRecord& star = cat.Stars()[i];
        CheckStarRecordNonPadded(star);
        ids.push_back(star.Id.Value);
        if (i < heroes)
        {
            Check(star.IsHero(), "Hero flag inside hero prefix partition");
            Check(star.Id.Value >= 1ULL && star.Id.Value <= heroes, "Hero ID in 1..heroCount acceptance range");
            if (i > 0)
            {
                Check(cat.Stars()[i - 1].ApparentMagnitude <= star.ApparentMagnitude, "Hero magnitudes sorted ascending");
            }
        }
        else
        {
            Check(!star.IsHero(), "Regular flag outside hero prefix");
            Check(star.Id.Value > heroes && star.Id.Value <= cat.Size(), "Regular ID in heroCount+1..Size acceptance range");
            if (i > heroes)
            {
                Check(cat.Stars()[i - 1].ApparentMagnitude <= star.ApparentMagnitude, "Regular magnitudes sorted ascending");
            }
        }
    }

    std::sort(ids.begin(), ids.end());
    bool gapless = ids.size() == cat.Size();
    for (std::size_t i = 0; i < ids.size(); ++i)
    {
        if (ids[i] != static_cast<std::uint64_t>(i + 1U))
        {
            gapless = false;
        }
    }
    Check(gapless, "IDs are unique gapless 1..actualSize with no padding");

    const ValidationReport report = CatalogValidator::Validate(cat, "test");
    Check(!report.HasErrors() && report.IsValid(), "C04 CatalogValidator passes generated catalog");
    Check(report.AcceptedCount == cat.Size() && report.RejectedCount == 0U, "C04 accepts all generated records");
}

bool SameRecipeBits(const GenerationRecipe& a, const GenerationRecipe& b) noexcept
{
    if (a.SchemaVersion != b.SchemaVersion || a.AlgorithmVersion != b.AlgorithmVersion)
    {
        return false;
    }
    const GenerationSettings& x = a.Settings;
    const GenerationSettings& y = b.Settings;
    if (x.AlgorithmVersion != y.AlgorithmVersion || x.Seed != y.Seed || x.Count != y.Count || x.HeroCount != y.HeroCount)
    {
        return false;
    }
    const float GenerationSettings::* floats[] = {
        &GenerationSettings::MinMagnitude, &GenerationSettings::MaxMagnitude,
        &GenerationSettings::MainSequenceStrength, &GenerationSettings::RedGiantFrequency,
        &GenerationSettings::ColorSaturation, &GenerationSettings::MagnitudeBias,
        &GenerationSettings::PopulationBias, &GenerationSettings::Clustering,
        &GenerationSettings::DiscFlatness, &GenerationSettings::DiscFalloff,
        &GenerationSettings::BandBoost, &GenerationSettings::BandSharpness,
        &GenerationSettings::BulgeIntensity, &GenerationSettings::BulgeWidth,
        &GenerationSettings::BulgeHeight, &GenerationSettings::BulgeSoftness,
        &GenerationSettings::BulgeNoiseScale, &GenerationSettings::BulgeNoiseStrength};
    for (const float GenerationSettings::* member : floats)
    {
        if (std::bit_cast<std::uint32_t>(x.*member) != std::bit_cast<std::uint32_t>(y.*member))
        {
            return false;
        }
    }
    return true;
}

void ExpectInvalidRecipe(const GenerationRecipe& recipe, const std::string& label, std::optional<std::string> expectedField = std::nullopt)
{
    const GenerationRecipe before = recipe;
    const Result<Catalog> result = ProceduralCatalogGenerator::Generate(recipe);
    Check(result.HasError() && !result.HasValue(), label + " fails without partial catalog");
    if (result.HasError())
    {
        Check(result.Error().Code == ErrorCode::InvalidSettings, label + " error code InvalidSettings");
        Check(!result.Error().Message.empty(), label + " error message present");
        if (expectedField.has_value())
        {
            Check(result.Error().Field.has_value() && *result.Error().Field == *expectedField, label + " expected field");
        }
    }
    Check(SameRecipeBits(recipe, before), label + " recipe bit-exact unchanged on failure");
}

void TestDefaultGenerationAndDeterminism()
{
    const GenerationRecipe recipe{};
    const GenerationRecipe before = recipe;
    const auto t0 = std::chrono::steady_clock::now();
    const Result<Catalog> r1 = ProceduralCatalogGenerator::Generate(recipe);
    const auto t1 = std::chrono::steady_clock::now();
    Check(r1.HasValue(), "Default recipe generates value");
    if (!r1.HasValue())
    {
        return;
    }
    const double elapsedMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    CheckCatalogContract(r1.Value(), recipe, true);
    Check(r1.Value().Metadata().HeroCount == 128U, "Default actual hero count 128");

    const Result<Catalog> r2 = ProceduralCatalogGenerator::Generate(recipe);
    Check(r2.HasValue() && r1.Value() == r2.Value(), "Two Generate calls with same recipe produce value-identical Catalog");
    Check(ComputeCatalogDigest(r1.Value()) == ComputeCatalogDigest(r2.Value()), "Same recipe same digest in-process");
    Check(recipe == before, "Default recipe not mutated");

    GenerationRecipe otherSeed = recipe;
    otherSeed.Settings.Seed = 54321;
    const Result<Catalog> rOther = ProceduralCatalogGenerator::Generate(otherSeed);
    Check(rOther.HasValue() && !(rOther.Value() == r1.Value()), "Different seed produces different records");
    Check(ComputeCatalogDigest(rOther.Value()) != ComputeCatalogDigest(r1.Value()), "Different seed produces different digest");

    std::cout << "DEFAULT_TEST_RUN count=" << r1.Value().Size()
        << " heroes=" << r1.Value().Metadata().HeroCount
        << " elapsed_ms=" << std::fixed << std::setprecision(3) << elapsedMs
        << " digest=" << HexU64(ComputeCatalogDigest(r1.Value())) << '\n';
}

void TestSmallGoldenPinned()
{
    GenerationRecipe small{};
    small.Settings.Count = 64;
    small.Settings.HeroCount = 16;
    const Result<Catalog> result = ProceduralCatalogGenerator::Generate(small);
    Check(result.HasValue() && ComputeCatalogDigest(result.Value()) == kSmallGoldenDigest,
        "Pinned small golden catalog digest");
}

void TestSmallBoundariesAndRedGiantRules()
{
    GenerationRecipe minRecipe{};
    minRecipe.Settings.Count = 64;
    minRecipe.Settings.HeroCount = 16;
    const Result<Catalog> minResult = ProceduralCatalogGenerator::Generate(minRecipe);
    Check(minResult.HasValue(), "Canonical minimum Count=64 HeroCount=16 succeeds");
    if (minResult.HasValue())
    {
        CheckCatalogContract(minResult.Value(), minRecipe, true);
    }

    GenerationRecipe ratioRecipe{};
    ratioRecipe.Settings.Count = 4096;
    ratioRecipe.Settings.HeroCount = 1024;
    const Result<Catalog> ratioResult = ProceduralCatalogGenerator::Generate(ratioRecipe);
    Check(ratioResult.HasValue() && ratioResult.Value().Size() == 4096, "HeroCount 1024 at Count 4096 ratio boundary succeeds");

    for (const int seed : {0, 2147483647})
    {
        GenerationRecipe s = minRecipe;
        s.Settings.Seed = seed;
        const Result<Catalog> r = ProceduralCatalogGenerator::Generate(s);
        Check(r.HasValue(), "Canonical seed boundary generates");
        if (r.HasValue())
        {
            CheckCatalogContract(r.Value(), s, true);
        }
    }

    GenerationRecipe flatZero{};
    flatZero.Settings.Count = 128;
    flatZero.Settings.HeroCount = 16;
    flatZero.Settings.DiscFlatness = 0.0F;
    Check(ProceduralCatalogGenerator::Generate(flatZero).HasValue(), "DiscFlatness 0 early-out valid");

    GenerationRecipe allRedHero{};
    allRedHero.Settings.Count = 128;
    allRedHero.Settings.HeroCount = 16;
    allRedHero.Settings.RedGiantFrequency = 1.0F;
    const Result<Catalog> redHeroResult = ProceduralCatalogGenerator::Generate(allRedHero);
    Check(redHeroResult.HasValue(), "RedGiantFrequency 1 valid");
    if (redHeroResult.HasValue())
    {
        for (std::size_t i = 0; i < redHeroResult.Value().Metadata().HeroCount; ++i)
        {
            Check(redHeroResult.Value().Stars()[i].TemperatureK == 3500.0F, "Direct RedGiantFrequency 1 makes all heroes red-branch 3500 K");
        }
    }

    GenerationRecipe magBound{};
    magBound.Settings.MinMagnitude = 3.0F;
    magBound.Settings.MaxMagnitude = 5.0F;
    magBound.Settings.Count = 128;
    magBound.Settings.HeroCount = 16;
    Check(ProceduralCatalogGenerator::Generate(magBound).HasValue(), "Canonical min/max magnitude narrowest descriptor separation valid");

    GenerationRecipe inMem{};
    inMem.Settings.Count = 64;
    inMem.Settings.HeroCount = 16;
    const Catalog cat = ProceduralCatalogGenerator::Generate(inMem).Value();
    for (std::size_t i = 0; i < cat.Size(); ++i)
    {
        const SourceRecordId roundTrip = SourceRecordId::FromLegacy(
            CatalogOrigin::Procedural, static_cast<std::int32_t>(cat.Stars()[i].Id.Value), i);
        Check(roundTrip.Value == cat.Stars()[i].Id.Value, "Sequential nonzero IDs round-trip legacy FromLegacy value mapping");
    }
}

void TestInvalidRecipesAndMismatches()
{
    GenerationRecipe r{};
    r.SchemaVersion = 2;
    ExpectInvalidRecipe(r, "SchemaVersion 2", std::string("recipe.schemaVersion"));
    r = GenerationRecipe{};
    r.SchemaVersion = 0;
    ExpectInvalidRecipe(r, "SchemaVersion 0", std::string("recipe.schemaVersion"));

    r = GenerationRecipe{};
    r.AlgorithmVersion = 2;
    ExpectInvalidRecipe(r, "Recipe algorithm version 2 mismatch", std::string("recipe.algorithmVersion"));
    r = GenerationRecipe{};
    r.Settings.AlgorithmVersion = 2;
    ExpectInvalidRecipe(r, "Settings algorithm version 2 mismatch", std::string("generation.algorithmVersion"));
    r.AlgorithmVersion = 2;
    ExpectInvalidRecipe(r, "Both algorithm versions 2 unsupported");

    r = GenerationRecipe{};
    r.Settings.Count = 0;
    ExpectInvalidRecipe(r, "Count 0 rejected without partial catalog", std::string("generation.count"));
    r.Settings.Count = 1;
    ExpectInvalidRecipe(r, "Count 1 fails hero ratio");
    r = GenerationRecipe{};
    r.Settings.HeroCount = 15;
    ExpectInvalidRecipe(r, "HeroCount 15 below 16");
    r.Settings.HeroCount = 1025;
    r.Settings.Count = 500000;
    ExpectInvalidRecipe(r, "HeroCount 1025 above 1024");
    r = GenerationRecipe{};
    r.Settings.Count = 400;
    r.Settings.HeroCount = 200;
    ExpectInvalidRecipe(r, "HeroCount above Count/4");

    r = GenerationRecipe{};
    r.Settings.MinMagnitude = 1.0F;
    r.Settings.MaxMagnitude = 2.0F;
    ExpectInvalidRecipe(r, "MaxMagnitude below canonical min 5", std::string("generation.maxMagnitude"));
    r = GenerationRecipe{};
    r.Settings.PopulationBias = std::numeric_limits<float>::quiet_NaN();
    ExpectInvalidRecipe(r, "Non-finite PopulationBias");
    r = GenerationRecipe{};
    r.Settings.Seed = -1;
    ExpectInvalidRecipe(r, "Negative seed rejected");
    r = GenerationRecipe{};
    r.Settings.Seed = -5;
    ExpectInvalidRecipe(r, "Negative seed -5 rejected");
}

void TestRejectionHeavyAndClustering()
{
    GenerationRecipe heavy{};
    heavy.Settings.Count = 64;
    heavy.Settings.HeroCount = 16;
    heavy.Settings.DiscFlatness = 1.0F;
    heavy.Settings.DiscFalloff = 10.0F;
    heavy.Settings.Clustering = 1.0F;
    heavy.Settings.MagnitudeBias = 0.5F;
    heavy.Settings.BulgeIntensity = 0.0F;
    const Result<Catalog> rHeavy = ProceduralCatalogGenerator::Generate(heavy);
    Check(rHeavy.HasValue(), "Rejection-heavy canonical settings return valid catalog without failure");
    if (rHeavy.HasValue())
    {
        CheckCatalogContract(rHeavy.Value(), heavy, false);
        std::cout << "REJECTION_HEAVY count=" << rHeavy.Value().Size()
            << " heroes=" << rHeavy.Value().Metadata().HeroCount << '\n';
    }

    GenerationRecipe clusterA{};
    clusterA.Settings.Count = 512;
    clusterA.Settings.HeroCount = 64;
    clusterA.Settings.Clustering = 0.0F;
    GenerationRecipe clusterB = clusterA;
    clusterB.Settings.Clustering = 1.0F;
    const Result<Catalog> a = ProceduralCatalogGenerator::Generate(clusterA);
    const Result<Catalog> b = ProceduralCatalogGenerator::Generate(clusterB);
    Check(a.HasValue() && b.HasValue(), "Clustering 0 and 1 both generate");
    if (a.HasValue() && b.HasValue())
    {
        CheckCatalogContract(a.Value(), clusterA, true);
        CheckCatalogContract(b.Value(), clusterB, true);
        Check(!(a.Value() == b.Value()), "Clustering setting changes generated catalog");
    }
}

GenerationRecipe MakeSmallGoldenRecipe()
{
    GenerationRecipe recipe{};
    recipe.Settings.Count = 64;
    recipe.Settings.HeroCount = 16;
    return recipe;
}

void PrintRecordGolden(const StarRecord& st)
{
    std::cout << "STAR " << static_cast<std::uint32_t>(st.Id.Origin)
        << ' ' << st.Id.Value
        << ' ' << static_cast<std::uint32_t>(st.SpectralType)
        << ' ' << static_cast<std::uint32_t>(st.Flags)
        << ' ' << std::hex
        << std::bit_cast<std::uint32_t>(st.Direction.X) << ' '
        << std::bit_cast<std::uint32_t>(st.Direction.Y) << ' '
        << std::bit_cast<std::uint32_t>(st.Direction.Z) << ' '
        << std::bit_cast<std::uint32_t>(st.ApparentMagnitude) << ' '
        << std::bit_cast<std::uint32_t>(st.Color.R) << ' '
        << std::bit_cast<std::uint32_t>(st.Color.G) << ' '
        << std::bit_cast<std::uint32_t>(st.Color.B) << ' '
        << std::bit_cast<std::uint32_t>(st.TemperatureK) << ' '
        << std::bit_cast<std::uint32_t>(st.DistancePc.value_or(0.0F))
        << std::dec << '\n';
}

void RunGoldenMode()
{
    const GenerationRecipe small = MakeSmallGoldenRecipe();
    const Result<Catalog> a = ProceduralCatalogGenerator::Generate(small);
    if (a.HasValue())
    {
        std::cout << "GOLDEN_SMALL size=" << a.Value().Size()
            << " heroes=" << a.Value().Metadata().HeroCount
            << " digest=" << std::hex << ComputeCatalogDigest(a.Value()) << std::dec << '\n';
        for (std::size_t i = 0; i < a.Value().Stars().size() && i < 8U; ++i)
        {
            PrintRecordGolden(a.Value().Stars()[i]);
        }
    }

    GenerationRecipe seedB = small;
    seedB.Settings.Seed = 54321;
    const Result<Catalog> b = ProceduralCatalogGenerator::Generate(seedB);
    if (b.HasValue())
    {
        std::cout << "GOLDEN_SEED_B size=" << b.Value().Size()
            << " heroes=" << b.Value().Metadata().HeroCount
            << " digest=" << std::hex << ComputeCatalogDigest(b.Value()) << std::dec << '\n';
    }

    const Result<Catalog> def = ProceduralCatalogGenerator::Generate(GenerationRecipe{});
    if (def.HasValue())
    {
        std::cout << "GOLDEN_DEFAULT50K size=" << def.Value().Size()
            << " heroes=" << def.Value().Metadata().HeroCount
            << " digest=" << std::hex << ComputeCatalogDigest(def.Value()) << std::dec << '\n';
    }
}

int RunBenchDefaultMode()
{
    const GenerationRecipe recipe{};
    const auto t0 = std::chrono::steady_clock::now();
    const Result<Catalog> result = ProceduralCatalogGenerator::Generate(recipe);
    const auto t1 = std::chrono::steady_clock::now();
    const double elapsedMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    if (!result.HasValue())
    {
        std::cout << "DEFAULT_50K_FAILED elapsed_ms=" << std::fixed << std::setprecision(3) << elapsedMs << '\n';
        return 1;
    }
    const bool c04Valid = CatalogValidator::Validate(result.Value(), "bench").IsValid();
    std::size_t regulars = 0;
    for (const StarRecord& st : result.Value().Stars())
    {
        if (!st.IsHero())
        {
            ++regulars;
        }
    }
    std::cout << "DEFAULT_50K count=" << result.Value().Size()
        << " heroCount=" << result.Value().Metadata().HeroCount
        << " regularCount=" << regulars
        << " elapsed_ms=" << std::fixed << std::setprecision(3) << elapsedMs
        << " c04_valid=" << (c04Valid ? 1 : 0)
        << " digest=" << std::hex << ComputeCatalogDigest(result.Value()) << std::dec << '\n';
    return c04Valid ? 0 : 1;
}
}

int main(int argc, char** argv)
{
    if (argc == 2 && std::string_view(argv[1]) == "--golden")
    {
        RunGoldenMode();
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--bench-default")
    {
        return RunBenchDefaultMode();
    }
    if (argc != 1)
    {
        std::cerr << "Usage: GenerationTests.exe [--golden|--bench-default]\n";
        return 2;
    }

    TestDefaultGenerationAndDeterminism();
    TestSmallGoldenPinned();
    TestSmallBoundariesAndRedGiantRules();
    TestInvalidRecipesAndMismatches();
    TestRejectionHeavyAndClustering();

    if (Failures != 0)
    {
        std::cerr << Failures << " GenerationTests checks failed\n";
        return 1;
    }
    std::cout << "GenerationTests: all checks passed (" << Checks << " checks)\n";
    return 0;
}
