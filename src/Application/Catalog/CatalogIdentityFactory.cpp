#include "Application/Catalog/CatalogIdentityFactory.h"

#include <random>

namespace
{
std::uint64_t MixBits(std::uint64_t value) noexcept
{
    value += 0x9E3779B97F4A7C15ULL;
    std::uint64_t z = value;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}
}

namespace TheStars
{
CatalogIdentityFactory::CatalogIdentityFactory()
    : CatalogIdentityFactory(
          (static_cast<std::uint64_t>(std::random_device{}()) << 32) ^
          static_cast<std::uint64_t>(std::random_device{}()))
{
}

CatalogIdentityFactory::CatalogIdentityFactory(std::uint64_t seed) noexcept
    : Seed_(seed)
{
}

CatalogId CatalogIdentityFactory::CreateId() noexcept
{
    const std::uint64_t step = ++Counter_;
    const std::uint64_t high = MixBits(Seed_ ^ (step * 0xD6E8FEB86659FD93ULL));
    const std::uint64_t low = MixBits(Seed_ + step);
    return CatalogId{high == 0 ? 1 : high, low == 0 ? 1 : low};
}
} // namespace TheStars
