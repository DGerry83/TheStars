#pragma once

#include "Catalog.h"
#include "ValidationReport.h"

#include <string>

namespace TheStars
{
class CatalogValidator
{
public:
    static ValidationReport Validate(const Catalog& catalog, std::string source = {});
};
}
