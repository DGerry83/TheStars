#pragma once

#include "Application/Generation/IRecipeRepository.h"
#include "TheStars/Core/GenerationSettings.h"
#include "TheStars/Core/Result.h"

#include <filesystem>

namespace TheStars
{
class RecipeSaver
{
public:
    explicit RecipeSaver(IRecipeRepository& repository) noexcept;

    Result<None> Save(
        const std::filesystem::path& path,
        const GenerationRecipe& recipe,
        bool overwrite = true) const;

private:
    IRecipeRepository* Repository_;
};
} // namespace TheStars
