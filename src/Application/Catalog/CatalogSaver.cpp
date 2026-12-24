#include "Application/Catalog/CatalogSaver.h"

namespace TheStars
{
CatalogSaver::CatalogSaver(ICatalogRepository& repository) noexcept
    : Repository_(&repository)
{
}

Result<None> CatalogSaver::Save(
    const std::filesystem::path& path,
    const Catalog& catalog,
    bool overwrite) const
{
    return Repository_->Save(path, catalog, overwrite);
}
} // namespace TheStars
