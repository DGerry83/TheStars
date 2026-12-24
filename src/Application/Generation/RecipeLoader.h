#pragma once

#include "Application/Generation/IRecipeRepository.h"
#include "TheStars/Core/GenerationSettings.h"
#include "TheStars/Core/Result.h"

#include <filesystem>

namespace TheStars
{
class RecipeLoader
{
public:
    explicit RecipeLoader(IRecipeRepository& repository) noexcept;

    Result<GenerationRecipe> Load(const std::filesystem::path& path) const;

private:
    IRecipeRepository* Repository_;
};
} // namespace TheStars
