#pragma once

#include "Application/Settings/ISettingsRepository.h"
#include "TheStars/Core/Result.h"

#include <filesystem>

namespace TheStars
{
class SettingsSaver
{
public:
    explicit SettingsSaver(ISettingsRepository& repository) noexcept;

    Result<None> Save(
        const std::filesystem::path& path,
        const ApplicationSettings& settings,
        bool overwrite = true) const;

private:
    ISettingsRepository* Repository_;
};
} // namespace TheStars
