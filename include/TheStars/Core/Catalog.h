#pragma once

#include "CatalogMetadata.h"
#include "StarRecord.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace TheStars
{
struct CatalogId
{
    std::uint64_t High = 0;
    std::uint64_t Low = 0;

    bool operator==(const CatalogId&) const = default;
};

class Catalog
{
public:
    Catalog();
    Catalog(
        CatalogId id,
        CatalogMetadata metadata,
        std::vector<StarRecord> stars,
        std::optional<std::uint32_t> recipeVersion = std::nullopt);
    Catalog(const Catalog&) = default;
    Catalog(Catalog&&) = default;
    Catalog& operator=(const Catalog&) = default;
    Catalog& operator=(Catalog&&) = default;

    CatalogId Id() const noexcept;
    const CatalogMetadata& Metadata() const noexcept;
    const std::vector<StarRecord>& Stars() const noexcept;
    // Generation algorithm version associated with this catalog (not JSON recipe schema version).
    std::optional<std::uint32_t> RecipeVersion() const noexcept;
    std::size_t Size() const noexcept;
    bool IsEmpty() const noexcept;

    Catalog WithId(CatalogId id) const;

    bool operator==(const Catalog&) const = default;

private:
    CatalogId Id_;
    CatalogMetadata Metadata_;
    std::vector<StarRecord> Stars_;
    std::optional<std::uint32_t> RecipeVersion_;
};
}
