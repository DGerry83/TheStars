#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/CatalogMetadata.h"
#include "TheStars/Core/CatalogValidator.h"
#include "TheStars/Core/Color.h"
#include "TheStars/Core/Error.h"
#include "TheStars/Core/MathTypes.h"
#include "TheStars/Core/Result.h"
#include "TheStars/Core/StarRecord.h"
#include "TheStars/Core/ValidationReport.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
using namespace TheStars;

static_assert(std::is_same_v<std::underlying_type_t<CatalogOrigin>, std::uint32_t>);
static_assert(static_cast<std::uint32_t>(CatalogOrigin::Hyg) == 0);
static_assert(static_cast<std::uint32_t>(CatalogOrigin::Legacy) == 1);
static_assert(static_cast<std::uint32_t>(CatalogOrigin::Procedural) == 2);
static_assert(static_cast<std::uint32_t>(CatalogOrigin::Synthetic) == 3);

static_assert(std::is_same_v<std::underlying_type_t<SpectralType>, std::uint32_t>);
static_assert(static_cast<std::uint32_t>(SpectralType::O) == 0);
static_assert(static_cast<std::uint32_t>(SpectralType::B) == 1);
static_assert(static_cast<std::uint32_t>(SpectralType::A) == 2);
static_assert(static_cast<std::uint32_t>(SpectralType::F) == 3);
static_assert(static_cast<std::uint32_t>(SpectralType::G) == 4);
static_assert(static_cast<std::uint32_t>(SpectralType::K) == 5);
static_assert(static_cast<std::uint32_t>(SpectralType::M) == 6);
static_assert(static_cast<std::uint32_t>(SpectralType::L) == 7);
static_assert(static_cast<std::uint32_t>(SpectralType::Unknown) == 255);

static_assert(std::is_same_v<std::underlying_type_t<StarFlags>, std::uint32_t>);
static_assert(static_cast<std::uint32_t>(StarFlags::None) == 0);
static_assert(static_cast<std::uint32_t>(StarFlags::Hero) == 1);
static_assert(HasFlag(StarFlags::Hero, StarFlags::Hero));
static_assert(!HasFlag(StarFlags::None, StarFlags::Hero));
static_assert(HasFlag(static_cast<StarFlags>(0x80000001u), StarFlags::Hero));

static_assert(std::is_same_v<decltype(SourceRecordId::FromLegacy(CatalogOrigin::Hyg, 1, 0)), SourceRecordId>);
static_assert(SourceRecordId::FromLegacy(CatalogOrigin::Hyg, 11767, 5).Value == 11767);
static_assert(SourceRecordId::FromLegacy(CatalogOrigin::Hyg, 0, 0).Value == SourceRecordId::ZeroHipMarker);
static_assert(SourceRecordId::FromLegacy(CatalogOrigin::Hyg, 0, 3).ToLegacyHipparcos() == 0);
static_assert(SourceRecordId::FromLegacy(CatalogOrigin::Hyg, -1, 0).Value == 0xFFFFFFFFULL);
static_assert(SourceRecordId::FromLegacy(CatalogOrigin::Hyg, -1, 0).ToLegacyHipparcos() == -1);

static_assert(std::is_same_v<decltype(std::declval<const Catalog>().Metadata()), const CatalogMetadata&>);
static_assert(std::is_same_v<decltype(std::declval<Catalog>().Metadata()), const CatalogMetadata&>);
static_assert(std::is_same_v<decltype(std::declval<const Catalog>().Stars()), const std::vector<StarRecord>&>);
static_assert(std::is_same_v<decltype(std::declval<Catalog>().Stars()), const std::vector<StarRecord>&>);
static_assert(std::is_same_v<decltype(std::declval<const Catalog>().Id()), CatalogId>);
static_assert(std::is_same_v<decltype(std::declval<const Catalog>().RecipeVersion()), std::optional<std::uint32_t>>);
static_assert(std::is_same_v<decltype(std::declval<const Catalog>().WithId(CatalogId{})), Catalog>);
static_assert(std::is_copy_constructible_v<Catalog> && std::is_copy_assignable_v<Catalog>);
static_assert(std::is_move_constructible_v<Catalog> && std::is_move_assignable_v<Catalog>);
static_assert(std::is_same_v<decltype(CatalogMetadata::GenerationSeed), int>);
static_assert(std::is_same_v<decltype(CatalogMetadata::GenerationParams), std::array<float, 8>>);
static_assert(std::is_same_v<decltype(CatalogMetadata::HasCustomName), bool>);

int Failures = 0;

