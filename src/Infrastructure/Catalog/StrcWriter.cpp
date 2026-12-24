#include "StrcWriter.h"

#include "StrcConstants.h"

#include <limits>
#include <utility>

namespace TheStars
{
Result<std::vector<std::byte>> StrcWriter::Encode(const Catalog& catalog)
{
    using namespace Strc;

    auto fail = [](const char* field, const char* message)
    {
        return Result<std::vector<std::byte>>::Failure(
            Error{ErrorCode::InvalidField, message, std::nullopt, field});
    };

    const auto& stars = catalog.Stars();
    if (stars.size() > static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()))
    {
        return fail("star_count", "Star count exceeds int32 capacity");
    }

    std::uint32_t heroCount = 0;
    for (const StarRecord& star : stars)
    {
        if (star.IsHero())
        {
            ++heroCount;
        }
    }

    const CatalogMetadata& metadata = catalog.Metadata();
    const std::int64_t seed64 = static_cast<std::int64_t>(metadata.GenerationSeed);
    if (seed64 < std::numeric_limits<std::int32_t>::min() ||
        seed64 > std::numeric_limits<std::int32_t>::max())
    {
        return fail("header.generation_seed", "Generation seed must fit int32");
    }

    Error error;
    if (!detail::ValidateGenParams(metadata.GenerationParams, ErrorCode::InvalidField, std::nullopt, error))
    {
        return Result<std::vector<std::byte>>::Failure(std::move(error));
    }
    if (!detail::ValidateRotation(metadata.Rotation, ErrorCode::InvalidField, std::nullopt, error))
    {
        return Result<std::vector<std::byte>>::Failure(std::move(error));
    }

    auto checkString = [](const std::string& value, std::size_t maxBytes, const char* field, Error& outError)
    {
        if (value.find('\0') != std::string::npos)
        {
            outError = Error{ErrorCode::InvalidField, "String contains an embedded NUL", std::nullopt, field};
            return false;
        }
        if (!detail::IsValidUtf8(value))
        {
            outError = Error{ErrorCode::InvalidField, "String is not valid UTF-8", std::nullopt, field};
            return false;
        }
        if (value.size() > maxBytes)
        {
            outError = Error{ErrorCode::InvalidField, "UTF-8 byte length exceeds field maximum", std::nullopt, field};
            return false;
        }
        return true;
    };

    if (!checkString(metadata.DisplayName, DisplayNameMaxBytes, "header.display_name", error) ||
        !checkString(metadata.CreatedUtc, DateMaxBytes, "header.date", error))
    {
        return Result<std::vector<std::byte>>::Failure(std::move(error));
    }

    for (std::size_t i = 0; i < stars.size(); ++i)
    {
        const std::string prefix = "stars[" + std::to_string(i) + "]";
        if (!detail::ValidateStarValues(stars[i], prefix, ErrorCode::InvalidField, std::nullopt, error))
        {
            return Result<std::vector<std::byte>>::Failure(std::move(error));
        }
    }

    std::uint16_t headerFlags = 0;
    if (metadata.ReadOnly)
    {
        headerFlags |= HeaderFlagReadOnly;
    }
    if (metadata.HasCustomName)
    {
        headerFlags |= HeaderFlagHasCustomName;
    }
    if (metadata.Origin == CatalogOrigin::Procedural)
    {
        headerFlags |= HeaderFlagIsProcedural;
    }

    const std::size_t totalSize = HeaderSize + stars.size() * RecordSize;
    std::vector<std::byte> out(totalSize, std::byte{0});

    detail::WriteU32(out, MagicOffset, Magic);
    detail::WriteU16(out, VersionOffset, ExportVersion);
    detail::WriteU16(out, HeaderFlagsOffset, headerFlags);
    detail::WriteI32(out, StarCountOffset, static_cast<std::int32_t>(stars.size()));
    detail::WriteI32(out, HeroCountOffset, static_cast<std::int32_t>(heroCount));
    detail::WriteI32(out, GenerationSeedOffset, static_cast<std::int32_t>(metadata.GenerationSeed));

    for (std::size_t i = 0; i < GenParamsCount; ++i)
    {
        detail::WriteF32(out, GenParamsOffset + i * 4, metadata.GenerationParams[i]);
    }

    detail::WriteF32(out, RotationOffset, metadata.Rotation.X);
    detail::WriteF32(out, RotationOffset + 4, metadata.Rotation.Y);
    detail::WriteF32(out, RotationOffset + 8, metadata.Rotation.Z);

    for (std::size_t i = 0; i < metadata.DisplayName.size(); ++i)
    {
        out[V56DisplayNameOffset + i] = static_cast<std::byte>(static_cast<unsigned char>(metadata.DisplayName[i]));
    }
    for (std::size_t i = 0; i < metadata.CreatedUtc.size(); ++i)
    {
        out[V56DateOffset + i] = static_cast<std::byte>(static_cast<unsigned char>(metadata.CreatedUtc[i]));
    }

    for (std::size_t i = 0; i < stars.size(); ++i)
    {
        const StarRecord& star = stars[i];
        const std::size_t offset = HeaderSize + i * RecordSize;
        detail::WriteI32(out, offset + RecordHipOffset, star.Id.ToLegacyHipparcos());
        detail::WriteF32(out, offset + RecordDistanceOffset, star.DistancePc.value_or(0.0F));
        detail::WriteU32(out, offset + RecordSpectralOffset, static_cast<std::uint32_t>(star.SpectralType));
        detail::WriteU32(out, offset + RecordFlagsOffset, static_cast<std::uint32_t>(star.Flags));
        detail::WriteF32(out, offset + RecordDirXOffset, star.Direction.X);
        detail::WriteF32(out, offset + RecordDirYOffset, star.Direction.Y);
        detail::WriteF32(out, offset + RecordDirZOffset, star.Direction.Z);
        detail::WriteF32(out, offset + RecordMagnitudeOffset, star.ApparentMagnitude);
        detail::WriteF32(out, offset + RecordColorROffset, star.Color.R);
        detail::WriteF32(out, offset + RecordColorGOffset, star.Color.G);
        detail::WriteF32(out, offset + RecordColorBOffset, star.Color.B);
        detail::WriteF32(out, offset + RecordTemperatureOffset, star.TemperatureK);
    }

    return Result<std::vector<std::byte>>::Success(std::move(out));
}
} // namespace TheStars
