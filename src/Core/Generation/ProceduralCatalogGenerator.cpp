#include "TheStars/Core/ProceduralCatalogGenerator.h"

#include "TheStars/Core/CatalogValidator.h"
#include "TheStars/Core/GenerationSettingsValidator.h"

#include "GalacticDensityField.h"
#include "IntegerHash.h"
#include "PcgStream.h"
#include "SphereSampler.h"
#include "StellarPopulationModel.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace TheStars
{
namespace
{
constexpr float kRegularMinMagnitudeOffset = 1.17F;
constexpr std::uint32_t kClusteringHashSeed = 0U;
constexpr std::uint64_t kAttemptMultiplier = 100ULL;

Error MakeError(ErrorCode code, std::string message, std::string field)
{
    Error error{code, std::move(message)};
    error.Field = std::move(field);
    return error;
}

StarRecord MakeRecord(
    const Vector3& direction,
    const StellarPopulationProperties& props,
    StarFlags flags,
    std::uint64_t recordId) noexcept
{
    StarRecord record{};
    record.Id = SourceRecordId{CatalogOrigin::Procedural, recordId};
    record.DistancePc = props.DistancePc;
    record.SpectralType = props.SpectralClass;
    record.Flags = flags;
    record.Direction = direction;
    record.ApparentMagnitude = props.ApparentMagnitude;
    record.Color = props.Color;
    record.TemperatureK = props.TemperatureK;
    return record;
}

bool IsCancellationRequested(const std::atomic<bool>* cancelFlag) noexcept
{
    return cancelFlag != nullptr && cancelFlag->load(std::memory_order_relaxed);
}

Result<Catalog> MakeCancelledResult()
{
    return Result<Catalog>::Failure(Error{
        ErrorCode::Cancelled,
        "Generation cancelled.",
        std::nullopt,
        std::string("generation")});
}

bool MagnitudeThenIdLess(const StarRecord& a, const StarRecord& b) noexcept
{
    if (a.ApparentMagnitude != b.ApparentMagnitude)
    {
        return a.ApparentMagnitude < b.ApparentMagnitude;
    }
    return a.Id.Value < b.Id.Value;
}
}

Result<Catalog> ProceduralCatalogGenerator::Generate(
    const GenerationRecipe& recipe,
    const std::atomic<bool>* cancelFlag)
{
    const ValidationReport settingsValidation = GenerationSettingsValidator::Validate(recipe);
    if (settingsValidation.HasErrors())
    {
        const Error& first = settingsValidation.Errors.front();
        return Result<Catalog>::Failure(Error{
            ErrorCode::InvalidSettings,
            first.Message,
            std::nullopt,
            first.Field});
    }

    const GenerationSettings& settings = recipe.Settings;
    const std::uint32_t propertySeed = static_cast<std::uint32_t>(settings.Seed);

    const float regularMinMag = settings.MinMagnitude + kRegularMinMagnitudeOffset;
    const float regularSpan = settings.MaxMagnitude - regularMinMag;
    if (!std::isfinite(regularMinMag) || !std::isfinite(regularSpan) || !(regularSpan > 0.0F))
    {
        return Result<Catalog>::Failure(MakeError(
            ErrorCode::GenerationFailed,
            "MaxMagnitude span is not positive in float32.",
            "maxMagnitude"));
    }

    if (IsCancellationRequested(cancelFlag))
    {
        return MakeCancelledResult();
    }

    const int targetHeroes = settings.HeroCount;
    std::vector<StarRecord> heroes;
    std::vector<StarRecord> regulars;
    heroes.reserve(static_cast<std::size_t>(targetHeroes));
    regulars.reserve(static_cast<std::size_t>(settings.Count) - static_cast<std::size_t>(targetHeroes));

    PcgStream stream(propertySeed);
    std::uint32_t drawIndex = 0U;
    std::uint64_t nextRecordId = 1ULL;

    std::uint64_t heroAttempts = 0ULL;
    const std::uint64_t maxHeroAttempts = static_cast<std::uint64_t>(targetHeroes) * kAttemptMultiplier;
    while (heroes.size() < static_cast<std::size_t>(targetHeroes) && heroAttempts < maxHeroAttempts)
    {
        ++heroAttempts;
        if ((heroAttempts & 63ULL) == 1ULL && IsCancellationRequested(cancelFlag))
        {
            return MakeCancelledResult();
        }
        const std::uint32_t candidateIndex = drawIndex++;

        const Vector3 direction = SphereSampler::Sample(stream);
        const float density = GalacticDensityField::Evaluate(direction, settings);
        if (stream.NextFloat() > density)
        {
            continue;
        }

        const StellarRandomDraws draws = StellarPopulationModel::DeriveRandomDraws(candidateIndex, propertySeed);
        const Result<StellarPopulationProperties> props = StellarPopulationModel::AssignHero(
            settings, draws, candidateIndex, propertySeed);
        if (props.HasError())
        {
            return Result<Catalog>::Failure(MakeError(
                ErrorCode::GenerationFailed,
                props.Error().Message,
                props.Error().Field.value_or("hero")));
        }

        heroes.push_back(MakeRecord(direction, props.Value(), StarFlags::Hero, nextRecordId++));
    }

    const std::size_t regularTarget = static_cast<std::size_t>(settings.Count) - heroes.size();
    std::uint64_t regularAttempts = 0ULL;
    const std::uint64_t maxRegularAttempts = static_cast<std::uint64_t>(settings.Count) * kAttemptMultiplier;
    while (regulars.size() < regularTarget && regularAttempts < maxRegularAttempts)
    {
        ++regularAttempts;
        if ((regularAttempts & 63ULL) == 1ULL && IsCancellationRequested(cancelFlag))
        {
            return MakeCancelledResult();
        }
        const std::uint32_t candidateIndex = drawIndex++;

        const Vector3 direction = SphereSampler::Sample(stream);
        const float density = GalacticDensityField::Evaluate(direction, settings);
        if (stream.NextFloat() > density)
        {
            continue;
        }

        const float clusterPosX = direction.X * 100.0F;
        const float clusterPosY = direction.Y * 100.0F;
        const float clusterPosZ = direction.Z * 100.0F;
        const std::int32_t mx = static_cast<std::int32_t>(std::floor(clusterPosX * 0.1F));
        const std::int32_t my = static_cast<std::int32_t>(std::floor(clusterPosY * 0.1F));
        const std::int32_t mz = static_cast<std::int32_t>(std::floor(clusterPosZ * 0.1F));
        const float clusterNoise = HashToUnitFloat(Hash3D(mx, my, mz, kClusteringHashSeed));
        const Vector3 fbmPos{
            static_cast<float>(mx) * 0.5F,
            static_cast<float>(my) * 0.5F,
            static_cast<float>(mz) * 0.5F};
        const float fbmRaw = GalacticDensityField::Fbm(fbmPos, 3, 2.0F, 0.5F, kClusteringHashSeed);
        const float fbmDetail = fbmRaw * settings.Clustering;
        const float clusterProb = 0.2F + (clusterNoise + fbmDetail * 0.3F) * settings.Clustering * 0.6F;
        if (stream.NextFloat() > clusterProb)
        {
            continue;
        }

        const StellarRandomDraws draws = StellarPopulationModel::DeriveRandomDraws(candidateIndex, propertySeed);
        const Result<StellarPopulationProperties> props = StellarPopulationModel::AssignRegular(
            settings, draws, candidateIndex, propertySeed);
        if (props.HasError())
        {
            return Result<Catalog>::Failure(MakeError(
                ErrorCode::GenerationFailed,
                props.Error().Message,
                props.Error().Field.value_or("regular")));
        }

        if (draws.Hx > props.Value().ExistenceProbability)
        {
            continue;
        }

        regulars.push_back(MakeRecord(direction, props.Value(), StarFlags::None, nextRecordId++));
    }

    if (IsCancellationRequested(cancelFlag))
    {
        return MakeCancelledResult();
    }

    std::sort(heroes.begin(), heroes.end(), MagnitudeThenIdLess);
    std::sort(regulars.begin(), regulars.end(), MagnitudeThenIdLess);

    const std::size_t heroCountActual = heroes.size();
    if (heroCountActual + regulars.size() == 0U)
    {
        return Result<Catalog>::Failure(MakeError(
            ErrorCode::GenerationFailed,
            "Procedural generation produced zero stars.",
            "count"));
    }

    std::vector<StarRecord> stars;
    stars.reserve(heroCountActual + regulars.size());
    for (StarRecord& star : heroes)
    {
        stars.push_back(std::move(star));
    }
    for (StarRecord& star : regulars)
    {
        stars.push_back(std::move(star));
    }

    CatalogMetadata metadata{};
    metadata.DisplayName = "Procedural Sky";
    metadata.Origin = CatalogOrigin::Procedural;
    metadata.ReadOnly = false;
    metadata.HeroCount = static_cast<std::uint32_t>(heroCountActual);
    metadata.Rotation = EulerDegrees{0.0F, 0.0F, 0.0F};
    metadata.CreatedUtc.clear();
    metadata.SourceName = "TheStars";
    metadata.SourceVersion = "1";
    metadata.DataLicense.clear();
    metadata.GenerationSeed = settings.Seed;
    metadata.GenerationParams = {
        settings.MinMagnitude,
        settings.MaxMagnitude,
        settings.MagnitudeBias,
        settings.Clustering,
        settings.PopulationBias,
        settings.MainSequenceStrength,
        settings.RedGiantFrequency,
        settings.DiscFlatness};
    metadata.HasCustomName = true;

    Catalog catalog(
        CatalogId{},
        std::move(metadata),
        std::move(stars),
        static_cast<std::uint32_t>(recipe.AlgorithmVersion));

    if (IsCancellationRequested(cancelFlag))
    {
        return MakeCancelledResult();
    }

    const ValidationReport catalogValidation = CatalogValidator::Validate(catalog, "generation");
    if (catalogValidation.HasErrors())
    {
        const Error& first = catalogValidation.Errors.front();
        return Result<Catalog>::Failure(Error{
            ErrorCode::GenerationFailed,
            first.Message,
            std::nullopt,
            first.Field.value_or("catalog")});
    }

    if (IsCancellationRequested(cancelFlag))
    {
        return MakeCancelledResult();
    }

    return Result<Catalog>::Success(std::move(catalog));
}
}
