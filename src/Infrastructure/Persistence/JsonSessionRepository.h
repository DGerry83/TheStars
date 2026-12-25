#pragma once

#include "Application/Session/ISessionRepository.h"

namespace TheStars
{
class IFileSystem;

class JsonSessionRepository final : public ISessionRepository
{
public:
    explicit JsonSessionRepository(IFileSystem& fileSystem) noexcept;

    Result<SessionState> Load(const std::filesystem::path& path) const override;
    Result<None> Save(
        const std::filesystem::path& path,
        const SessionState& session,
        bool overwrite = true) const override;

private:
    IFileSystem* FileSystem_;
};
} // namespace TheStars