void Check(bool condition, const char* label)
{
    if (!condition)
    {
        ++Failures;
        std::cerr << "FAIL: " << label << '\n';
    }
}

CatalogMetadata MakeMetadata(CatalogOrigin origin, const char* name)
{
    CatalogMetadata metadata;
    metadata.DisplayName = name;
    metadata.Origin = origin;
    metadata.ReadOnly = true;
    metadata.HeroCount = 1;
    metadata.Rotation = EulerDegrees{290.0F, 0.0F, 23.33F};
    metadata.CreatedUtc = "2026-12-24T00:00:00Z";
    metadata.SourceName = "HYG";
    metadata.SourceVersion = "v42";
    metadata.DataLicense = "CC BY-SA 4.0";
    metadata.GenerationSeed = 42;
    metadata.GenerationParams = {-1.0F, 10.0F, 0.25F, 0.6F, -0.1F, 0.8F, 0.05F, 0.85F};
    metadata.HasCustomName = true;
    return metadata;
}

StarRecord MakeRecord(std::uint64_t value, float magnitude)
{
    StarRecord star;
    star.Id = SourceRecordId{CatalogOrigin::Hyg, value};
    star.DistancePc = 8.6F;
    star.SpectralType = SpectralType::A;
    star.Flags = StarFlags::Hero;
    star.Direction = Vector3{0.0F, 0.0F, 1.0F};
    star.ApparentMagnitude = magnitude;
    star.Color = Color3{0.9F, 0.95F, 1.0F};
    star.TemperatureK = 9600.0F;
    return star;
}

StarRecord MakeValidStar(std::uint64_t value, CatalogOrigin origin = CatalogOrigin::Hyg)
{
    StarRecord star;
    star.Id = SourceRecordId{origin, value};
    star.DistancePc = 8.6F;
    star.SpectralType = SpectralType::A;
    star.Flags = StarFlags::None;
    star.Direction = Vector3{0.0F, 0.0F, 1.0F};
    star.ApparentMagnitude = -0.5F;
    star.Color = Color3{0.1F, 0.2F, 0.3F};
    star.TemperatureK = 5800.0F;
    return star;
}

Catalog MakeValidationCatalog(
    std::vector<StarRecord> stars,
    CatalogOrigin metadataOrigin = CatalogOrigin::Hyg,
    CatalogId id = CatalogId{})
{
    CatalogMetadata metadata;
    metadata.Origin = metadataOrigin;
    metadata.HeroCount = 0;
    for (const StarRecord& star : stars)
    {
        if (star.IsHero())
        {
            ++metadata.HeroCount;
        }
    }
    return Catalog{id, metadata, std::move(stars)};
}

bool HasErrorForField(const ValidationReport& report, const std::string& field)
{
    for (const Error& error : report.Errors)
    {
        if (error.Code == ErrorCode::InvalidField && error.Field.has_value() && *error.Field == field && !error.Message.empty())
        {
            return true;
        }
    }
    return false;
}

bool SameFloatBits(float a, float b)
{
    return std::bit_cast<std::uint32_t>(a) == std::bit_cast<std::uint32_t>(b);
}

bool SameCatalogContents(const Catalog& a, const Catalog& b)
{
    if (a.Id() != b.Id() || a.RecipeVersion() != b.RecipeVersion() || a.Size() != b.Size())
    {
        return false;
    }
    const CatalogMetadata& ma = a.Metadata();
    const CatalogMetadata& mb = b.Metadata();
    if (ma.DisplayName != mb.DisplayName || ma.Origin != mb.Origin || ma.ReadOnly != mb.ReadOnly || ma.HeroCount != mb.HeroCount ||
        !SameFloatBits(ma.Rotation.X, mb.Rotation.X) || !SameFloatBits(ma.Rotation.Y, mb.Rotation.Y) || !SameFloatBits(ma.Rotation.Z, mb.Rotation.Z) ||
        ma.CreatedUtc != mb.CreatedUtc || ma.SourceName != mb.SourceName || ma.SourceVersion != mb.SourceVersion || ma.DataLicense != mb.DataLicense ||
        ma.GenerationSeed != mb.GenerationSeed || ma.GenerationParams != mb.GenerationParams || ma.HasCustomName != mb.HasCustomName)
    {
        return false;
    }
    for (std::size_t i = 0; i < a.Size(); ++i)
    {
        const StarRecord& sa = a.Stars()[i];
        const StarRecord& sb = b.Stars()[i];
        if (sa.Id != sb.Id || sa.SpectralType != sb.SpectralType || sa.Flags != sb.Flags ||
            sa.DistancePc.has_value() != sb.DistancePc.has_value() ||
            (sa.DistancePc.has_value() && !SameFloatBits(*sa.DistancePc, *sb.DistancePc)) ||
            !SameFloatBits(sa.Direction.X, sb.Direction.X) || !SameFloatBits(sa.Direction.Y, sb.Direction.Y) || !SameFloatBits(sa.Direction.Z, sb.Direction.Z) ||
            !SameFloatBits(sa.ApparentMagnitude, sb.ApparentMagnitude) ||
            !SameFloatBits(sa.Color.R, sb.Color.R) || !SameFloatBits(sa.Color.G, sb.Color.G) || !SameFloatBits(sa.Color.B, sb.Color.B) ||
            !SameFloatBits(sa.TemperatureK, sb.TemperatureK))
        {
            return false;
        }
    }
    return true;
}

