#pragma once

#include "Application/Session/SessionState.h"
#include "TheStars/Core/Result.h"

#include <filesystem>

namespace TheStars
{
class ISessionRepository
{
public:
    virtual ~ISessionRepository() = default;

    virtual Result<SessionState> Load(const std::filesystem::path& path) const = 0;
    virtual Result<None> Save(
        const std::filesystem::path& path,
        const SessionState& session,
        bool overwrite = true) const = 0;
};
} // namespace TheStars
