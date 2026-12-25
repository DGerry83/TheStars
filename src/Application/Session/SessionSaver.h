#pragma once

#include "Application/Session/ISessionRepository.h"
#include "TheStars/Core/Result.h"

#include <filesystem>

namespace TheStars
{
class SessionSaver
{
public:
    explicit SessionSaver(ISessionRepository& repository) noexcept;

    Result<None> Save(
        const std::filesystem::path& path,
        const SessionState& session,
        bool overwrite = true) const;

private:
    ISessionRepository* Repository_;
};
} // namespace TheStars
