#pragma once

#include "Application/Catalog/ICatalogRepository.h"

namespace TheStars
{
class IFileSystem;

class StrcCatalogRepository final : public ICatalogRepository
{
public:
    explicit StrcCatalogRepository(IFileSystem& fileSystem) noexcept;

    Result<Catalog> Load(const std::filesystem::path& path) const override;
    Result<None> Save(
        const std::filesystem::path& path,
        const Catalog& catalog,
        bool overwrite) const override;
    Result<CatalogMetadata> ReadMetadata(const std::filesystem::path& path) const override;
    Result<std::vector<CatalogMetadataEntry>> Enumerate(
        const std::filesystem::path& folder) const override;

private:
    IFileSystem* FileSystem_;
};
} // namespace TheStars
