#pragma once

#include "Application/Settings/ISettingsRepository.h"
#include "TheStars/Core/Result.h"

#include <filesystem>

namespace TheStars
{
class SettingsLoader
{
public:
    explicit SettingsLoader(ISettingsRepository& repository) noexcept;

    Result<ApplicationSettings> Load(const std::filesystem::path& path) const;

private:
    ISettingsRepository* Repository_;
};
} // namespace TheStars
