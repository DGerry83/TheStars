#pragma once

#include "MathTypes.h"

#include <array>
#include <cstdint>
#include <string>

namespace TheStars
{
enum class CatalogOrigin : std::uint32_t
{
    Hyg = 0,
    Legacy = 1,
    Procedural = 2,
    Synthetic = 3
};

struct CatalogMetadata
{
    std::string DisplayName;
    CatalogOrigin Origin = CatalogOrigin::Procedural;
    bool ReadOnly = false;
    std::uint32_t HeroCount = 0;
    EulerDegrees Rotation{};
    // ISO-8601 UTC ("YYYY-MM-DDTHH:MM:SSZ") when populated; empty when unset.
    std::string CreatedUtc;
    std::string SourceName;
    std::string SourceVersion;
    std::string DataLicense;
    int GenerationSeed = 0;
    // STRC gen_params order: [0] min magnitude, [1] max magnitude, [2] magnitude bias,
    // [3] clustering, [4] population bias, [5] main-sequence strength,
    // [6] red-giant frequency, [7] disc flatness.
    std::array<float, 8> GenerationParams{};
    bool HasCustomName = false;

    bool operator==(const CatalogMetadata&) const = default;
};
}
