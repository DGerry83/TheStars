#pragma once

#include "TheStars/Core/Result.h"

#include <filesystem>
#include <string>

namespace TheStars
{
class IFileDialog
{
public:
    virtual ~IFileDialog() = default;

    virtual Result<std::filesystem::path> OpenFile(
        const std::string& title,
        const std::string& filter) const = 0;
    virtual Result<std::filesystem::path> SaveFile(
        const std::string& title,
        const std::string& filter,
        const std::string& suggestedName) const = 0;
    virtual Result<std::filesystem::path> ChooseFolder(const std::string& title) const = 0;
};
} // namespace TheStars
