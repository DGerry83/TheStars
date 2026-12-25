#include "Application/Settings/SettingsLoader.h"

#include "Application/Settings/ApplicationSettingsValidator.h"
#include "TheStars/Core/Error.h"

#include <utility>

namespace TheStars
{
SettingsLoader::SettingsLoader(ISettingsRepository& repository) noexcept
    : Repository_(&repository)
{
}

Result<ApplicationSettings> SettingsLoader::Load(const std::filesystem::path& path) const
{
    if (path.empty())
    {
        return Result<ApplicationSettings>::Failure(
            Error{ErrorCode::InvalidInput, "File path is empty", path});
    }

    auto loaded = Repository_->Load(path);
    if (!loaded.HasValue())
    {
        return Result<ApplicationSettings>::Failure(loaded.Error());
    }

    const ValidationReport report = ApplicationSettingsValidator::Validate(loaded.Value());
    if (report.HasErrors())
    {
        Error error = report.Errors.front();
        error.Path = path;
        return Result<ApplicationSettings>::Failure(std::move(error));
    }

    return Result<ApplicationSettings>::Success(loaded.Value());
}
} // namespace TheStars
