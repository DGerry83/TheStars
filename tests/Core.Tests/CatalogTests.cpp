#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/CatalogMetadata.h"
#include "TheStars/Core/Color.h"
#include "TheStars/Core/MathTypes.h"
#include "TheStars/Core/Result.h"
#include "TheStars/Core/StarRecord.h"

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

    const CatalogMetadata metadata = MakeMetadata(CatalogOrigin::Hyg, "Real Sky");
    Check(metadata.DisplayName == "Real Sky" && metadata.Origin == CatalogOrigin::Hyg && metadata.ReadOnly && metadata.HeroCount == 1, "CatalogMetadata explicit fields");
    Check(metadata.Rotation == EulerDegrees{290.0F, 0.0F, 23.33F} && metadata.CreatedUtc == "2026-12-24T00:00:00Z", "CatalogMetadata rotation and CreatedUtc ISO-8601");
    Check(metadata.SourceName == "HYG" && metadata.SourceVersion == "v42" && metadata.DataLicense == "CC BY-SA 4.0", "CatalogMetadata source and license fields");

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

    if (Failures != 0)
    {
        std::cerr << Failures << " CatalogTests checks failed\n";
        return 1;
    }

    std::cout << "CatalogTests: all checks passed\n";
    return 0;
}
