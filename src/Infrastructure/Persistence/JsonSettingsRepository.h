#pragma once

#include "Application/Settings/ISettingsRepository.h"

namespace TheStars
{
class IFileSystem;

class JsonSettingsRepository final : public ISettingsRepository
{
public:
    explicit JsonSettingsRepository(IFileSystem& fileSystem) noexcept;

    Result<ApplicationSettings> Load(const std::filesystem::path& path) const override;
    Result<None> Save(
        const std::filesystem::path& path,
        const ApplicationSettings& settings,
        bool overwrite = true) const override;

private:
    IFileSystem* FileSystem_;
};
} // namespace TheStars
