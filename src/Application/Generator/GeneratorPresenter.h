#pragma once

#include "Application/Catalog/CatalogBrowser.h"
#include "Application/Catalog/CatalogLoader.h"
#include "Application/Catalog/CatalogPublisher.h"
#include "Application/Catalog/CatalogSaver.h"
#include "Application/Catalog/ICatalogRepository.h"
#include "Application/Export/ExportCoordinator.h"
#include "Application/Generation/GenerationJobQueue.h"
#include "Application/Generation/IRecipeRepository.h"
#include "Application/Generation/RecipeLoader.h"
#include "Application/Generation/RecipeSaver.h"
#include "Application/Generator/GeneratorViewState.h"
#include "Application/Generator/IFileDialog.h"
#include "Application/Session/ISessionRepository.h"
#include "Application/Session/SessionLoader.h"
#include "Application/Session/SessionSaver.h"
#include "Application/Settings/ISettingsRepository.h"
#include "Application/Settings/SettingsLoader.h"
#include "Application/Settings/SettingsSaver.h"
#include "TheStars/Core/Error.h"
#include "TheStars/Core/Result.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace TheStars
{
using DeleteCatalogFileFn = std::function<Result<None>(const std::filesystem::path&)>;

struct GeneratorPresenterDependencies
{
    ICatalogRepository& Catalogs;
    IRecipeRepository& Recipes;
    ISettingsRepository& Settings;
    ISessionRepository& Sessions;
    CatalogPublisher& Publisher;
    ExportCoordinator& Exporter;
    IFileDialog& Dialogs;
    DeleteCatalogFileFn DeleteFile{};
    GenerationJobQueue& GenerationQueue;
};

class GeneratorPresenter final
{
public:
    explicit GeneratorPresenter(GeneratorPresenterDependencies dependencies);
    ~GeneratorPresenter();

    GeneratorPresenter(const GeneratorPresenter&) = delete;
    GeneratorPresenter& operator=(const GeneratorPresenter&) = delete;

    CatalogPublisher& Publisher() noexcept;

    Result<None> NewProceduralSky();
    Result<None> LoadCatalog(const std::filesystem::path& path);
    Result<None> LoadCatalogFromDialog();
    Result<None> SaveActiveCatalog(bool overwrite = true);
    Result<None> SaveCatalogAs(const std::filesystem::path& path, bool overwrite = true);
    Result<None> SaveCatalogAsDialog(bool overwrite = true);
    Result<None> DeleteActiveCatalog();
    Result<None> UnlockActiveCatalog();
    Result<None> ProtectActiveCatalog();
    Result<None> RefreshCatalogList(const std::filesystem::path& folder);

    Result<None> SetRenderSettings(const RenderSettings& settings);
    Result<None> SetGenerationSettings(const GenerationSettings& settings);
    Result<None> SetRotation(EulerDegrees rotation);
    Result<None> SetViewportCamera(const ViewportCameraState& camera);
    Result<None> SetUiVisible(bool visible);
    Result<None> ToggleUiVisible();
    Result<None> SetApplicationSettings(const ApplicationSettings& settings);
    Result<None> SetExportOptions(const ExportDefaults& options);

    Result<None> Generate();
    Result<None> CancelGeneration();
    // Renderer/UI owner thread only: pumps queue outside ImGui frame and applies listener completions synchronously.
    void PumpGeneration();
    // Idempotent: cancels active work, removes queue listener, and joins executor; never call from worker thread.
    void ShutdownGeneration() noexcept;

    Result<None> LoadRecipe(const std::filesystem::path& path);
    Result<None> LoadRecipeFromDialog();
    Result<None> SaveRecipe(const std::filesystem::path& path, bool overwrite = true);
    Result<None> SaveRecipeDialog(bool overwrite = true);

    Result<None> StartExport(bool overwrite = false);
    Result<None> DismissExport();

    Result<None> LoadSettings(const std::filesystem::path& path);
    Result<None> SaveSettings(const std::filesystem::path& path, bool overwrite = true);
    Result<None> RestoreSession(const std::filesystem::path& path);
    Result<None> SaveSession(const std::filesystem::path& path, bool overwrite = true);

    Result<None> DismissError();
    Result<None> ClearNotifications();
    Result<None> DismissNotification(std::size_t index);

private:
    friend class GeneratorStateView;

    bool EffectiveReadOnly() const noexcept;
    Catalog BuildSaveSnapshot() const;
    Result<None> SaveCatalogToPath(const std::filesystem::path& path, bool overwrite);
    bool HasUnappliedDraftRelativeToBase() const noexcept;
    void AddNotification(const std::string& stringId, const std::string& text, NotificationSeverity severity);
    void RecordFailure(const Error& error, const std::string& stringId, const std::string& text);
    void ApplyGenerationCompletion(GenerationJobId jobId, Result<std::shared_ptr<const Catalog>> outcome);
    void ApplyQuietCancelledState();
    void InvalidateGenerationForExternalChange();
    GenerationState RestingGenerationState() const noexcept;

    CatalogLoader CatalogLoader_;
    CatalogSaver CatalogSaver_;
    CatalogBrowser CatalogBrowser_;
    RecipeLoader RecipeLoader_;
    RecipeSaver RecipeSaver_;
    SettingsLoader SettingsLoader_;
    SettingsSaver SettingsSaver_;
    SessionLoader SessionLoader_;
    SessionSaver SessionSaver_;

    CatalogPublisher* Publisher_;
    ExportCoordinator* Exporter_;
    IFileDialog* Dialogs_;
    DeleteCatalogFileFn DeleteFile_;
    GenerationJobQueue* Queue_;

    std::shared_ptr<const Catalog> ActiveCatalog_;
    std::filesystem::path ActiveCatalogPath_;
    RenderSettings Render_{};
    EulerDegrees Rotation_{};
    GenerationRecipe Recipe_{};
    ApplicationSettings Settings_{};
    ViewportCameraState Camera_{};
    GenerationRecipe BaseRecipe_{};

    std::filesystem::path CatalogBrowseFolder_;
    std::vector<CatalogMetadataEntry> CatalogEntries_;

    CatalogLoadState CatalogState_ = CatalogLoadState::Empty;
    GenerationState Generation_ = GenerationState::Idle;
    ExportJobState Export_ = ExportJobState::Idle;

    bool ProtectionUnlocked_ = false;
    bool NewProceduralDraft_ = false;
    bool IsDirty_ = false;
    bool RotationDirty_ = false;
    bool UiVisible_ = true;

    std::uint64_t GenerationRequestId_ = 0;
    GenerationJobId ActiveGenerationJobId_ = 0;
    GenerationRecipe SubmittedRecipe_{};
    std::chrono::steady_clock::time_point GenerationSubmitTime_{};
    bool ShutdownGenerationCalled_ = false;
    double GenerationProgress_ = 0.0;
    // Submission-to-owner-drain latency in milliseconds (not isolated CPU loop time or GPU time).
    double LastGenerationElapsedMs_ = 0.0;
    bool LastGenerationElapsedValid_ = false;

    std::uint32_t ExportProgressCurrent_ = 0;
    std::uint32_t ExportProgressTotal_ = 0;
    CubemapFace ExportProgressFace_ = CubemapFace::PositiveX;

    std::string StatusStringId_ = "status.noCatalog";
    std::vector<GeneratorNotification> Notifications_;
    std::optional<Error> LastError_;
};
} // namespace TheStars
