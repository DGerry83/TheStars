#include "TheStars/Core/Catalog.h"

#include <utility>

namespace TheStars
{
Catalog::Catalog()
    : Catalog(CatalogId{}, CatalogMetadata{}, std::vector<StarRecord>{}, std::nullopt)
{
}

Catalog::Catalog(
    CatalogId id,
    CatalogMetadata metadata,
    std::vector<StarRecord> stars,
    std::optional<std::uint32_t> recipeVersion)
    : Id_(id),
      Metadata_(std::move(metadata)),
      Stars_(std::move(stars)),
      RecipeVersion_(recipeVersion)
{
}

CatalogId Catalog::Id() const noexcept
{
    return Id_;
}

const CatalogMetadata& Catalog::Metadata() const noexcept
{
    return Metadata_;
}

const std::vector<StarRecord>& Catalog::Stars() const noexcept
{
    return Stars_;
}

std::optional<std::uint32_t> Catalog::RecipeVersion() const noexcept
{
    return RecipeVersion_;
}

std::size_t Catalog::Size() const noexcept
{
    return Stars_.size();
}

bool Catalog::IsEmpty() const noexcept
{
    return Stars_.empty();
}

Catalog Catalog::WithId(CatalogId id) const
{
    return Catalog(id, Metadata_, Stars_, RecipeVersion_);
}
}
