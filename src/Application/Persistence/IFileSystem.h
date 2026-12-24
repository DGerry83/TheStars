#pragma once

#include "TheStars/Core/Result.h"

#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace TheStars
{
using ByteSpanOwner = std::vector<std::byte>;

class IFileSystem
{
public:
    virtual ~IFileSystem() = default;

    virtual Result<ByteSpanOwner> Read(const std::filesystem::path& path) const = 0;
    virtual Result<None> WriteAtomic(
        const std::filesystem::path& path,
        std::span<const std::byte> bytes,
        bool overwrite) const = 0;
    virtual Result<std::vector<std::filesystem::path>> Enumerate(
        const std::filesystem::path& folder,
        const std::string& extension) const = 0;
    virtual Result<bool> Exists(const std::filesystem::path& path) const = 0;
};
} // namespace TheStars
