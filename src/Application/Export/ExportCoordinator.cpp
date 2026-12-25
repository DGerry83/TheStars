#include "ExportCoordinator.h"

#include "Application/Export/IImageEncoder.h"
#include "Application/Export/ICubemapRenderer.h"
#include "Application/Generation/IRecipeRepository.h"
#include "TheStars/Core/GenerationSettingsValidator.h"
#include "TheStars/Core/RenderSettingsValidator.h"

#include <array>
#include <cstddef>
#include <string_view>
#include <system_error>
#include <utility>

namespace
{
using namespace TheStars;

constexpr std::array<CubemapFace, 6> kExportFaces = {
    CubemapFace::PositiveX,
    CubemapFace::NegativeX,
    CubemapFace::PositiveY,
    CubemapFace::NegativeY,
    CubemapFace::PositiveZ,
    CubemapFace::NegativeZ};

constexpr std::array<const char*, 6> kFaceSuffixes = {"PX", "NX", "PY", "NY", "PZ", "NZ"};

bool IsSupportedFaceSize(std::uint32_t size) noexcept
{
    return size == 256U || size == 512U || size == 1024U || size == 2048U || size == 4096U;
}

std::string SanitizeBaseName(const std::string& raw)
{
    std::string replaced;
    replaced.reserve(raw.size());
    for (char ch : raw)
    {
        const unsigned char uc = static_cast<unsigned char>(ch);
        if (uc < 0x20U || ch == '<' || ch == '>' || ch == ':' || ch == '"'
            || ch == '/' || ch == '\\' || ch == '|' || ch == '?' || ch == '*')
        {
            replaced.push_back('_');
        }
        else
        {
            replaced.push_back(ch);
        }
    }

    std::size_t first = 0;
    std::size_t last = replaced.size();
    while (first < last && (replaced[first] == ' ' || replaced[first] == '.')) ++first;
    while (last > first && (replaced[last - 1] == ' ' || replaced[last - 1] == '.')) --last;

    std::size_t end = first;
    constexpr std::size_t kMaxBaseBytes = 80U;
    while (end < last)
    {
        const unsigned char c = static_cast<unsigned char>(replaced[end]);
        std::size_t cpLen = 1U;
        if ((c & 0xE0U) == 0xC0U) cpLen = 2U;
        else if ((c & 0xF0U) == 0xE0U) cpLen = 3U;
        else if ((c & 0xF8U) == 0xF0U) cpLen = 4U;
        if ((end - first) + cpLen > kMaxBaseBytes) break;
        end += cpLen;
    }

    return replaced.substr(first, end - first);
}

std::string ToLowerAscii(std::string value)
{
    for (char& ch : value)
    {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    }
    return value;
}

std::wstring ToLowerWide(std::wstring value)
{
    for (wchar_t& ch : value)
    {
        if (ch >= L'A' && ch <= L'Z') ch = static_cast<wchar_t>(ch - L'A' + L'a');
    }
    return value;
}

bool IsReservedDeviceBase(const std::string& base)
{
    const std::string lower = ToLowerAscii(base);
    static constexpr std::array<std::string_view, 22> kReserved = {
        "con", "prn", "aux", "nul",
        "com1", "com2", "com3", "com4", "com5", "com6", "com7", "com8", "com9",
        "lpt1", "lpt2", "lpt3", "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9"};
    for (std::string_view name : kReserved)
    {
        if (lower == name) return true;
    }
    return false;
}

bool IsValidDisplayName(const std::string& raw, std::string& outBase)
{
    if (raw.empty()) return false;
    bool allSpacesOrDots = true;
    for (char ch : raw)
    {
        if (ch != ' ' && ch != '.') allSpacesOrDots = false;
    }
    if (allSpacesOrDots) return false;

    const std::string base = SanitizeBaseName(raw);
    if (base.empty() || base == "." || base == ".." || IsReservedDeviceBase(base)) return false;
    outBase = base;
    return true;
}

Error MakeFieldError(const char* field, const char* message)
{
    return Error{ErrorCode::InvalidInput, message, std::nullopt, std::string(field)};
}

Error AnnotateFailure(Error error, const std::filesystem::path& path, const std::string& prefix)
{
    error.Path = path;
    error.Message = prefix + error.Message;
    return error;
}
}

