#pragma once

#include "Application/Session/ISessionRepository.h"
#include "TheStars/Core/Result.h"

#include <filesystem>

namespace TheStars
{
class SessionLoader
{
public:
    explicit SessionLoader(ISessionRepository& repository) noexcept;

    Result<SessionState> Load(const std::filesystem::path& path) const;

private:
    ISessionRepository* Repository_;
};
} // namespace TheStars
