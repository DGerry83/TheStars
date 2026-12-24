#pragma once

#include "Application/Catalog/ICatalogRepository.h"
#include "TheStars/Core/Result.h"

#include <filesystem>
#include <vector>

namespace TheStars
{
class CatalogBrowser
{
public:
    explicit CatalogBrowser(ICatalogRepository& repository) noexcept;

    Result<std::vector<CatalogMetadataEntry>> List(const std::filesystem::path& folder) const;

private:
    ICatalogRepository* Repository_;
};
} // namespace TheStars
