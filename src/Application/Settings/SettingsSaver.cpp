#include "Application/Settings/SettingsSaver.h"

#include "Application/Settings/ApplicationSettingsValidator.h"
#include "TheStars/Core/Error.h"

#include <utility>

namespace TheStars
{
SettingsSaver::SettingsSaver(ISettingsRepository& repository) noexcept
    : Repository_(&repository)
{
}

Result<None> SettingsSaver::Save(
    const std::filesystem::path& path,
    const ApplicationSettings& settings,
    bool overwrite) const
{
    if (path.empty())
    {
        return Result<None>::Failure(
            Error{ErrorCode::InvalidInput, "File path is empty", path});
    }

    const ValidationReport report = ApplicationSettingsValidator::Validate(settings);
    if (report.HasErrors())
    {
        Error error = report.Errors.front();
        error.Path = path;
        return Result<None>::Failure(std::move(error));
    }

    return Repository_->Save(path, settings, overwrite);
}
} // namespace TheStars
