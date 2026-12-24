#pragma once

#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/Error.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace TheStars::Strc
{
inline constexpr std::uint32_t Magic = 0x53545243u;
inline constexpr std::size_t HeaderSize = 256;
inline constexpr std::size_t RecordSize = 48;
inline constexpr std::uint16_t MinVersion = 4;
inline constexpr std::uint16_t MaxVersion = 6;
inline constexpr std::uint16_t ExportVersion = 6;

inline constexpr std::uint16_t HeaderFlagReadOnly = 1;
inline constexpr std::uint16_t HeaderFlagHasCustomName = 2;
inline constexpr std::uint16_t HeaderFlagIsProcedural = 4;
inline constexpr std::uint16_t HeaderFlagsMaskLegacy = 0x3;
inline constexpr std::uint16_t HeaderFlagsMaskV6 = 0x7;

inline constexpr std::uint32_t StarFlagHeroBit = 1;

inline constexpr std::size_t MagicOffset = 0;
inline constexpr std::size_t VersionOffset = 4;
inline constexpr std::size_t HeaderFlagsOffset = 6;
inline constexpr std::size_t StarCountOffset = 8;
inline constexpr std::size_t HeroCountOffset = 12;
inline constexpr std::size_t GenerationSeedOffset = 16;
inline constexpr std::size_t GenParamsOffset = 20;
inline constexpr std::size_t GenParamsCount = 8;
inline constexpr std::size_t RotationOffset = 52;
inline constexpr std::size_t V4DisplayNameOffset = 52;
inline constexpr std::size_t V56DisplayNameOffset = 64;
inline constexpr std::size_t DisplayNameFieldSize = 64;
inline constexpr std::size_t V4DateOffset = 116;
inline constexpr std::size_t V56DateOffset = 128;
inline constexpr std::size_t DateFieldSize = 32;

inline constexpr std::size_t RecordHipOffset = 0;
inline constexpr std::size_t RecordDistanceOffset = 4;
inline constexpr std::size_t RecordSpectralOffset = 8;
inline constexpr std::size_t RecordFlagsOffset = 12;
inline constexpr std::size_t RecordDirXOffset = 16;
inline constexpr std::size_t RecordDirYOffset = 20;
inline constexpr std::size_t RecordDirZOffset = 24;
inline constexpr std::size_t RecordMagnitudeOffset = 28;
inline constexpr std::size_t RecordColorROffset = 32;
inline constexpr std::size_t RecordColorGOffset = 36;
inline constexpr std::size_t RecordColorBOffset = 40;
inline constexpr std::size_t RecordTemperatureOffset = 44;

inline constexpr double DirectionUnitTolerance = 1e-4;
inline constexpr std::size_t DisplayNameMaxBytes = 63;
inline constexpr std::size_t DateMaxBytes = 31;

constexpr std::uint16_t HeaderFlagsMaskForVersion(std::uint16_t version) noexcept
{
    return version == 6 ? HeaderFlagsMaskV6 : HeaderFlagsMaskLegacy;
}

namespace detail
{
static_assert(sizeof(float) == sizeof(std::uint32_t));
static_assert(sizeof(int) == sizeof(std::int32_t));

inline std::uint16_t ReadU16(std::span<const std::byte> data, std::size_t offset) noexcept
{
    const std::uint32_t b0 = std::to_integer<std::uint32_t>(data[offset]);
    const std::uint32_t b1 = std::to_integer<std::uint32_t>(data[offset + 1]);
    return static_cast<std::uint16_t>(b0 | (b1 << 8));
}

inline std::uint32_t ReadU32(std::span<const std::byte> data, std::size_t offset) noexcept
{
    const std::uint32_t b0 = std::to_integer<std::uint32_t>(data[offset]);
    const std::uint32_t b1 = std::to_integer<std::uint32_t>(data[offset + 1]);
    const std::uint32_t b2 = std::to_integer<std::uint32_t>(data[offset + 2]);
    const std::uint32_t b3 = std::to_integer<std::uint32_t>(data[offset + 3]);
    return b0 | (b1 << 8) | (b2 << 16) | (b3 << 24);
}

inline std::int32_t ReadI32(std::span<const std::byte> data, std::size_t offset) noexcept
{
    return std::bit_cast<std::int32_t>(ReadU32(data, offset));
}

inline float ReadF32(std::span<const std::byte> data, std::size_t offset) noexcept
{
    return std::bit_cast<float>(ReadU32(data, offset));
}

inline void WriteU16(std::vector<std::byte>& out, std::size_t offset, std::uint16_t value) noexcept
{
    out[offset] = static_cast<std::byte>(value & 0xFFu);
    out[offset + 1] = static_cast<std::byte>((value >> 8) & 0xFFu);
}

inline void WriteU32(std::vector<std::byte>& out, std::size_t offset, std::uint32_t value) noexcept
{
    out[offset] = static_cast<std::byte>(value & 0xFFu);
    out[offset + 1] = static_cast<std::byte>((value >> 8) & 0xFFu);
    out[offset + 2] = static_cast<std::byte>((value >> 16) & 0xFFu);
    out[offset + 3] = static_cast<std::byte>((value >> 24) & 0xFFu);
}

inline void WriteI32(std::vector<std::byte>& out, std::size_t offset, std::int32_t value) noexcept
{
    WriteU32(out, offset, std::bit_cast<std::uint32_t>(value));
}

inline void WriteF32(std::vector<std::byte>& out, std::size_t offset, float value) noexcept
{
    WriteU32(out, offset, std::bit_cast<std::uint32_t>(value));
}

inline bool IsValidUtf8(std::string_view bytes) noexcept
{
    std::size_t i = 0;
    while (i < bytes.size())
    {
        const auto b0 = static_cast<unsigned char>(bytes[i]);
        if (b0 <= 0x7Fu)
        {
            ++i;
            continue;
        }

        std::size_t extra = 0;
        std::uint32_t codePoint = 0;
        if ((b0 & 0xE0u) == 0xC0u)
        {
            extra = 1;
            codePoint = b0 & 0x1Fu;
        }
        else if ((b0 & 0xF0u) == 0xE0u)
        {
            extra = 2;
            codePoint = b0 & 0x0Fu;
        }
        else if ((b0 & 0xF8u) == 0xF0u)
        {
            extra = 3;
            codePoint = b0 & 0x07u;
        }
        else
        {
            return false;
        }

        if (i + extra >= bytes.size())
        {
            return false;
        }
        for (std::size_t j = 1; j <= extra; ++j)
        {
            const auto bj = static_cast<unsigned char>(bytes[i + j]);
            if ((bj & 0xC0u) != 0x80u)
            {
                return false;
            }
            codePoint = (codePoint << 6) | static_cast<std::uint32_t>(bj & 0x3Fu);
        }

        if ((extra == 1 && codePoint < 0x80u) ||
            (extra == 2 && codePoint < 0x800u) ||
            (extra == 3 && codePoint < 0x10000u) ||
            codePoint > 0x10FFFFu ||
            (codePoint >= 0xD800u && codePoint <= 0xDFFFu))
        {
            return false;
        }
        i += extra + 1;
    }
    return true;
}

inline bool DecodeStringField(
    std::span<const std::byte> data,
    std::size_t offset,
    std::size_t fieldSize,
    const char* fieldName,
    const std::optional<std::filesystem::path>& path,
    std::string& outValue,
    Error& outError)
{
    std::size_t length = 0;
    while (length < fieldSize && data[offset + length] != std::byte{0})
    {
        ++length;
    }

    const char* chars = reinterpret_cast<const char*>(data.data() + offset);
    std::string value(chars, length);
    if (!IsValidUtf8(value))
    {
        outError = Error{ErrorCode::MalformedCatalog, "String field is not valid UTF-8", path, fieldName};
        return false;
    }

    outValue = std::move(value);
    return true;
}

inline bool ValidateStarValues(
    const StarRecord& star,
    const std::string& prefix,
    ErrorCode code,
    const std::optional<std::filesystem::path>& path,
    Error& outError)
{
    auto fail = [&](const std::string& member, const char* message)
    {
        outError = Error{code, message, path, prefix + "." + member};
        return false;
    };

    if (star.DistancePc.has_value())
    {
        const float distance = *star.DistancePc;
        if (!std::isfinite(distance))
        {
            return fail("distance_pc", "Distance must be finite or unknown (nullopt)");
        }
        if (distance <= 0.0F)
        {
            return fail("distance_pc", "Present distance must be greater than 0 pc");
        }
    }

    const std::uint32_t spectralRaw = static_cast<std::uint32_t>(star.SpectralType);
    if (spectralRaw > 7u && spectralRaw != 255u)
    {
        return fail("spectral_type", "Spectral type must be 0..7 or 255");
    }

    if ((static_cast<std::uint32_t>(star.Flags) & ~StarFlagHeroBit) != 0u)
    {
        return fail("flags", "Star flags contain unknown bits beyond bit 0");
    }

    if (!star.Direction.IsFinite())
    {
        return fail("direction", "Direction components must be finite");
    }
    const double x = static_cast<double>(star.Direction.X);
    const double y = static_cast<double>(star.Direction.Y);
    const double z = static_cast<double>(star.Direction.Z);
    const double length = std::sqrt(x * x + y * y + z * z);
    if (std::abs(length - 1.0) > DirectionUnitTolerance)
    {
        return fail("direction", "Direction must have unit Euclidean length within 1e-4");
    }

    if (!std::isfinite(star.ApparentMagnitude))
    {
        return fail("apparent_magnitude", "Apparent magnitude must be finite");
    }

    if (!star.Color.IsFinite())
    {
        return fail("color", "Color components must be finite");
    }
    if (star.Color.R < 0.0F || star.Color.G < 0.0F || star.Color.B < 0.0F)
    {
        return fail("color", "Color components must be >= 0");
    }

    if (!std::isfinite(star.TemperatureK))
    {
        return fail("temperature_k", "Temperature must be finite");
    }
    if (star.TemperatureK <= 0.0F)
    {
        return fail("temperature_k", "Temperature must be greater than 0 K");
    }

    return true;
}

inline bool ValidateGenParams(
    const std::array<float, GenParamsCount>& params,
    ErrorCode code,
    const std::optional<std::filesystem::path>& path,
    Error& outError)
{
    for (float value : params)
    {
        if (!std::isfinite(value))
        {
            outError = Error{code, "Generation parameters must all be finite", path, "header.gen_params"};
            return false;
        }
    }
    return true;
}

inline bool ValidateRotation(
    const EulerDegrees& rotation,
    ErrorCode code,
    const std::optional<std::filesystem::path>& path,
    Error& outError)
{
    if (!rotation.IsFinite())
    {
        outError = Error{code, "Rotation components must be finite", path, "header.rotation"};
        return false;
    }
    const float values[3] = {rotation.X, rotation.Y, rotation.Z};
    for (float value : values)
    {
        if (value < 0.0F || value > 360.0F)
        {
            outError = Error{code, "Rotation components must be within [0, 360] degrees", path, "header.rotation"};
            return false;
        }
    }
    return true;
}
} // namespace detail
} // namespace TheStars::Strc