namespace TheStars
{
ExportCoordinator::ExportCoordinator(
    ICubemapRenderer& renderer,
    IImageEncoder& encoder,
    IRecipeRepository& recipes) noexcept
    : Renderer_(&renderer), Encoder_(&encoder), Recipes_(&recipes)
{
}

Result<ExportReport> ExportCoordinator::Export(
    const ExportRequest& request,
    const ExportProgressCallback& onProgress) const
{
    if (request.OutputFolder.empty())
    {
        return Result<ExportReport>::Failure(MakeFieldError("outputFolder", "Export output folder must not be empty"));
    }
    if (!IsSupportedFaceSize(request.FaceSize))
    {
        return Result<ExportReport>::Failure(MakeFieldError("faceSize", "Export face size must be 256, 512, 1024, 2048, or 4096"));
    }
    if (request.Format != 0)
    {
        return Result<ExportReport>::Failure(MakeFieldError("format", "Export format must be PNG (0)"));
    }

    std::string baseName;
    if (!IsValidDisplayName(request.CatalogDisplayName, baseName))
    {
        return Result<ExportReport>::Failure(MakeFieldError("catalogDisplayName", "Catalog display name cannot form a safe filename"));
    }

    const ValidationReport settingsReport = RenderSettingsValidator::Validate(request.Settings);
    if (settingsReport.HasErrors())
    {
        return Result<ExportReport>::Failure(settingsReport.Errors.front());
    }

    if (request.IncludeRecipe)
    {
        if (!request.Recipe.has_value())
        {
            return Result<ExportReport>::Failure(MakeFieldError("recipe", "IncludeRecipe requires a complete recipe snapshot"));
        }
        const ValidationReport recipeReport = GenerationSettingsValidator::Validate(*request.Recipe);
        if (recipeReport.HasErrors())
        {
            return Result<ExportReport>::Failure(recipeReport.Errors.front());
        }
    }

    std::array<std::filesystem::path, 6> pngPaths;
    for (std::size_t i = 0; i < kExportFaces.size(); ++i)
    {
        pngPaths[i] = request.OutputFolder / (baseName + "_" + kFaceSuffixes[i] + ".png");
    }
    std::filesystem::path recipePath;
    if (request.IncludeRecipe)
    {
        recipePath = request.OutputFolder / (baseName + ".recipe.json");
    }

    std::vector<std::wstring> normalizedPaths;
    normalizedPaths.reserve(request.IncludeRecipe ? 7U : 6U);
    for (const auto& p : pngPaths)
    {
        normalizedPaths.push_back(ToLowerWide(p.lexically_normal().wstring()));
    }
    if (request.IncludeRecipe)
    {
        normalizedPaths.push_back(ToLowerWide(recipePath.lexically_normal().wstring()));
    }
    for (std::size_t i = 0; i < normalizedPaths.size(); ++i)
    {
        for (std::size_t j = i + 1U; j < normalizedPaths.size(); ++j)
        {
            if (normalizedPaths[i] == normalizedPaths[j])
            {
                return Result<ExportReport>::Failure(
                    MakeFieldError("outputPaths", "Export computed duplicate output file paths"));
            }
        }
    }

    std::error_code mkdirEc;
    std::filesystem::create_directories(request.OutputFolder, mkdirEc);
    std::error_code dirEc;
    const bool isDir = std::filesystem::is_directory(request.OutputFolder, dirEc);
    if (mkdirEc || dirEc || !isDir)
    {
        std::optional<std::int64_t> platformCode;
        if (mkdirEc) platformCode = static_cast<std::int64_t>(mkdirEc.value());
        else if (dirEc) platformCode = static_cast<std::int64_t>(dirEc.value());
        Error error{
            ErrorCode::FileWriteFailed,
            "Failed to create or access export output directory",
            request.OutputFolder,
            std::string("outputFolder"),
            std::nullopt,
            platformCode};
        return Result<ExportReport>::Failure(std::move(error));
    }

    ExportReport report{};
    report.SourceCatalogId = request.SourceCatalogId;
    report.CatalogDisplayName = request.CatalogDisplayName;
    report.OutputFolder = request.OutputFolder;
    report.FaceCount = 6U;

    for (std::size_t i = 0; i < kExportFaces.size(); ++i)
    {
        const std::string prefix = std::string("Face ") + kFaceSuffixes[i] + " ["
            + std::to_string(i + 1U) + "/6]: ";

        if (onProgress)
        {
            onProgress(ExportProgress{kExportFaces[i], static_cast<std::uint32_t>(i + 1U), 6U, pngPaths[i]});
        }

        auto faceResult = Renderer_->RenderFace(kExportFaces[i], request.FaceSize, request.Settings);
        if (faceResult.HasError())
        {
            Error err = faceResult.Error();
            return Result<ExportReport>::Failure(AnnotateFailure(std::move(err), pngPaths[i], prefix));
        }
        if (!faceResult.Value().IsValid())
        {
            return Result<ExportReport>::Failure(Error{
                ErrorCode::ReadbackFailed,
                prefix + "Renderer returned an invalid packed RGBA image",
                pngPaths[i],
                std::string("pixels")});
        }

        auto encodeResult = Encoder_->EncodePng(pngPaths[i], faceResult.Value(), request.Overwrite);
        if (encodeResult.HasError())
        {
            Error err = encodeResult.Error();
            return Result<ExportReport>::Failure(AnnotateFailure(std::move(err), pngPaths[i], prefix));
        }

        report.Faces.push_back(ExportFaceResult{kExportFaces[i], pngPaths[i], request.FaceSize});
    }

    if (request.IncludeRecipe)
    {
        auto recipeResult = Recipes_->Save(recipePath, *request.Recipe, request.Overwrite);
        if (recipeResult.HasError())
        {
            Error err = recipeResult.Error();
            return Result<ExportReport>::Failure(AnnotateFailure(std::move(err), recipePath, "Recipe: "));
        }
        report.RecipePath = recipePath;
    }

    return Result<ExportReport>::Success(std::move(report));
}
} // namespace TheStars
