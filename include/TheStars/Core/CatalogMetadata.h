#pragma once

#include "MathTypes.h"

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

    bool operator==(const CatalogMetadata&) const = default;
};
}
