#pragma once

#include "Application/Catalog/ICatalogRepository.h"
#include "Application/Settings/ApplicationSettings.h"
#include "TheStars/Core/Camera.h"
#include "TheStars/Core/Catalog.h"
#include "TheStars/Core/Error.h"
#include "TheStars/Core/GenerationSettings.h"
#include "TheStars/Core/Image.h"
#include "TheStars/Core/MathTypes.h"
#include "TheStars/Core/RenderSettings.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace TheStars
{
enum class CatalogLoadState : std::uint32_t
{
    Empty = 0,
    Loading = 1,
    Ready = 2,
    Error = 3
};

enum class GenerationState : std::uint32_t
{
    Idle = 0,
    Pending = 1,
    Running = 2
};

enum class ExportJobState : std::uint32_t
{
    Idle = 0,
    Running = 1,
    Complete = 2,
    Error = 3
};

enum class NotificationSeverity : std::uint32_t
{
    Info = 0,
    Success = 1,
    Warning = 2,
    Error = 3
};

struct GeneratorNotification
{
    std::string StringId;
    std::string Text;
    NotificationSeverity Severity = NotificationSeverity::Info;

    bool operator==(const GeneratorNotification&) const = default;
};

struct GeneratorViewState
{
    CatalogLoadState CatalogState = CatalogLoadState::Empty;
    GenerationState Generation = GenerationState::Idle;
    ExportJobState Export = ExportJobState::Idle;

    std::shared_ptr<const Catalog> ActiveCatalog;
    std::filesystem::path ActiveCatalogPath;
    std::string ActiveDisplayName;
    std::size_t ActiveStarCount = 0;
    std::size_t ActiveHeroCount = 0;

    std::filesystem::path CatalogBrowseFolder;
    std::vector<CatalogMetadataEntry> CatalogEntries;

    RenderSettings Render{};
    EulerDegrees Rotation{};
    GenerationRecipe Recipe{};
    ApplicationSettings Settings{};
    ViewportCameraState Camera{};

    bool ReadOnly = false;
    bool ProtectionUnlocked = false;
    bool IsDirty = false;
    bool GenerationPending = false;
    bool RecipeValid = true;
    bool RenderSettingsValid = true;
    bool CanGenerate = false;
    bool CanCancel = false;
    bool CanExport = false;

    std::uint64_t GenerationRequestId = 0;
    double GenerationProgress = 0.0;
    double LastGenerationElapsedMs = 0.0;
    bool LastGenerationElapsedValid = false;

    std::uint32_t ExportProgressCurrent = 0;
    std::uint32_t ExportProgressTotal = 0;
    CubemapFace ExportProgressFace = CubemapFace::PositiveX;

    bool UiVisible = true;
    std::string StatusStringId = "status.noCatalog";
    std::vector<GeneratorNotification> Notifications;
    std::optional<Error> LastError;

    bool operator==(const GeneratorViewState&) const = default;
};
} // namespace TheStars
