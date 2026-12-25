#pragma once

#include "TheStars/Core/Image.h"
#include "TheStars/Core/Result.h"

#include <filesystem>

namespace TheStars
{
class IImageEncoder
{
public:
    virtual ~IImageEncoder() = default;

    virtual Result<None> EncodePng(
        const std::filesystem::path& path,
        const ImagePixels& image,
        bool overwrite) const = 0;
};
} // namespace TheStars
