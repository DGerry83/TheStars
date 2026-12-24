#include "TheStars/Core/CatalogValidator.h"

#include "TheStars/Core/Error.h"
#include "TheStars/Core/StarRecord.h"

#include <cmath>
#include <cstdint>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace
{
constexpr double DirectionUnitTolerance = 1e-4;
constexpr std::uint32_t KnownFlagBits = static_cast<std::uint32_t>(TheStars::StarFlags::Hero);

bool IsSupportedOrigin(TheStars::CatalogOrigin origin) noexcept
{
    switch (origin)
    {
        case TheStars::CatalogOrigin::Hyg:
        case TheStars::CatalogOrigin::Legacy:
        case TheStars::CatalogOrigin::Procedural:
        case TheStars::CatalogOrigin::Synthetic:
            return true;
        default:
            return false;
    }
}

bool IsKnownSpectralType(TheStars::SpectralType spectralType) noexcept
{
    const std::uint32_t raw = static_cast<std::uint32_t>(spectralType);
    return (raw >= static_cast<std::uint32_t>(TheStars::SpectralType::O) &&
            raw <= static_cast<std::uint32_t>(TheStars::SpectralType::L)) ||
           raw == static_cast<std::uint32_t>(TheStars::SpectralType::Unknown);
}

bool IsValidRotationComponent(float value) noexcept
{
    return std::isfinite(value) && value >= 0.0F && value <= 360.0F;
}
}

namespace TheStars
{
ValidationReport CatalogValidator::Validate(const Catalog& catalog, std::string source)
{
    ValidationReport report;
    report.Source = std::move(source);

    const CatalogMetadata& metadata = catalog.Metadata();
    const std::vector<StarRecord>& stars = catalog.Stars();
    std::vector<bool> starRejected(stars.size(), false);

    auto addMetadataError = [&report](std::string field, std::string message)
    {
        report.AddError(Error{ErrorCode::InvalidField, std::move(message), std::nullopt, std::move(field)});
    };

    auto addStarError = [&report, &starRejected](std::size_t index, const char* member, std::string message)
    {
        starRejected[index] = true;
        std::string field = "stars[" + std::to_string(index) + "]." + member;
        report.AddError(Error{ErrorCode::InvalidField, std::move(message), std::nullopt, std::move(field)});
    };

    if (!IsSupportedOrigin(metadata.Origin))
    {
        addMetadataError("origin", "Metadata origin is not a supported CatalogOrigin value");
    }

    if (!IsValidRotationComponent(metadata.Rotation.X))
    {
        addMetadataError("rotationX", "Rotation X must be finite and within [0, 360] degrees");
    }
    if (!IsValidRotationComponent(metadata.Rotation.Y))
    {
        addMetadataError("rotationY", "Rotation Y must be finite and within [0, 360] degrees");
    }
    if (!IsValidRotationComponent(metadata.Rotation.Z))
    {
        addMetadataError("rotationZ", "Rotation Z must be finite and within [0, 360] degrees");
    }

    std::size_t heroCount = 0;
    for (const StarRecord& star : stars)
    {
        if (star.IsHero())
        {
            ++heroCount;
        }
    }
    if (static_cast<std::uint64_t>(metadata.HeroCount) != static_cast<std::uint64_t>(heroCount))
    {
        addMetadataError("heroCount", "Metadata hero count does not match the number of hero-flagged star records");
    }

    std::set<std::pair<std::uint32_t, std::uint64_t>> seenIds;
    for (std::size_t i = 0; i < stars.size(); ++i)
    {
        const StarRecord& star = stars[i];

        if (!IsSupportedOrigin(star.Id.Origin))
        {
            addStarError(i, "id.origin", "Star source ID origin is not a supported CatalogOrigin value");
        }

        const auto key = std::make_pair(static_cast<std::uint32_t>(star.Id.Origin), star.Id.Value);
        if (!seenIds.insert(key).second)
        {
            addStarError(i, "id", "Duplicate origin-qualified source record ID");
        }

        if (!star.Direction.IsFinite())
        {
            addStarError(i, "direction", "Star direction components must be finite");
        }
        else
        {
            const double x = star.Direction.X;
            const double y = star.Direction.Y;
            const double z = star.Direction.Z;
            const double length = std::sqrt(x * x + y * y + z * z);
            if (std::abs(length - 1.0) > DirectionUnitTolerance)
            {
                addStarError(i, "direction", "Star direction must be unit length within tolerance 1e-4");
            }
        }

        if (!IsKnownSpectralType(star.SpectralType))
        {
            addStarError(i, "spectralType", "Star spectral type is not a known spectral value");
        }

        const std::uint32_t rawFlags = static_cast<std::uint32_t>(star.Flags);
        if ((rawFlags & ~KnownFlagBits) != 0)
        {
            addStarError(i, "flags", "Star flags contain unknown flag bits");
        }

        if (star.DistancePc.has_value())
        {
            const float distance = *star.DistancePc;
            if (!std::isfinite(distance) || distance <= 0.0F)
            {
                addStarError(i, "distancePc", "Present distance must be finite and positive parsecs");
            }
        }

        if (!std::isfinite(star.ApparentMagnitude))
        {
            addStarError(i, "apparentMagnitude", "Apparent magnitude must be finite");
        }

        if (!star.Color.IsFinite() || star.Color.R < 0.0F || star.Color.G < 0.0F || star.Color.B < 0.0F)
        {
            addStarError(i, "color", "Linear RGB color components must be finite and non-negative");
        }

        if (!std::isfinite(star.TemperatureK) || star.TemperatureK <= 0.0F)
        {
            addStarError(i, "temperatureK", "Temperature must be finite and positive Kelvin");
        }
    }

    std::size_t rejectedCount = 0;
    for (bool rejected : starRejected)
    {
        if (rejected)
        {
            ++rejectedCount;
        }
    }
    report.RejectedCount = rejectedCount;
    report.AcceptedCount = stars.size() - rejectedCount;
    return report;
}
}
