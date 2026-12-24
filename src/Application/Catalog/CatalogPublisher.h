#pragma once

#include "Application/Catalog/CatalogIdentityFactory.h"
#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/Result.h"

#include <atomic>
#include <memory>

namespace TheStars
{
class CatalogPublisher
{
public:
    CatalogPublisher();
    explicit CatalogPublisher(CatalogIdentityFactory identityFactory);

    CatalogPublisher(const CatalogPublisher&) = delete;
    CatalogPublisher& operator=(const CatalogPublisher&) = delete;

    Result<std::shared_ptr<const Catalog>> Publish(const Catalog& catalog);
    std::shared_ptr<const Catalog> Snapshot() const noexcept;

private:
    std::atomic<std::shared_ptr<const Catalog>> Active_{nullptr};
    CatalogIdentityFactory IdentityFactory_;
};
} // namespace TheStars
