#include "Application/Session/SessionLoader.h"

#include "Application/Session/SessionStateValidator.h"
#include "TheStars/Core/Error.h"

#include <utility>

namespace TheStars
{
SessionLoader::SessionLoader(ISessionRepository& repository) noexcept
    : Repository_(&repository)
{
}

Result<SessionState> SessionLoader::Load(const std::filesystem::path& path) const
{
    if (path.empty())
    {
        return Result<SessionState>::Failure(
            Error{ErrorCode::InvalidInput, "File path is empty", path});
    }

    auto loaded = Repository_->Load(path);
    if (!loaded.HasValue())
    {
        return Result<SessionState>::Failure(loaded.Error());
    }

    const ValidationReport report = SessionStateValidator::Validate(loaded.Value());
    if (report.HasErrors())
    {
        Error error = report.Errors.front();
        error.Path = path;
        return Result<SessionState>::Failure(std::move(error));
    }

    return Result<SessionState>::Success(loaded.Value());
}
} // namespace TheStars
