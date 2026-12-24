#include "Application/Catalog/CatalogBrowser.h"

#include <algorithm>
#include <utility>

namespace TheStars
{
CatalogBrowser::CatalogBrowser(ICatalogRepository& repository) noexcept
    : Repository_(&repository)
{
}

Result<std::vector<CatalogMetadataEntry>> CatalogBrowser::List(
    const std::filesystem::path& folder) const
{
    auto entries = Repository_->Enumerate(folder);
    if (!entries.HasValue())
    {
        return Result<std::vector<CatalogMetadataEntry>>::Failure(entries.Error());
    }

    std::vector<CatalogMetadataEntry> sorted = std::move(entries).Value();
    std::sort(
        sorted.begin(),
        sorted.end(),
        [](const CatalogMetadataEntry& lhs, const CatalogMetadataEntry& rhs)
        {
            return lhs.Path.native() < rhs.Path.native();
        });
    return Result<std::vector<CatalogMetadataEntry>>::Success(std::move(sorted));
}
} // namespace TheStars
