#pragma once

#include "CatalogMetadata.h"
#include "Color.h"
#include "MathTypes.h"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace TheStars
{
enum class SpectralType : std::uint32_t
{
    O = 0,
    B = 1,
    A = 2,
    F = 3,
    G = 4,
    K = 5,
    M = 6,
    L = 7,
    Unknown = 255
};

enum class StarFlags : std::uint32_t
{
    None = 0,
    Hero = 1
};

constexpr StarFlags operator|(StarFlags lhs, StarFlags rhs) noexcept
{
    return static_cast<StarFlags>(static_cast<std::uint32_t>(lhs) | static_cast<std::uint32_t>(rhs));
}

constexpr StarFlags operator&(StarFlags lhs, StarFlags rhs) noexcept
{
    return static_cast<StarFlags>(static_cast<std::uint32_t>(lhs) & static_cast<std::uint32_t>(rhs));
}

constexpr StarFlags& operator|=(StarFlags& lhs, StarFlags rhs) noexcept
{
    lhs = lhs | rhs;
    return lhs;
}

constexpr bool HasFlag(StarFlags value, StarFlags flag) noexcept
{
    return (static_cast<std::uint32_t>(value) & static_cast<std::uint32_t>(flag)) != 0;
}

struct SourceRecordId
{
    static constexpr std::uint64_t ZeroHipMarker = std::uint64_t{1} << 63;
    static constexpr std::uint64_t ZeroHipOrdinalMask = ZeroHipMarker - 1;

    CatalogOrigin Origin = CatalogOrigin::Hyg;
    std::uint64_t Value = 0;

    constexpr SourceRecordId() = default;
    constexpr SourceRecordId(CatalogOrigin origin, std::uint64_t value) noexcept : Origin(origin), Value(value) {}

    // Nonzero legacy int32 HipparcosID maps to its exact uint32 bit pattern (no sign extension).
    // Zero HipparcosID maps to ZeroHipMarker | (catalogOrdinal & ZeroHipOrdinalMask) using the
    // record's 0-based catalog ordinal so multiple HIP-less rows remain distinct and deterministic.
    static constexpr SourceRecordId FromLegacy(
        CatalogOrigin origin,
        std::int32_t legacyHipparcosId,
        std::size_t catalogOrdinal) noexcept
    {
        if (legacyHipparcosId == 0)
        {
            return SourceRecordId{
                origin,
                ZeroHipMarker | (static_cast<std::uint64_t>(catalogOrdinal) & ZeroHipOrdinalMask)};
        }
        return SourceRecordId{origin, static_cast<std::uint64_t>(static_cast<std::uint32_t>(legacyHipparcosId))};
    }

    constexpr bool IsSynthesizedZeroHip() const noexcept
    {
        return (Value & ZeroHipMarker) != 0;
    }

    // Inverse of FromLegacy: bit-63 synthesized zero-HIP IDs return 0; others return low 32 bits as int32.
    constexpr std::int32_t ToLegacyHipparcos() const noexcept
    {
        if (IsSynthesizedZeroHip())
        {
            return 0;
        }
        return static_cast<std::int32_t>(static_cast<std::uint32_t>(Value));
    }

    bool operator==(const SourceRecordId&) const = default;
};

struct StarRecord
{
    SourceRecordId Id{};
    // Distance in parsecs; std::nullopt means unknown. C08 maps legacy STRC 0.0f to/from std::nullopt.
    std::optional<float> DistancePc = std::nullopt;
    TheStars::SpectralType SpectralType = TheStars::SpectralType::Unknown;
    StarFlags Flags = StarFlags::None;
    // Right-handed unit direction in catalog space (dimensionless components).
    Vector3 Direction{};
    // Apparent visual magnitude.
    float ApparentMagnitude = 0.0F;
    // Linear RGB.
    Color3 Color{};
    // Effective temperature in Kelvin.
    float TemperatureK = 0.0F;

    bool IsHero() const noexcept { return HasFlag(Flags, StarFlags::Hero); }

    bool operator==(const StarRecord&) const = default;
};
}
