#pragma once

#include "TheStars/Core/Catalog.h"

#include <cstdint>

namespace TheStars
{
class CatalogIdentityFactory
{
public:
    CatalogIdentityFactory();
    explicit CatalogIdentityFactory(std::uint64_t seed) noexcept;

    CatalogId CreateId() noexcept;

private:
    std::uint64_t Seed_;
    std::uint64_t Counter_ = 0;
};
} // namespace TheStars
