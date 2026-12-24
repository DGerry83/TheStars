#pragma once

#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/Result.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <span>

namespace TheStars
{
class StrcReader
{
public:
    static Result<Catalog> Decode(
        std::span<const std::byte> data,
        std::optional<std::filesystem::path> path = std::nullopt);
};
} // namespace TheStars
