#pragma once

#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/CatalogMetadata.h"
#include "TheStars/Core/Result.h"

#include <filesystem>
#include <vector>

namespace TheStars
{
struct CatalogMetadataEntry
{
    std::filesystem::path Path;
    CatalogMetadata Metadata;

    bool operator==(const CatalogMetadataEntry&) const = default;
};

class ICatalogRepository
{
public:
    virtual ~ICatalogRepository() = default;

    virtual Result<Catalog> Load(const std::filesystem::path& path) const = 0;
    virtual Result<None> Save(
        const std::filesystem::path& path,
        const Catalog& catalog,
        bool overwrite) const = 0;
    virtual Result<CatalogMetadata> ReadMetadata(const std::filesystem::path& path) const = 0;
    virtual Result<std::vector<CatalogMetadataEntry>> Enumerate(
        const std::filesystem::path& folder) const = 0;
};
} // namespace TheStars
