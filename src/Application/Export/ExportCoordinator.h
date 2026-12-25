#pragma once

#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/GenerationSettings.h"
#include "TheStars/Core/Image.h"
#include "TheStars/Core/RenderSettings.h"
#include "TheStars/Core/Result.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace TheStars
{
class ICubemapRenderer;
class IImageEncoder;
class IRecipeRepository;

struct ExportRequest
{
    std::filesystem::path OutputFolder;
    std::string CatalogDisplayName;
    CatalogId SourceCatalogId{};
    std::uint32_t FaceSize = 1024U;
    int Format = 0; // PNG = 0 (DESIGN_SPEC export.format numeric enum)
    bool IncludeRecipe = true;
    bool Overwrite = false;
    RenderSettings Settings{};
    std::optional<GenerationRecipe> Recipe;

    bool operator==(const ExportRequest&) const = default;
};

struct ExportFaceResult
{
    CubemapFace Face;
    std::filesystem::path Path;
    std::uint32_t Size = 0;

    bool operator==(const ExportFaceResult&) const = default;
};

struct ExportReport
{
    CatalogId SourceCatalogId{};
    std::string CatalogDisplayName;
    std::filesystem::path OutputFolder;
    std::vector<ExportFaceResult> Faces;
    std::optional<std::filesystem::path> RecipePath;
    std::uint32_t FaceCount = 0;

    bool operator==(const ExportReport&) const = default;
};

struct ExportProgress
{
    CubemapFace Face;
    std::uint32_t Current = 0;
    std::uint32_t Total = 0;
    std::filesystem::path Path;
};

using ExportProgressCallback = std::function<void(const ExportProgress&)>;

class ExportCoordinator
{
public:
    ExportCoordinator(
        ICubemapRenderer& renderer,
        IImageEncoder& encoder,
        IRecipeRepository& recipes) noexcept;

    Result<ExportReport> Export(
        const ExportRequest& request,
        const ExportProgressCallback& onProgress = {}) const;

private:
    ICubemapRenderer* Renderer_ = nullptr;
    IImageEncoder* Encoder_ = nullptr;
    IRecipeRepository* Recipes_ = nullptr;
};
} // namespace TheStars
