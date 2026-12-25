#pragma once

#include "Application/Export/IImageEncoder.h"

namespace TheStars
{
class IFileSystem;

class WicImageEncoder final : public IImageEncoder
{
public:
    explicit WicImageEncoder(IFileSystem& fileSystem) noexcept;

    Result<None> EncodePng(
        const std::filesystem::path& path,
        const ImagePixels& image,
        bool overwrite) const override;

private:
    IFileSystem* FileSystem_ = nullptr;
};
} // namespace TheStars
