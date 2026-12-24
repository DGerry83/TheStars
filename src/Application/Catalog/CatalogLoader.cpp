#include "Application/Catalog/CatalogLoader.h"

#include "TheStars/Core/CatalogValidator.h"
#include "TheStars/Core/Error.h"

#include <utility>

namespace TheStars
{
CatalogLoader::CatalogLoader(ICatalogRepository& repository, CatalogPublisher& publisher) noexcept
    : Repository_(&repository),
      Publisher_(&publisher)
{
}

Result<std::shared_ptr<const Catalog>> CatalogLoader::Load(const std::filesystem::path& path) const
{
    auto loaded = Repository_->Load(path);
    if (!loaded.HasValue())
    {
        return Result<std::shared_ptr<const Catalog>>::Failure(loaded.Error());
    }

    const ValidationReport report = CatalogValidator::Validate(loaded.Value(), path.string());
    if (!report.IsValid())
    {
        Error error = report.Errors.empty()
            ? Error{ErrorCode::ValidationFailed, "Catalog failed canonical validation", path}
            : report.Errors.front();
        error.Code = ErrorCode::ValidationFailed;
        error.Path = path;
        return Result<std::shared_ptr<const Catalog>>::Failure(std::move(error));
    }

    return Publisher_->Publish(loaded.Value());
}
} // namespace TheStars
