#pragma once

#include "Application/Generation/IRecipeRepository.h"

namespace TheStars
{
class IFileSystem;

class JsonRecipeRepository final : public IRecipeRepository
{
public:
    explicit JsonRecipeRepository(IFileSystem& fileSystem) noexcept;

    Result<GenerationRecipe> Load(const std::filesystem::path& path) const override;
    Result<None> Save(
        const std::filesystem::path& path,
        const GenerationRecipe& recipe,
        bool overwrite = true) const override;

private:
    IFileSystem* FileSystem_;
};
} // namespace TheStars
