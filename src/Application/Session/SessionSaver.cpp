#include "Application/Session/SessionSaver.h"

#include "Application/Session/SessionStateValidator.h"
#include "TheStars/Core/Error.h"

#include <utility>

namespace TheStars
{
SessionSaver::SessionSaver(ISessionRepository& repository) noexcept
    : Repository_(&repository)
{
}

Result<None> SessionSaver::Save(
    const std::filesystem::path& path,
    const SessionState& session,
    bool overwrite) const
{
    if (path.empty())
    {
        return Result<None>::Failure(
            Error{ErrorCode::InvalidInput, "File path is empty", path});
    }

    const ValidationReport report = SessionStateValidator::Validate(session);
    if (report.HasErrors())
    {
        Error error = report.Errors.front();
        error.Path = path;
        return Result<None>::Failure(std::move(error));
    }

    return Repository_->Save(path, session, overwrite);
}
} // namespace TheStars