void CheckRejectedForField(const Catalog& catalog, const std::string& expectedField, const std::string& label)
{
    const Catalog before = catalog;
    const ValidationReport report = CatalogValidator::Validate(catalog, "c04-validation-test");
    const std::string invalidLabel = label + ": report invalid";
    const std::string fieldLabel = label + ": expected field error " + expectedField;
    const std::string unchangedLabel = label + ": catalog not mutated";
    const std::string sourceLabel = label + ": report source and empty warnings";
    const std::string shapeLabel = label + ": stable InvalidField error shape";
    Check(!report.IsValid() && report.HasErrors(), invalidLabel.c_str());
    Check(HasErrorForField(report, expectedField), fieldLabel.c_str());
    Check(SameCatalogContents(catalog, before), unchangedLabel.c_str());
    Check(report.Source == "c04-validation-test" && report.WarningCount() == 0, sourceLabel.c_str());
    for (const Error& error : report.Errors)
    {
        Check(error.Code == ErrorCode::InvalidField && error.Field.has_value() && !error.Message.empty(), shapeLabel.c_str());
    }
}
}

int main()
{
    using namespace TheStars;

    const CatalogId defaultId{};
    const CatalogId idA{0x0123456789ABCDEFULL, 0xFEDCBA9876543210ULL};
    const CatalogId idB{0x0123456789ABCDEFULL, 0xFEDCBA9876543211ULL};
    Check(defaultId.High == 0 && defaultId.Low == 0, "CatalogId default {0,0}");
    Check(idA == CatalogId{0x0123456789ABCDEFULL, 0xFEDCBA9876543210ULL} && idA != idB, "CatalogId equality uses High and Low");

    const SourceRecordId defaultSource{};
    Check(defaultSource.Origin == CatalogOrigin::Hyg && defaultSource.Value == 0, "SourceRecordId default values");
    Check(SourceRecordId{CatalogOrigin::Hyg, 42} == SourceRecordId{CatalogOrigin::Hyg, 42}, "SourceRecordId equality same origin and value");
    Check(SourceRecordId{CatalogOrigin::Hyg, 42} != SourceRecordId{CatalogOrigin::Legacy, 42}, "SourceRecordId inequality across origins");
    Check(SourceRecordId{CatalogOrigin::Hyg, 42} != SourceRecordId{CatalogOrigin::Hyg, 43}, "SourceRecordId inequality across values");

    for (int hip = 1; hip <= 200000; hip += 7919)
    {
        const SourceRecordId mapped = SourceRecordId::FromLegacy(CatalogOrigin::Legacy, hip, 999);
        Check(mapped.Origin == CatalogOrigin::Legacy && mapped.Value == static_cast<std::uint64_t>(hip) && !mapped.IsSynthesizedZeroHip(), "Nonzero HIP exact Value mapping");
        Check(mapped.ToLegacyHipparcos() == hip, "Nonzero HIP legacy round-trip");
    }
    Check(SourceRecordId::FromLegacy(CatalogOrigin::Legacy, std::numeric_limits<std::int32_t>::max(), 0).Value == 2147483647ULL, "Max int32 HIP mapping");
    Check(SourceRecordId::FromLegacy(CatalogOrigin::Legacy, -1, 0).ToLegacyHipparcos() == -1, "Negative int32 bit pattern round-trip");

    const SourceRecordId zeroA = SourceRecordId::FromLegacy(CatalogOrigin::Hyg, 0, 0);
    const SourceRecordId zeroB = SourceRecordId::FromLegacy(CatalogOrigin::Hyg, 0, 1);
    const SourceRecordId zeroARepeat = SourceRecordId::FromLegacy(CatalogOrigin::Hyg, 0, 0);
    Check(zeroA.IsSynthesizedZeroHip() && zeroB.IsSynthesizedZeroHip(), "Zero HIP synthesized marker set");
    Check(zeroA != zeroB && zeroA.Value != zeroB.Value, "Zero HIP distinct ordinals produce distinct IDs");
    Check(zeroA == zeroARepeat, "Zero HIP mapping deterministic for same origin and ordinal");
    Check(zeroA.ToLegacyHipparcos() == 0 && zeroB.ToLegacyHipparcos() == 0, "Zero HIP synthesized IDs export back to legacy 0");
    Check(SourceRecordId::FromLegacy(CatalogOrigin::Hyg, 0, 7).Origin == CatalogOrigin::Hyg && SourceRecordId::FromLegacy(CatalogOrigin::Legacy, 0, 7).Origin == CatalogOrigin::Legacy, "Zero HIP FromLegacy preserves origin");
    Check(SourceRecordId{CatalogOrigin::Hyg, zeroA.Value} != SourceRecordId{CatalogOrigin::Legacy, zeroA.Value}, "Origin qualifies synthesized zero-HIP equality");

    const StarFlags customFlags = StarFlags::Hero | static_cast<StarFlags>(0x40000000u);
    Check(HasFlag(customFlags, StarFlags::Hero) && !HasFlag(StarFlags::Hero, StarFlags::None), "StarFlags HasFlag checks");
    Check(!HasFlag(customFlags, static_cast<StarFlags>(0x80000000u)) && static_cast<std::uint32_t>(customFlags) == 0x40000001u, "StarFlags preserves raw 32-bit values");
    StarFlags compoundFlags = StarFlags::None;
    compoundFlags |= StarFlags::Hero;
    Check(compoundFlags == StarFlags::Hero && (compoundFlags & StarFlags::Hero) == StarFlags::Hero, "StarFlags compound and bitwise operators");

    const StarRecord defaultStar{};
    Check(defaultStar.Id == SourceRecordId{} && !defaultStar.DistancePc.has_value(), "StarRecord default Id and DistancePc nullopt");
    Check(defaultStar.SpectralType == SpectralType::Unknown && defaultStar.Flags == StarFlags::None, "StarRecord default spectral and flags");
    Check(defaultStar.Direction == Vector3{0.0F, 0.0F, 0.0F} && defaultStar.ApparentMagnitude == 0.0F && defaultStar.Color == Color3{0.0F, 0.0F, 0.0F} && defaultStar.TemperatureK == 0.0F, "StarRecord default field values");
    Check(!defaultStar.IsHero(), "StarRecord default IsHero false");

    StarRecord star = MakeRecord(11767, -0.12F);
    Check(star.Id.Origin == CatalogOrigin::Hyg && star.Id.Value == 11767, "StarRecord Id field");
    Check(star.DistancePc.has_value() && *star.DistancePc == 8.6F && star.SpectralType == SpectralType::A, "StarRecord distance and spectral fields");
    Check(star.Flags == StarFlags::Hero && star.IsHero() && star.Direction == Vector3{0.0F, 0.0F, 1.0F}, "StarRecord flags and direction fields");
    Check(star.ApparentMagnitude == -0.12F && star.Color == Color3{0.9F, 0.95F, 1.0F} && star.TemperatureK == 9600.0F, "StarRecord magnitude, linear RGB, Kelvin fields");
    star.DistancePc = std::nullopt;
    Check(!star.DistancePc.has_value(), "StarRecord optional distance cleared");

    const CatalogMetadata defaultMetadata{};
    Check(defaultMetadata.DisplayName.empty() && defaultMetadata.Origin == CatalogOrigin::Procedural && !defaultMetadata.ReadOnly, "CatalogMetadata default name, Procedural origin, ReadOnly=false");
    Check(defaultMetadata.HeroCount == 0 && defaultMetadata.Rotation == EulerDegrees{0.0F, 0.0F, 0.0F}, "CatalogMetadata default HeroCount and Rotation");
    Check(defaultMetadata.CreatedUtc.empty() && defaultMetadata.SourceName.empty() && defaultMetadata.SourceVersion.empty() && defaultMetadata.DataLicense.empty(), "CatalogMetadata default string fields empty");
    Check(defaultMetadata.GenerationSeed == 0 && defaultMetadata.HasCustomName == false, "CatalogMetadata default GenerationSeed=0 and HasCustomName=false");
    Check(defaultMetadata.GenerationParams == std::array<float, 8>{}, "CatalogMetadata default GenerationParams all zeros");

    const CatalogMetadata metadata = MakeMetadata(CatalogOrigin::Hyg, "Real Sky");
    Check(metadata.DisplayName == "Real Sky" && metadata.Origin == CatalogOrigin::Hyg && metadata.ReadOnly && metadata.HeroCount == 1, "CatalogMetadata explicit fields");
    Check(metadata.Rotation == EulerDegrees{290.0F, 0.0F, 23.33F} && metadata.CreatedUtc == "2026-12-24T00:00:00Z", "CatalogMetadata rotation and CreatedUtc ISO-8601");
    Check(metadata.SourceName == "HYG" && metadata.SourceVersion == "v42" && metadata.DataLicense == "CC BY-SA 4.0", "CatalogMetadata source and license fields");
    Check(metadata.GenerationSeed == 42 && metadata.HasCustomName, "CatalogMetadata populated GenerationSeed and HasCustomName");
    constexpr std::size_t minMagIdx = 0;
    constexpr std::size_t maxMagIdx = 1;
    constexpr std::size_t magBiasIdx = 2;
    constexpr std::size_t clusteringIdx = 3;
    constexpr std::size_t popBiasIdx = 4;
    constexpr std::size_t mainSeqIdx = 5;
    constexpr std::size_t redGiantIdx = 6;
    constexpr std::size_t discFlatIdx = 7;
    Check(metadata.GenerationParams[minMagIdx] == -1.0F && metadata.GenerationParams[maxMagIdx] == 10.0F, "GenerationParams order 0=minMag 1=maxMag");
    Check(metadata.GenerationParams[magBiasIdx] == 0.25F && metadata.GenerationParams[clusteringIdx] == 0.6F, "GenerationParams order 2=magBias 3=clustering");
    Check(metadata.GenerationParams[popBiasIdx] == -0.1F && metadata.GenerationParams[mainSeqIdx] == 0.8F, "GenerationParams order 4=popBias 5=mainSeqStrength");
    Check(metadata.GenerationParams[redGiantIdx] == 0.05F && metadata.GenerationParams[discFlatIdx] == 0.85F, "GenerationParams order 6=redGiantFrequency 7=discFlatness");

    CatalogMetadata seedChanged = metadata;
    seedChanged.GenerationSeed = 43;
    CatalogMetadata paramsChanged = metadata;
    paramsChanged.GenerationParams[7] = 0.99F;
    CatalogMetadata customNameChanged = metadata;
    customNameChanged.HasCustomName = false;
    Check(seedChanged != metadata && paramsChanged != metadata && customNameChanged != metadata, "CatalogMetadata equality includes GenerationSeed, GenerationParams, HasCustomName");
    Check(seedChanged.GenerationSeed == 43 && metadata.GenerationSeed == 42, "CatalogMetadata value copy independent for GenerationSeed");

    const Catalog defaultCatalog;
    Check(defaultCatalog.Id() == CatalogId{0, 0} && defaultCatalog.IsEmpty() && defaultCatalog.Size() == 0, "Default Catalog empty with zero CatalogId");
    Check(defaultCatalog.Stars().empty() && !defaultCatalog.RecipeVersion().has_value(), "Default Catalog empty Stars and nullopt RecipeVersion");
    Check(defaultCatalog.Metadata() == defaultMetadata, "Default Catalog Metadata matches default CatalogMetadata");
    size_t iterated = 0;
    for (const StarRecord& s : defaultCatalog.Stars())
    {
        (void)s;
        ++iterated;
    }
    Check(iterated == 0, "Default Catalog range iteration yields zero records");

    std::vector<StarRecord> inputStars{MakeRecord(10, 1.0F), MakeRecord(20, 2.5F)};
    inputStars[1].Id = SourceRecordId::FromLegacy(CatalogOrigin::Hyg, 0, 1);
    const std::vector<StarRecord> expectedStars = inputStars;
    Catalog catalog{idA, metadata, inputStars, std::uint32_t{1}};
    inputStars.clear();
    inputStars.push_back(MakeRecord(999, 9.9F));
    Check(catalog.Size() == 2 && !catalog.IsEmpty() && catalog.Stars() == expectedStars, "Catalog owns deep copy independent of source vector");
    Check(catalog.Id() == idA && catalog.Metadata() == metadata && catalog.RecipeVersion() == std::optional<std::uint32_t>{1}, "Catalog constructor stores Id, Metadata, RecipeVersion");
    Check(*catalog.RecipeVersion() == 1 && catalog.Stars()[1].Id.Origin == CatalogOrigin::Hyg && catalog.Stars()[1].Id.IsSynthesizedZeroHip(), "Catalog RecipeVersion algorithm version and zero-HIP record");

    const CatalogId assignedId{77, 88};
    const Catalog published = catalog.WithId(assignedId);
    Check(published.Id() == assignedId && catalog.Id() == idA, "WithId returns new Catalog without mutating original");
    Check(published.Metadata() == catalog.Metadata() && published.Stars() == catalog.Stars() && published.RecipeVersion() == catalog.RecipeVersion(), "WithId preserves metadata, stars, recipe version");
    Check(catalog.Metadata().GenerationSeed == 42 && catalog.Metadata().GenerationParams == metadata.GenerationParams && catalog.Metadata().HasCustomName, "Catalog owns metadata GenerationSeed, GenerationParams, HasCustomName");
    Check(published.Metadata().GenerationSeed == 42 && published.Metadata().GenerationParams == metadata.GenerationParams && published.Metadata().HasCustomName, "WithId preserves legacy header metadata fields");
    Check(Catalog{idA, defaultMetadata, inputStars}.Metadata().GenerationSeed == 0 && !Catalog{idA, defaultMetadata, inputStars}.Metadata().HasCustomName, "Catalog metadata inequality for legacy header defaults");

    Catalog copyConstructed{catalog};
    Check(copyConstructed == catalog, "Catalog copy constructor equality");
    copyConstructed = published;
    Check(copyConstructed == published && copyConstructed != catalog, "Catalog copy assignment and inequality");
    const Catalog movedCatalog{std::move(copyConstructed)};
    Check(movedCatalog == published, "Catalog move constructor equality");

    auto resultOk = Result<Catalog>::Success(published);
    Check(resultOk.HasValue() && resultOk.Value() == published, "Result<Catalog> integration with immutable value");

    std::vector<StarRecord> movedInStars{MakeRecord(55, 3.0F)};
    Catalog movedSourceCatalog{idB, CatalogMetadata{}, std::move(movedInStars)};
    Check(movedSourceCatalog.Size() == 1 && movedSourceCatalog.Stars()[0].Id.Value == 55 && !movedSourceCatalog.RecipeVersion().has_value(), "Catalog move vector ownership and nullopt RecipeVersion");

    const ValidationReport defaultEmptyReport = CatalogValidator::Validate(defaultCatalog);
    Check(defaultEmptyReport.IsValid() && !defaultEmptyReport.HasErrors() && defaultEmptyReport.Source.empty(), "Validator accepts default empty catalog with unassigned CatalogId");
    Check(defaultEmptyReport.AcceptedCount == 0 && defaultEmptyReport.RejectedCount == 0, "Validator default empty catalog accepted/rejected counts");

    const Catalog unassignedNonEmpty = MakeValidationCatalog({MakeValidStar(1), MakeValidStar(2)}, CatalogOrigin::Procedural, CatalogId{0, 0});
    const ValidationReport unassignedReport = CatalogValidator::Validate(unassignedNonEmpty, "unassigned-catalog");
    Check(unassignedNonEmpty.Id() == CatalogId{0, 0} && unassignedReport.IsValid() && unassignedReport.Source == "unassigned-catalog", "Validator accepts non-empty catalog with unassigned CatalogId{0,0} and sets Source");
    Check(unassignedReport.AcceptedCount == 2 && unassignedReport.RejectedCount == 0, "Validator valid catalog star counts");

    for (CatalogOrigin origin : {CatalogOrigin::Hyg, CatalogOrigin::Legacy, CatalogOrigin::Procedural, CatalogOrigin::Synthetic})
    {
        const Catalog supportedOrigin = MakeValidationCatalog({MakeValidStar(10, origin)}, origin, CatalogId{1, 2});
        Check(CatalogValidator::Validate(supportedOrigin).IsValid(), "Validator accepts each supported CatalogOrigin for metadata and record IDs");
    }

    for (std::uint32_t rawSpectral : {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 255u})
    {
        StarRecord candidate = MakeValidStar(11);
        candidate.SpectralType = static_cast<SpectralType>(rawSpectral);
        candidate.Flags = StarFlags::Hero;
        Check(CatalogValidator::Validate(MakeValidationCatalog({candidate})).IsValid(), "Validator accepts all O..L, Unknown spectral values and Hero flag");
    }

    {
        std::vector<StarRecord> mixedStars{MakeValidStar(42, CatalogOrigin::Hyg), MakeValidStar(42, CatalogOrigin::Legacy)};
        mixedStars[0].DistancePc = std::nullopt;
        mixedStars[0].Flags = StarFlags::Hero;
        mixedStars[0].Direction = Vector3{0.0F, 0.0F, 1.00005F};
        mixedStars[0].Color = Color3{0.0F, 5.0F, 100.0F};
        mixedStars[1].Direction = Vector3{0.0F, 0.0F, 0.99995F};
        mixedStars[1].DistancePc = 0.001F;
        const Catalog mixedCatalog = MakeValidationCatalog(mixedStars, CatalogOrigin::Synthetic, CatalogId{7, 9});
        Check(CatalogValidator::Validate(mixedCatalog).IsValid(), "Validator accepts same Value across origins, mixed star origins, nullopt distance, tolerance edge, HDR color, negative magnitude");

        CatalogMetadata boundaryMetadata;
        boundaryMetadata.Rotation = EulerDegrees{0.0F, 360.0F, 360.0F};
        const Catalog boundaryRotation{CatalogId{}, boundaryMetadata, {MakeValidStar(12)}};
        Check(CatalogValidator::Validate(boundaryRotation).IsValid(), "Validator accepts inclusive 0 and 360 degree rotation boundaries");
    }

    CheckRejectedForField(MakeValidationCatalog({MakeValidStar(77), MakeValidStar(77)}), "stars[1].id", "Duplicate origin and value ID");
    {
        const ValidationReport dupReport = CatalogValidator::Validate(MakeValidationCatalog({MakeValidStar(77), MakeValidStar(77)}));
        Check(dupReport.AcceptedCount == 1 && dupReport.RejectedCount == 1, "Duplicate ID rejects one star and accepts the other");
    }

    for (std::uint32_t badOrigin : {4u, 99u, 0xFFFFFFFFu})
    {
        CatalogMetadata meta;
        meta.Origin = static_cast<CatalogOrigin>(badOrigin);
        CheckRejectedForField(Catalog{CatalogId{}, meta, {MakeValidStar(1)}}, "origin", "Unsupported metadata origin");

        StarRecord badStarOrigin = MakeValidStar(1);
        badStarOrigin.Id.Origin = static_cast<CatalogOrigin>(badOrigin);
        CheckRejectedForField(MakeValidationCatalog({badStarOrigin}), "stars[0].id.origin", "Unsupported star Id origin");
    }

    for (const Vector3& badDir : std::vector<Vector3>{
             Vector3{0.0F, 0.0F, 0.0F},
             Vector3{0.0F, 0.0F, 1.0002F},
             Vector3{0.0F, 0.0F, 0.9995F},
             Vector3{std::numeric_limits<float>::quiet_NaN(), 0.0F, 1.0F},
             Vector3{0.0F, std::numeric_limits<float>::infinity(), 0.0F},
             Vector3{0.0F, 0.0F, -std::numeric_limits<float>::infinity()}})
    {
        StarRecord candidate = MakeValidStar(1);
        candidate.Direction = badDir;
        CheckRejectedForField(MakeValidationCatalog({candidate}), "stars[0].direction", "Non-unit or non-finite direction");
    }

    for (std::uint32_t badSpectral : {8u, 9u, 128u, 254u, 256u, 0xFFFFFFFEu})
    {
        StarRecord candidate = MakeValidStar(1);
        candidate.SpectralType = static_cast<SpectralType>(badSpectral);
        CheckRejectedForField(MakeValidationCatalog({candidate}), "stars[0].spectralType", "Unknown spectral raw value");
    }

    for (std::uint32_t badFlags : {2u, 4u, 0x80000000u, 0x80000001u, 0xFFFFFFFFu})
    {
        StarRecord candidate = MakeValidStar(1);
        candidate.Flags = static_cast<StarFlags>(badFlags);
        CheckRejectedForField(MakeValidationCatalog({candidate}), "stars[0].flags", "Unknown star flag bits");
    }

    for (float badDistance : {0.0F, -1.0F, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()})
    {
        StarRecord candidate = MakeValidStar(1);
        candidate.DistancePc = badDistance;
        CheckRejectedForField(MakeValidationCatalog({candidate}), "stars[0].distancePc", "Invalid present distance");
    }

    for (float badTemp : {0.0F, -100.0F, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()})
    {
        StarRecord candidate = MakeValidStar(1);
        candidate.TemperatureK = badTemp;
        CheckRejectedForField(MakeValidationCatalog({candidate}), "stars[0].temperatureK", "Invalid temperature");
    }

    for (float badMagnitude : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity()})
    {
        StarRecord candidate = MakeValidStar(1);
        candidate.ApparentMagnitude = badMagnitude;
        CheckRejectedForField(MakeValidationCatalog({candidate}), "stars[0].apparentMagnitude", "Non-finite apparent magnitude");
    }

    for (const Color3& badColor : std::vector<Color3>{
             Color3{-0.001F, 0.5F, 0.5F},
             Color3{0.5F, -0.001F, 0.5F},
             Color3{0.5F, 0.5F, -0.001F},
             Color3{std::numeric_limits<float>::quiet_NaN(), 0.5F, 0.5F},
             Color3{0.5F, std::numeric_limits<float>::infinity(), 0.5F}})
    {
        StarRecord candidate = MakeValidStar(1);
        candidate.Color = badColor;
        CheckRejectedForField(MakeValidationCatalog({candidate}), "stars[0].color", "Negative or non-finite color");
    }

    {
        CatalogMetadata meta;
        meta.Rotation.X = -0.001F;
        CheckRejectedForField(Catalog{CatalogId{}, meta, {MakeValidStar(1)}}, "rotationX", "Negative rotationX");
        meta = CatalogMetadata{};
        meta.Rotation.Y = 360.001F;
        CheckRejectedForField(Catalog{CatalogId{}, meta, {MakeValidStar(1)}}, "rotationY", "Above-360 rotationY");
        meta = CatalogMetadata{};
        meta.Rotation.Z = std::numeric_limits<float>::quiet_NaN();
        CheckRejectedForField(Catalog{CatalogId{}, meta, {MakeValidStar(1)}}, "rotationZ", "NaN rotationZ");
        meta = CatalogMetadata{};
        meta.Rotation.X = std::numeric_limits<float>::infinity();
        CheckRejectedForField(Catalog{CatalogId{}, meta, {MakeValidStar(1)}}, "rotationX", "Infinite rotationX");
    }

    {
        CatalogMetadata meta;
        meta.HeroCount = 1;
        const Catalog tooFewHeroes{CatalogId{}, meta, {MakeValidStar(1)}};
        CheckRejectedForField(tooFewHeroes, "heroCount", "HeroCount greater than hero records");
        Check(CatalogValidator::Validate(tooFewHeroes).AcceptedCount == 1 && CatalogValidator::Validate(tooFewHeroes).RejectedCount == 0, "Metadata-only heroCount error does not reject stars");

        StarRecord heroStar = MakeValidStar(1);
        heroStar.Flags = StarFlags::Hero;
        meta.HeroCount = 0;
        CheckRejectedForField(Catalog{CatalogId{}, meta, {heroStar}}, "heroCount", "HeroCount less than hero records");

        meta.HeroCount = 100;
        CheckRejectedForField(Catalog{CatalogId{}, meta, {MakeValidStar(1)}}, "heroCount", "HeroCount exceeding catalog size");
    }

    {
        const StarRecord defaultStarInCatalog{};
        CheckRejectedForField(MakeValidationCatalog({defaultStarInCatalog}), "stars[0].direction", "Default StarRecord zero direction rejected");
        CheckRejectedForField(MakeValidationCatalog({defaultStarInCatalog}), "stars[0].temperatureK", "Default StarRecord zero temperature rejected");
    }

    {
        StarRecord multiBad = MakeValidStar(20);
        multiBad.Direction = Vector3{0.0F, 0.0F, 0.5F};
        multiBad.TemperatureK = -5.0F;
        multiBad.Color = Color3{-1.0F, 0.0F, 0.0F};
        multiBad.SpectralType = static_cast<SpectralType>(99);
        StarRecord secondBad = MakeValidStar(21);
        secondBad.DistancePc = -2.0F;
        CatalogMetadata meta;
        meta.Rotation.Y = -1.0F;
        const Catalog multiErrorCatalog{CatalogId{}, meta, {MakeValidStar(19), multiBad, secondBad}};
        const Catalog snapshot = multiErrorCatalog;
        const ValidationReport report = CatalogValidator::Validate(multiErrorCatalog);
        Check(!report.IsValid() && report.AcceptedCount == 1 && report.RejectedCount == 2, "Multi-error stars counted once per rejected star");
        Check(HasErrorForField(report, "stars[1].direction") && HasErrorForField(report, "stars[1].temperatureK") && HasErrorForField(report, "stars[1].color") && HasErrorForField(report, "stars[1].spectralType") && HasErrorForField(report, "stars[2].distancePc") && HasErrorForField(report, "rotationY"), "All invariant violations reported without short-circuiting");
        Check(multiErrorCatalog == snapshot, "Validation leaves multi-error catalog byte-value equal");
    }

    if (Failures != 0)
    {
        std::cerr << Failures << " CatalogTests checks failed\n";
        return 1;
    }

    std::cout << "CatalogTests: all checks passed\n";
    return 0;
}
