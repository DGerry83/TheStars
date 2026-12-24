#include "Application/Catalog/CatalogPublisher.h"

#include "TheStars/Core/CatalogValidator.h"
#include "TheStars/Core/Error.h"

#include <utility>

namespace TheStars
{
CatalogPublisher::CatalogPublisher() = default;

CatalogPublisher::CatalogPublisher(CatalogIdentityFactory identityFactory)
    : IdentityFactory_(std::move(identityFactory))
{
}

Result<std::shared_ptr<const Catalog>> CatalogPublisher::Publish(const Catalog& catalog)
{
    const ValidationReport report = CatalogValidator::Validate(catalog);
    if (!report.IsValid())
    {
        Error error = report.Errors.empty()
            ? Error{ErrorCode::ValidationFailed, "Catalog failed canonical validation"}
            : report.Errors.front();
        error.Code = ErrorCode::ValidationFailed;
        return Result<std::shared_ptr<const Catalog>>::Failure(std::move(error));
    }

    const Catalog withId = (catalog.Id().High == 0 && catalog.Id().Low == 0)
        ? catalog.WithId(IdentityFactory_.CreateId())
        : catalog;
    std::shared_ptr<const Catalog> snapshot = std::make_shared<const Catalog>(withId);
    Active_.store(snapshot, std::memory_order_release);
    return Result<std::shared_ptr<const Catalog>>::Success(std::move(snapshot));
}

std::shared_ptr<const Catalog> CatalogPublisher::Snapshot() const noexcept
{
    return Active_.load(std::memory_order_acquire);
}
} // namespace TheStars
