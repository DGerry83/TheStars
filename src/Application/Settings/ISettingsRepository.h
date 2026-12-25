#pragma once

#include "Application/Settings/ApplicationSettings.h"
#include "TheStars/Core/Result.h"

#include <filesystem>

namespace TheStars
{
class ISettingsRepository
{
public:
    virtual ~ISettingsRepository() = default;

    virtual Result<ApplicationSettings> Load(const std::filesystem::path& path) const = 0;
    virtual Result<None> Save(
        const std::filesystem::path& path,
        const ApplicationSettings& settings,
        bool overwrite = true) const = 0;
};
} // namespace TheStars
