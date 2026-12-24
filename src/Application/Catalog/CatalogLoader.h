#pragma once

#include "Application/Catalog/CatalogPublisher.h"
#include "Application/Catalog/ICatalogRepository.h"
#include "TheStars/Core/Result.h"

#include <filesystem>
#include <memory>

namespace TheStars
{
class CatalogLoader
{
public:
    explicit CatalogLoader(ICatalogRepository& repository, CatalogPublisher& publisher) noexcept;

    Result<std::shared_ptr<const Catalog>> Load(const std::filesystem::path& path) const;

private:
    ICatalogRepository* Repository_;
    CatalogPublisher* Publisher_;
};
} // namespace TheStars
