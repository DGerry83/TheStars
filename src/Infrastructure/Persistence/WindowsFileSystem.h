#pragma once

#include "Application/Persistence/IFileSystem.h"

namespace TheStars
{
class WindowsFileSystem final : public IFileSystem
{
public:
    Result<ByteSpanOwner> Read(const std::filesystem::path& path) const override;
    Result<None> WriteAtomic(
        const std::filesystem::path& path,
        std::span<const std::byte> bytes,
        bool overwrite) const override;
    Result<std::vector<std::filesystem::path>> Enumerate(
        const std::filesystem::path& folder,
        const std::string& extension) const override;
    Result<bool> Exists(const std::filesystem::path& path) const override;
};
} // namespace TheStars
