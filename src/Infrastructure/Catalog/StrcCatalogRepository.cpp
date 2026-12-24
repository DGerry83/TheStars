#include "StrcCatalogRepository.h"

#include "Application/Persistence/IFileSystem.h"
#include "Infrastructure/Catalog/StrcReader.h"
#include "Infrastructure/Catalog/StrcWriter.h"

#include "TheStars/Core/CatalogValidator.h"
#include "TheStars/Core/Error.h"

#include <algorithm>
#include <utility>

namespace TheStars
{
StrcCatalogRepository::StrcCatalogRepository(IFileSystem& fileSystem) noexcept
    : FileSystem_(&fileSystem)
{
}

Result<Catalog> StrcCatalogRepository::Load(const std::filesystem::path& path) const
{
    auto readResult = FileSystem_->Read(path);
    if (!readResult.HasValue())
    {
        Error err = readResult.Error();
        if (!err.Path.has_value())
        {
            err.Path = path;
        }
        return Result<Catalog>::Failure(std::move(err));
    }

    auto decodeResult = StrcReader::Decode(readResult.Value(), path);
    if (!decodeResult.HasValue())
    {
        Error err = decodeResult.Error();
        if (!err.Path.has_value())
        {
            err.Path = path;
        }
        return Result<Catalog>::Failure(std::move(err));
    }

    const ValidationReport report = CatalogValidator::Validate(decodeResult.Value(), path.string());
    if (!report.IsValid())
    {
        Error err = report.Errors.empty()
            ? Error{ErrorCode::ValidationFailed, "Catalog failed canonical validation", path}
            : report.Errors.front();
        err.Code = ErrorCode::ValidationFailed;
        err.Path = path;
        return Result<Catalog>::Failure(std::move(err));
    }

    return Result<Catalog>::Success(std::move(decodeResult).Value());
}

Result<None> StrcCatalogRepository::Save(
    const std::filesystem::path& path,
    const Catalog& catalog,
    bool overwrite) const
{
    auto encodeResult = StrcWriter::Encode(catalog);
    if (!encodeResult.HasValue())
    {
        Error err = encodeResult.Error();
        if (!err.Path.has_value())
        {
            err.Path = path;
        }
        return Result<None>::Failure(std::move(err));
    }

    return FileSystem_->WriteAtomic(path, encodeResult.Value(), overwrite);
}

Result<CatalogMetadata> StrcCatalogRepository::ReadMetadata(const std::filesystem::path& path) const
{
    auto loaded = Load(path);
    if (!loaded.HasValue())
    {
        return Result<CatalogMetadata>::Failure(loaded.Error());
    }
    return Result<CatalogMetadata>::Success(loaded.Value().Metadata());
}

Result<std::vector<CatalogMetadataEntry>> StrcCatalogRepository::Enumerate(
    const std::filesystem::path& folder) const
{
    auto candidates = FileSystem_->Enumerate(folder, ".bin");
    if (!candidates.HasValue())
    {
        Error err = candidates.Error();
        if (!err.Path.has_value())
        {
            err.Path = folder;
        }
        return Result<std::vector<CatalogMetadataEntry>>::Failure(std::move(err));
    }

    std::vector<CatalogMetadataEntry> entries;
    for (const std::filesystem::path& candidate : candidates.Value())
    {
        auto loaded = Load(candidate);
        if (loaded.HasValue())
        {
            entries.push_back(CatalogMetadataEntry{candidate, loaded.Value().Metadata()});
        }
    }

    std::sort(
        entries.begin(),
        entries.end(),
        [](const CatalogMetadataEntry& lhs, const CatalogMetadataEntry& rhs)
        {
            return lhs.Path.native() < rhs.Path.native();
        });

    return Result<std::vector<CatalogMetadataEntry>>::Success(std::move(entries));
}
} // namespace TheStars
