#pragma once

#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/Result.h"

#include <cstddef>
#include <vector>

namespace TheStars
{
class StrcWriter
{
public:
    static Result<std::vector<std::byte>> Encode(const Catalog& catalog);
};
} // namespace TheStars
