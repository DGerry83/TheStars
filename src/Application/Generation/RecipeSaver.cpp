#include "Application/Generation/RecipeSaver.h"

#include "TheStars/Core/GenerationSettingsValidator.h"

#include <utility>

namespace TheStars
{
RecipeSaver::RecipeSaver(IRecipeRepository& repository) noexcept
    : Repository_(&repository)
{
}

Result<None> RecipeSaver::Save(
    const std::filesystem::path& path,
    const GenerationRecipe& recipe,
    bool overwrite) const
{
    const ValidationReport report = GenerationSettingsValidator::Validate(recipe);
    if (report.HasErrors())
    {
        Error error = report.Errors.front();
        error.Path = path;
        return Result<None>::Failure(std::move(error));
    }

    return Repository_->Save(path, recipe, overwrite);
}
} // namespace TheStars
