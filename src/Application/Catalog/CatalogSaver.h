#pragma once

#include "Application/Catalog/ICatalogRepository.h"
#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/Result.h"

#include <filesystem>

namespace TheStars
{
class CatalogSaver
{
public:
    explicit CatalogSaver(ICatalogRepository& repository) noexcept;

    Result<None> Save(const std::filesystem::path& path, const Catalog& catalog, bool overwrite) const;

private:
    ICatalogRepository* Repository_;
};
} // namespace TheStars
