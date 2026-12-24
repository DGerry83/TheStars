#include "StrcReader.h"

#include "StrcConstants.h"

#include <utility>

namespace TheStars
{
Result<Catalog> StrcReader::Decode(
    std::span<const std::byte> data,
    std::optional<std::filesystem::path> path)
{
    using namespace Strc;

    auto fail = [&](ErrorCode code, const char* field, const char* message)
    {
        return Result<Catalog>::Failure(Error{code, message, path, field});
    };

    if (data.size() < HeaderSize)
    {
        return fail(ErrorCode::MalformedCatalog, "file_size", "File shorter than 256-byte STRC header");
    }

    const std::uint32_t magic = detail::ReadU32(data, MagicOffset);
    const std::uint16_t version = detail::ReadU16(data, VersionOffset);
    const std::uint16_t headerFlags = detail::ReadU16(data, HeaderFlagsOffset);
    const std::int32_t starCount = detail::ReadI32(data, StarCountOffset);
    const std::int32_t heroCount = detail::ReadI32(data, HeroCountOffset);
    const std::int32_t seed = detail::ReadI32(data, GenerationSeedOffset);

    if (magic != Magic)
    {
        return fail(ErrorCode::MalformedCatalog, "magic", "STRC magic does not match 0x53545243");
    }
    if (version < MinVersion || version > MaxVersion)
    {
        return fail(ErrorCode::UnsupportedVersion, "version", "STRC version must be 4, 5, or 6");
    }
    if ((headerFlags & ~HeaderFlagsMaskForVersion(version)) != 0u)
    {
        return fail(ErrorCode::MalformedCatalog, "header.flags", "Header flags exceed version mask");
    }
    if (starCount < 0)
    {
        return fail(ErrorCode::MalformedCatalog, "star_count", "Star count is negative");
    }
    if (heroCount < 0)
    {
        return fail(ErrorCode::MalformedCatalog, "hero_count", "Hero count is negative");
    }

    const std::uint64_t expectedSize64 =
        static_cast<std::uint64_t>(HeaderSize) + static_cast<std::uint64_t>(starCount) * RecordSize;
    const std::size_t expectedSize = static_cast<std::size_t>(expectedSize64);
    if (data.size() < expectedSize)
    {
        return fail(ErrorCode::MalformedCatalog, "file_size", "File size is smaller than header star count requires");
    }
    if (data.size() > expectedSize)
    {
        return fail(ErrorCode::MalformedCatalog, "file_size", "File has trailing bytes beyond header star count");
    }

    std::array<float, GenParamsCount> genParams{};
    for (std::size_t i = 0; i < GenParamsCount; ++i)
    {
        genParams[i] = detail::ReadF32(data, GenParamsOffset + i * 4);
    }
    Error error;
    if (!detail::ValidateGenParams(genParams, ErrorCode::MalformedCatalog, path, error))
    {
        return Result<Catalog>::Failure(std::move(error));
    }

    EulerDegrees rotation{};
    std::size_t nameOffset = V4DisplayNameOffset;
    if (version >= 5)
    {
        rotation = EulerDegrees{
            detail::ReadF32(data, RotationOffset),
            detail::ReadF32(data, RotationOffset + 4),
            detail::ReadF32(data, RotationOffset + 8)};
        if (!detail::ValidateRotation(rotation, ErrorCode::MalformedCatalog, path, error))
        {
            return Result<Catalog>::Failure(std::move(error));
        }
        nameOffset = V56DisplayNameOffset;
    }

    std::string displayName;
    std::string createdUtc;
    if (!detail::DecodeStringField(data, nameOffset, DisplayNameFieldSize, "header.display_name", path, displayName, error))
    {
        return Result<Catalog>::Failure(std::move(error));
    }
    if (!detail::DecodeStringField(data, nameOffset + DisplayNameFieldSize, DateFieldSize, "header.date", path, createdUtc, error))
    {
        return Result<Catalog>::Failure(std::move(error));
    }

    const CatalogOrigin origin =
        (headerFlags & HeaderFlagIsProcedural) != 0 ? CatalogOrigin::Procedural : CatalogOrigin::Hyg;

    std::vector<StarRecord> stars;
    stars.reserve(static_cast<std::size_t>(starCount));
    std::uint32_t actualHeroCount = 0;
    for (std::size_t i = 0; i < static_cast<std::size_t>(starCount); ++i)
    {
        const std::size_t offset = HeaderSize + i * RecordSize;
        const std::int32_t hip = detail::ReadI32(data, offset + RecordHipOffset);
        const float distance = detail::ReadF32(data, offset + RecordDistanceOffset);
        const std::int32_t spectral = detail::ReadI32(data, offset + RecordSpectralOffset);
        const std::uint32_t flags = detail::ReadU32(data, offset + RecordFlagsOffset);

        StarRecord star;
        star.Id = SourceRecordId::FromLegacy(origin, hip, i);
        star.DistancePc = (distance == 0.0F) ? std::nullopt : std::optional<float>(distance);
        star.SpectralType = static_cast<SpectralType>(spectral);
        star.Flags = static_cast<StarFlags>(flags);
        star.Direction = Vector3{
            detail::ReadF32(data, offset + RecordDirXOffset),
            detail::ReadF32(data, offset + RecordDirYOffset),
            detail::ReadF32(data, offset + RecordDirZOffset)};
        star.ApparentMagnitude = detail::ReadF32(data, offset + RecordMagnitudeOffset);
        star.Color = Color3{
            detail::ReadF32(data, offset + RecordColorROffset),
            detail::ReadF32(data, offset + RecordColorGOffset),
            detail::ReadF32(data, offset + RecordColorBOffset)};
        star.TemperatureK = detail::ReadF32(data, offset + RecordTemperatureOffset);

        const std::string prefix = "stars[" + std::to_string(i) + "]";
        if (!detail::ValidateStarValues(star, prefix, ErrorCode::MalformedCatalog, path, error))
        {
            return Result<Catalog>::Failure(std::move(error));
        }
        if (star.IsHero())
        {
            ++actualHeroCount;
        }
        stars.push_back(star);
    }

    if (static_cast<std::uint32_t>(heroCount) != actualHeroCount)
    {
        return fail(ErrorCode::MalformedCatalog, "hero_count", "Header hero count does not match hero-flagged records");
    }

    CatalogMetadata metadata;
    metadata.DisplayName = std::move(displayName);
    metadata.Origin = origin;
    metadata.ReadOnly = (headerFlags & HeaderFlagReadOnly) != 0;
    metadata.HeroCount = static_cast<std::uint32_t>(heroCount);
    metadata.Rotation = rotation;
    metadata.CreatedUtc = std::move(createdUtc);
    metadata.GenerationSeed = seed;
    metadata.GenerationParams = genParams;
    metadata.HasCustomName = (headerFlags & HeaderFlagHasCustomName) != 0;

    return Result<Catalog>::Success(
        Catalog(CatalogId{}, std::move(metadata), std::move(stars), std::nullopt));
}
} // namespace TheStars
