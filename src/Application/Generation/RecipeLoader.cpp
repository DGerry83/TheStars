#include "Application/Generation/RecipeLoader.h"

#include "TheStars/Core/GenerationSettingsValidator.h"

#include <utility>

namespace TheStars
{
RecipeLoader::RecipeLoader(IRecipeRepository& repository) noexcept
    : Repository_(&repository)
{
}

Result<GenerationRecipe> RecipeLoader::Load(const std::filesystem::path& path) const
{
    auto loaded = Repository_->Load(path);
    if (!loaded.HasValue())
    {
        return Result<GenerationRecipe>::Failure(loaded.Error());
    }

    const ValidationReport report = GenerationSettingsValidator::Validate(loaded.Value());
    if (report.HasErrors())
    {
        Error error = report.Errors.front();
        error.Path = path;
        return Result<GenerationRecipe>::Failure(std::move(error));
    }

    return Result<GenerationRecipe>::Success(loaded.Value());
}
} // namespace TheStars
