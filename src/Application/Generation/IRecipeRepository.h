#pragma once

#include "TheStars/Core/GenerationSettings.h"
#include "TheStars/Core/Result.h"

#include <filesystem>

namespace TheStars
{
class IRecipeRepository
{
public:
    virtual ~IRecipeRepository() = default;

    virtual Result<GenerationRecipe> Load(const std::filesystem::path& path) const = 0;
    virtual Result<None> Save(
        const std::filesystem::path& path,
        const GenerationRecipe& recipe,
        bool overwrite = true) const = 0;
};
} // namespace TheStars
