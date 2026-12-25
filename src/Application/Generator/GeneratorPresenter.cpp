#include "Application/Generator/GeneratorPresenter.h"

#include "Application/Settings/ApplicationSettingsValidator.h"
#include "TheStars/Core/GenerationSettingsValidator.h"
#include "TheStars/Core/RenderSettingsValidator.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <exception>
#include <utility>

namespace TheStars
{
namespace
{
Error MakeError(ErrorCode code, const std::string& message, const char* field)
{
    Error error{code, message};
    if (field != nullptr)
    {
        error.Field = std::string(field);
    }
    return error;
}

std::string PathDisplay(const std::filesystem::path& path)
{
    return path.string();
}

bool IsSupportedFaceSizeValue(std::uint32_t size) noexcept
{
    return size == 256U || size == 512U || size == 1024U || size == 2048U || size == 4096U;
}
} // namespace

GeneratorPresenter::GeneratorPresenter(GeneratorPresenterDependencies dependencies)
    : CatalogLoader_(dependencies.Catalogs, dependencies.Publisher),
      CatalogSaver_(dependencies.Catalogs),
      CatalogBrowser_(dependencies.Catalogs),
      RecipeLoader_(dependencies.Recipes),
      RecipeSaver_(dependencies.Recipes),
      SettingsLoader_(dependencies.Settings),
      SettingsSaver_(dependencies.Settings),
      SessionLoader_(dependencies.Sessions),
      SessionSaver_(dependencies.Sessions),
      Publisher_(&dependencies.Publisher),
      Exporter_(&dependencies.Exporter),
      Dialogs_(&dependencies.Dialogs),
      DeleteFile_(std::move(dependencies.DeleteFile)),
      Queue_(&dependencies.GenerationQueue)
{
    Queue_->SetCompletionListener([this](GenerationJobId jobId, Result<std::shared_ptr<const Catalog>> outcome) {
        ApplyGenerationCompletion(jobId, std::move(outcome));
    });
}

GeneratorPresenter::~GeneratorPresenter()
{
    ShutdownGeneration();
}

CatalogPublisher& GeneratorPresenter::Publisher() noexcept
{
    return *Publisher_;
}

bool GeneratorPresenter::EffectiveReadOnly() const noexcept
{
    if (NewProceduralDraft_)
    {
        return false;
    }
    return ActiveCatalog_ != nullptr && ActiveCatalog_->Metadata().ReadOnly && !ProtectionUnlocked_;
}

bool GeneratorPresenter::HasUnappliedDraftRelativeToBase() const noexcept
{
    return Recipe_.Settings != BaseRecipe_.Settings || Recipe_.AlgorithmVersion != BaseRecipe_.AlgorithmVersion;
}

GenerationState GeneratorPresenter::RestingGenerationState() const noexcept
{
    return HasUnappliedDraftRelativeToBase() ? GenerationState::Pending : GenerationState::Idle;
}

void GeneratorPresenter::AddNotification(
    const std::string& stringId,
    const std::string& text,
    NotificationSeverity severity)
{
    Notifications_.push_back(GeneratorNotification{stringId, text, severity});
}

void GeneratorPresenter::RecordFailure(const Error& error, const std::string& stringId, const std::string& text)
{
    LastError_ = error;
    AddNotification(stringId, text, NotificationSeverity::Error);
}

Result<None> GeneratorPresenter::NewProceduralSky()
{
    InvalidateGenerationForExternalChange();
    Recipe_ = GenerationRecipe{};
    Rotation_ = EulerDegrees{0.0F, 0.0F, 0.0F};
    ActiveCatalogPath_.clear();
    ProtectionUnlocked_ = false;
    NewProceduralDraft_ = true;
    Generation_ = GenerationState::Pending;
    Export_ = ExportJobState::Idle;
    ExportProgressCurrent_ = 0;
    ExportProgressTotal_ = 0;
    IsDirty_ = false;
    RotationDirty_ = false;
    CatalogState_ = ActiveCatalog_ != nullptr ? CatalogLoadState::Ready : CatalogLoadState::Empty;
    LastError_.reset();
    StatusStringId_ = "status.generationPending";
    AddNotification("status.generationPending", "Generation settings changed. Generate to apply them.", NotificationSeverity::Info);
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::LoadCatalog(const std::filesystem::path& path)
{
    InvalidateGenerationForExternalChange();
    CatalogState_ = CatalogLoadState::Loading;
    StatusStringId_ = "status.loadingCatalog";

    auto loaded = CatalogLoader_.Load(path);
    if (!loaded.HasValue())
    {
        Error error = loaded.Error();
        if (!error.Path.has_value())
        {
            error.Path = path;
        }
        CatalogState_ = CatalogLoadState::Error;
        StatusStringId_ = "error.catalogLoad";
        RecordFailure(error, "error.catalogLoad", "Failed to load catalog " + PathDisplay(path) + ": " + error.Message);
        return Result<None>::Failure(std::move(error));
    }

    ActiveCatalog_ = loaded.Value();
    ActiveCatalogPath_ = path;
    CatalogState_ = CatalogLoadState::Ready;
    ProtectionUnlocked_ = false;
    NewProceduralDraft_ = false;
    IsDirty_ = false;
    RotationDirty_ = false;
    BaseRecipe_ = Recipe_;
    Generation_ = GenerationState::Idle;
    LastError_.reset();
    StatusStringId_ = "status.catalogLoaded";
    AddNotification(
        "status.catalogLoaded",
        "Loaded " + ActiveCatalog_->Metadata().DisplayName + " (" + std::to_string(ActiveCatalog_->Size()) + " stars).",
        NotificationSeverity::Success);
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::LoadCatalogFromDialog()
{
    auto chosen = Dialogs_->OpenFile("Open Catalog", "TheStars Catalog (*.bin)|*.bin");
    if (!chosen.HasValue())
    {
        Error error = chosen.Error();
        if (error.Code == ErrorCode::Cancelled)
        {
            return Result<None>::Failure(std::move(error));
        }
        StatusStringId_ = "error.catalogLoad";
        RecordFailure(error, "error.catalogLoad", "Failed to load catalog: " + error.Message);
        return Result<None>::Failure(std::move(error));
    }
    return LoadCatalog(chosen.Value());
}

Result<None> GeneratorPresenter::SaveActiveCatalog(bool overwrite)
{
    if (ActiveCatalog_ == nullptr)
    {
        const Error error = MakeError(ErrorCode::InvalidInput, "No active catalog to save.", "catalog");
        StatusStringId_ = "error.catalogSave";
        RecordFailure(error, "error.catalogSave", "Failed to save catalog: " + error.Message);
        return Result<None>::Failure(error);
    }
    if (ActiveCatalogPath_.empty())
    {
        return SaveCatalogAsDialog(overwrite);
    }
    if (EffectiveReadOnly())
    {
        const Error error = MakeError(ErrorCode::InvalidInput, "Catalog is read-only; unlock before saving in place or use Save As.", "readOnly");
        StatusStringId_ = "error.catalogSave";
        RecordFailure(error, "error.catalogSave", "Failed to save catalog " + PathDisplay(ActiveCatalogPath_) + ": " + error.Message);
        return Result<None>::Failure(error);
    }

    return SaveCatalogToPath(ActiveCatalogPath_, overwrite);
}

Result<None> GeneratorPresenter::SaveCatalogAs(const std::filesystem::path& path, bool overwrite)
{
    if (ActiveCatalog_ == nullptr || path.empty())
    {
        const Error error = MakeError(ErrorCode::InvalidInput,
                                      ActiveCatalog_ == nullptr ? "No active catalog to save." : "Save path is empty.",
                                      ActiveCatalog_ == nullptr ? "catalog" : "path");
        StatusStringId_ = "error.catalogSave";
        RecordFailure(error, "error.catalogSave", "Failed to save catalog: " + error.Message);
        return Result<None>::Failure(error);
    }
    if (EffectiveReadOnly() && path == ActiveCatalogPath_)
    {
        const Error error = MakeError(ErrorCode::InvalidInput, "Catalog is read-only; choose a different path to save a copy.", "readOnly");
        StatusStringId_ = "error.catalogSave";
        RecordFailure(error, "error.catalogSave", "Failed to save catalog " + PathDisplay(path) + ": " + error.Message);
        return Result<None>::Failure(error);
    }

    return SaveCatalogToPath(path, overwrite);
}

Catalog GeneratorPresenter::BuildSaveSnapshot() const
{
    CatalogMetadata metadata = ActiveCatalog_->Metadata();
    metadata.Rotation = Rotation_;
    if (ProtectionUnlocked_)
    {
        metadata.ReadOnly = false;
    }
    return Catalog(ActiveCatalog_->Id(), std::move(metadata), ActiveCatalog_->Stars(), ActiveCatalog_->RecipeVersion());
}

Result<None> GeneratorPresenter::SaveCatalogToPath(const std::filesystem::path& path, bool overwrite)
{
    StatusStringId_ = "status.savingCatalog";
    const Catalog toSave = BuildSaveSnapshot();
    auto saved = CatalogSaver_.Save(path, toSave, overwrite);
    if (!saved.HasValue())
    {
        Error error = saved.Error();
        StatusStringId_ = "error.catalogSave";
        RecordFailure(error, "error.catalogSave", "Failed to save catalog " + PathDisplay(path) + ": " + error.Message);
        return Result<None>::Failure(std::move(error));
    }

    auto published = Publisher_->Publish(toSave);
    if (!published.HasValue())
    {
        Error error = published.Error();
        const std::string detail = std::move(error.Message);
        error.Message = "Catalog file written to " + PathDisplay(path) + " but active snapshot publication failed: " + detail;
        StatusStringId_ = "error.catalogSave";
        RecordFailure(error, "error.catalogSave", error.Message);
        return Result<None>::Failure(std::move(error));
    }

    const std::shared_ptr<const Catalog> savedSnapshot = published.Value();
    ActiveCatalog_ = savedSnapshot;
    ActiveCatalogPath_ = path;
    IsDirty_ = false;
    RotationDirty_ = false;
    ProtectionUnlocked_ = false;
    for (auto& entry : CatalogEntries_)
    {
        if (entry.Path == path)
        {
            entry.Metadata = savedSnapshot->Metadata();
        }
    }
    LastError_.reset();
    StatusStringId_ = "status.catalogSaved";
    AddNotification("status.catalogSaved", "Catalog saved to " + PathDisplay(path) + ".", NotificationSeverity::Success);
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::SaveCatalogAsDialog(bool overwrite)
{
    const std::string suggested = ActiveCatalog_ != nullptr && !ActiveCatalog_->Metadata().DisplayName.empty()
        ? ActiveCatalog_->Metadata().DisplayName + ".bin"
        : "MyStarfield.bin";
    auto chosen = Dialogs_->SaveFile("Save Catalog As", "TheStars Catalog (*.bin)|*.bin", suggested);
    if (!chosen.HasValue())
    {
        Error error = chosen.Error();
        if (error.Code == ErrorCode::Cancelled)
        {
            return Result<None>::Failure(std::move(error));
        }
        StatusStringId_ = "error.catalogSave";
        RecordFailure(error, "error.catalogSave", "Failed to save catalog: " + error.Message);
        return Result<None>::Failure(std::move(error));
    }
    return SaveCatalogAs(chosen.Value(), overwrite);
}

Result<None> GeneratorPresenter::DeleteActiveCatalog()
{
    if (ActiveCatalog_ == nullptr)
    {
        const Error error = MakeError(ErrorCode::InvalidInput, "No active catalog to delete.", "catalog");
        RecordFailure(error, "", "Delete failed: " + error.Message);
        return Result<None>::Failure(error);
    }
    const std::filesystem::path path = ActiveCatalogPath_;
    if (path.empty())
    {
        const Error error = MakeError(ErrorCode::InvalidInput, "Active catalog has not been saved to a file path yet.", "path");
        RecordFailure(error, "", "Delete failed: " + error.Message);
        return Result<None>::Failure(error);
    }
    if (!DeleteFile_)
    {
        const Error error = MakeError(ErrorCode::InvalidInput, "Catalog file deletion is not configured.", "delete");
        RecordFailure(error, "", "Delete failed: " + error.Message);
        return Result<None>::Failure(error);
    }

    InvalidateGenerationForExternalChange();
    auto deleted = DeleteFile_(path);
    if (!deleted.HasValue())
    {
        Error error = deleted.Error();
        RecordFailure(error, "", "Failed to delete catalog " + PathDisplay(path) + ": " + error.Message);
        return Result<None>::Failure(std::move(error));
    }

    ActiveCatalog_ = nullptr;
    ActiveCatalogPath_.clear();
    CatalogState_ = CatalogLoadState::Empty;
    ProtectionUnlocked_ = false;
    IsDirty_ = false;
    RotationDirty_ = false;
    LastError_.reset();
    StatusStringId_ = "status.noCatalog";
    AddNotification("", "Deleted catalog " + PathDisplay(path) + ".", NotificationSeverity::Info);
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::UnlockActiveCatalog()
{
    if (ActiveCatalog_ == nullptr)
    {
        return Result<None>::Failure(MakeError(ErrorCode::InvalidInput, "No active catalog to unlock.", "catalog"));
    }
    ProtectionUnlocked_ = true;
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::ProtectActiveCatalog()
{
    ProtectionUnlocked_ = false;
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::RefreshCatalogList(const std::filesystem::path& folder)
{
    auto listed = CatalogBrowser_.List(folder);
    if (!listed.HasValue())
    {
        LastError_ = listed.Error();
        return Result<None>::Failure(listed.Error());
    }
    CatalogEntries_ = std::move(listed).Value();
    CatalogBrowseFolder_ = folder;
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::SetRenderSettings(const RenderSettings& settings)
{
    Render_ = settings;
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::SetGenerationSettings(const GenerationSettings& settings)
{
    if (EffectiveReadOnly())
    {
        return Result<None>::Failure(
            MakeError(ErrorCode::InvalidInput, "Catalog is read-only; unlock before editing generation settings.", "readOnly"));
    }

    Recipe_.Settings = settings;
    if (ActiveGenerationJobId_ != 0)
    {
        Generation_ = GenerationState::Running;
        StatusStringId_ = "generation.generating";
        return Result<None>::Success();
    }
    if (settings != BaseRecipe_.Settings || Recipe_.AlgorithmVersion != BaseRecipe_.AlgorithmVersion)
    {
        Generation_ = GenerationState::Pending;
        StatusStringId_ = "status.generationPending";
    }
    else
    {
        Generation_ = GenerationState::Idle;
        StatusStringId_ = "status.ready";
    }
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::SetRotation(EulerDegrees rotation)
{
    Rotation_ = rotation;
    RotationDirty_ = (ActiveCatalog_ != nullptr && rotation != ActiveCatalog_->Metadata().Rotation);
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::SetViewportCamera(const ViewportCameraState& camera)
{
    Camera_ = camera;
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::SetUiVisible(bool visible)
{
    UiVisible_ = visible;
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::ToggleUiVisible()
{
    UiVisible_ = !UiVisible_;
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::SetApplicationSettings(const ApplicationSettings& settings)
{
    const ValidationReport report = ApplicationSettingsValidator::Validate(settings);
    if (report.HasErrors())
    {
        return Result<None>::Failure(report.Errors.front());
    }
    Settings_ = settings;
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::SetExportOptions(const ExportDefaults& options)
{
    ApplicationSettings candidate = Settings_;
    candidate.Export = options;
    const ValidationReport report = ApplicationSettingsValidator::Validate(candidate);
    if (report.HasErrors())
    {
        return Result<None>::Failure(report.Errors.front());
    }
    Settings_.Export = options;
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::Generate()
{
    if (ShutdownGenerationCalled_)
    {
        return Result<None>::Failure(MakeError(ErrorCode::InvalidInput, "Generation is shut down.", "shutdown"));
    }
    if (EffectiveReadOnly())
    {
        return Result<None>::Failure(
            MakeError(ErrorCode::InvalidInput, "Catalog is read-only; unlock before generating.", "readOnly"));
    }

    const ValidationReport report = GenerationSettingsValidator::Validate(Recipe_);
    if (report.HasErrors())
    {
        const Error error = report.Errors.front();
        StatusStringId_ = "error.invalidSettings";
        RecordFailure(error, "error.invalidSettings", "Invalid settings: " + error.Message);
        return Result<None>::Failure(error);
    }

    auto submitted = Queue_->Submit(Recipe_);
    if (!submitted.HasValue())
    {
        Error error = submitted.Error();
        if (error.Code == ErrorCode::InvalidSettings)
        {
            StatusStringId_ = "error.invalidSettings";
            RecordFailure(error, "error.invalidSettings", "Invalid settings: " + error.Message);
        }
        else
        {
            RecordFailure(error, "", "Generation failed: " + error.Message);
        }
        return Result<None>::Failure(error);
    }

    GenerationSubmitTime_ = std::chrono::steady_clock::now();
    GenerationRequestId_ = submitted.Value();
    ActiveGenerationJobId_ = submitted.Value();
    SubmittedRecipe_ = Recipe_;
    Generation_ = GenerationState::Running;
    GenerationProgress_ = 0.0;
    StatusStringId_ = "generation.generating";
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::CancelGeneration()
{
    if (ActiveGenerationJobId_ == 0)
    {
        return Result<None>::Success();
    }

    ActiveGenerationJobId_ = 0;
    Queue_->CancelCurrent();
    ApplyQuietCancelledState();
    return Result<None>::Success();
}

void GeneratorPresenter::PumpGeneration()
{
    if (ShutdownGenerationCalled_)
    {
        return;
    }
    (void)Queue_->Pump();
}

void GeneratorPresenter::ShutdownGeneration() noexcept
{
    try
    {
        ActiveGenerationJobId_ = 0;
        Generation_ = GenerationState::Idle;
        GenerationProgress_ = 0.0;
        Queue_->SetCompletionListener({});
        if (!ShutdownGenerationCalled_)
        {
            ShutdownGenerationCalled_ = true;
            Queue_->Shutdown();
        }
    }
    catch (...)
    {
    }
}

void GeneratorPresenter::ApplyQuietCancelledState()
{
    Generation_ = RestingGenerationState();
    GenerationProgress_ = 0.0;
    LastError_.reset();
    StatusStringId_ = "status.generationCancelled";
    AddNotification("status.generationCancelled", "Generation cancelled.", NotificationSeverity::Info);
}

void GeneratorPresenter::ApplyGenerationCompletion(
    GenerationJobId jobId,
    Result<std::shared_ptr<const Catalog>> outcome)
{
    if (ActiveGenerationJobId_ == 0 || jobId != ActiveGenerationJobId_ || Generation_ != GenerationState::Running)
    {
        return;
    }

    ActiveGenerationJobId_ = 0;
    if (outcome.HasError())
    {
        const Error error = outcome.Error();
        if (error.Code == ErrorCode::Cancelled)
        {
            ApplyQuietCancelledState();
            return;
        }

        Generation_ = RestingGenerationState();
        GenerationProgress_ = 0.0;
        if (error.Code == ErrorCode::InvalidSettings)
        {
            StatusStringId_ = "error.invalidSettings";
            RecordFailure(error, "error.invalidSettings", "Invalid settings: " + error.Message);
        }
        else
        {
            RecordFailure(error, "", "Generation failed: " + error.Message);
            StatusStringId_ = Generation_ == GenerationState::Pending
                ? "status.generationPending"
                : (ActiveCatalog_ != nullptr ? "status.ready" : "status.noCatalog");
        }
        return;
    }

    const std::shared_ptr<const Catalog> catalog = outcome.Value();
    if (catalog == nullptr)
    {
        Generation_ = RestingGenerationState();
        GenerationProgress_ = 0.0;
        const Error error = MakeError(ErrorCode::GenerationFailed, "Generation returned an empty catalog snapshot.", "generation");
        StatusStringId_ = "status.generationPending";
        RecordFailure(error, "", "Generation failed: " + error.Message);
        return;
    }

    const double elapsedMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - GenerationSubmitTime_).count();
    ActiveCatalog_ = catalog;
    CatalogState_ = CatalogLoadState::Ready;
    NewProceduralDraft_ = false;
    ActiveCatalogPath_.clear();
    IsDirty_ = true;
    RotationDirty_ = false;
    BaseRecipe_ = SubmittedRecipe_;
    Generation_ = RestingGenerationState();
    GenerationProgress_ = 1.0;
    LastGenerationElapsedMs_ = elapsedMs;
    LastGenerationElapsedValid_ = true;
    LastError_.reset();
    StatusStringId_ = "status.generationComplete";
    const long long roundedMs = std::max(0LL, static_cast<long long>(std::llround(elapsedMs)));
    AddNotification(
        "status.generationComplete",
        "Generated " + std::to_string(ActiveCatalog_->Size()) + " stars in " + std::to_string(roundedMs) + " ms.",
        NotificationSeverity::Success);
}

void GeneratorPresenter::InvalidateGenerationForExternalChange()
{
    const bool hadActive = ActiveGenerationJobId_ != 0;
    ActiveGenerationJobId_ = 0;
    if (hadActive)
    {
        Queue_->CancelCurrent();
    }
    Generation_ = RestingGenerationState();
    if (hadActive)
    {
        GenerationProgress_ = 0.0;
        StatusStringId_ = Generation_ == GenerationState::Pending
            ? "status.generationPending"
            : (ActiveCatalog_ != nullptr ? "status.ready" : "status.noCatalog");
    }
}

Result<None> GeneratorPresenter::LoadRecipe(const std::filesystem::path& path)
{
    if (EffectiveReadOnly())
    {
        return Result<None>::Failure(
            MakeError(ErrorCode::InvalidInput, "Catalog is read-only; unlock before loading a recipe.", "readOnly"));
    }

    auto loaded = RecipeLoader_.Load(path);
    if (!loaded.HasValue())
    {
        Error error = loaded.Error();
        if (!error.Path.has_value())
        {
            error.Path = path;
        }
        StatusStringId_ = "error.recipeLoad";
        RecordFailure(error, "error.recipeLoad", "Failed to load generation recipe " + PathDisplay(path) + ": " + error.Message);
        return Result<None>::Failure(std::move(error));
    }

    Recipe_ = loaded.Value();
    if (ActiveGenerationJobId_ != 0)
    {
        Generation_ = GenerationState::Running;
        StatusStringId_ = "generation.generating";
    }
    else
    {
        Generation_ = HasUnappliedDraftRelativeToBase()
            ? GenerationState::Pending
            : GenerationState::Idle;
        if (Generation_ == GenerationState::Pending)
        {
            StatusStringId_ = "status.generationPending";
        }
    }
    LastError_.reset();
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::LoadRecipeFromDialog()
{
    if (EffectiveReadOnly())
    {
        return Result<None>::Failure(
            MakeError(ErrorCode::InvalidInput, "Catalog is read-only; unlock before loading a recipe.", "readOnly"));
    }

    auto chosen = Dialogs_->OpenFile("Load Generation Recipe", "JSON recipe (*.json)|*.json");
    if (!chosen.HasValue())
    {
        Error error = chosen.Error();
        if (error.Code == ErrorCode::Cancelled)
        {
            return Result<None>::Failure(std::move(error));
        }
        StatusStringId_ = "error.recipeLoad";
        RecordFailure(error, "error.recipeLoad", "Failed to load generation recipe: " + error.Message);
        return Result<None>::Failure(std::move(error));
    }
    return LoadRecipe(chosen.Value());
}

Result<None> GeneratorPresenter::SaveRecipe(const std::filesystem::path& path, bool overwrite)
{
    auto saved = RecipeSaver_.Save(path, Recipe_, overwrite);
    if (!saved.HasValue())
    {
        Error error = saved.Error();
        if (!error.Path.has_value())
        {
            error.Path = path;
        }
        StatusStringId_ = "error.recipeSave";
        RecordFailure(error, "error.recipeSave", "Failed to save generation recipe " + PathDisplay(path) + ": " + error.Message);
        return Result<None>::Failure(std::move(error));
    }

    LastError_.reset();
    StatusStringId_ = "status.recipeSaved";
    AddNotification("status.recipeSaved", "Generation recipe saved to " + PathDisplay(path) + ".", NotificationSeverity::Success);
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::SaveRecipeDialog(bool overwrite)
{
    auto chosen = Dialogs_->SaveFile("Save Generation Recipe", "JSON recipe (*.json)|*.json", "recipe.json");
    if (!chosen.HasValue())
    {
        Error error = chosen.Error();
        if (error.Code == ErrorCode::Cancelled)
        {
            return Result<None>::Failure(std::move(error));
        }
        StatusStringId_ = "error.recipeSave";
        RecordFailure(error, "error.recipeSave", "Failed to save generation recipe: " + error.Message);
        return Result<None>::Failure(std::move(error));
    }
    return SaveRecipe(chosen.Value(), overwrite);
}

Result<None> GeneratorPresenter::StartExport(bool overwrite)
{
    if (Export_ == ExportJobState::Running)
    {
        return Result<None>::Failure(MakeError(ErrorCode::InvalidInput, "Export is already running.", "export"));
    }

    Error preconditionError{ErrorCode::InvalidInput, "", std::nullopt, std::nullopt};
    bool invalid = false;
    if (ActiveCatalog_ == nullptr)
    {
        preconditionError = MakeError(ErrorCode::InvalidInput, "No active catalog to export.", "catalog");
        invalid = true;
    }
    else
    {
        const ValidationReport renderReport = RenderSettingsValidator::Validate(Render_);
        if (renderReport.HasErrors())
        {
            preconditionError = renderReport.Errors.front();
            invalid = true;
        }
        else if (Settings_.Export.OutputFolder.empty())
        {
            preconditionError = MakeError(ErrorCode::InvalidInput, "Export output folder must not be empty.", "outputFolder");
            invalid = true;
        }
        else if (!IsSupportedFaceSizeValue(Settings_.Export.FaceSize))
        {
            preconditionError = MakeError(ErrorCode::InvalidInput, "Export face size must be 256, 512, 1024, 2048, or 4096.", "faceSize");
            invalid = true;
        }
        else if (Settings_.Export.Format != 0)
        {
            preconditionError = MakeError(ErrorCode::InvalidInput, "Export format must be PNG (0).", "format");
            invalid = true;
        }
    }

    if (invalid)
    {
        Export_ = ExportJobState::Error;
        StatusStringId_ = "error.exportInvalid";
        RecordFailure(preconditionError, "error.exportInvalid", "Export cannot start: " + preconditionError.Message);
        return Result<None>::Failure(std::move(preconditionError));
    }

    ExportRequest request;
    request.OutputFolder = Settings_.Export.OutputFolder;
    request.CatalogDisplayName = ActiveCatalog_->Metadata().DisplayName;
    request.SourceCatalogId = ActiveCatalog_->Id();
    request.FaceSize = Settings_.Export.FaceSize;
    request.Format = Settings_.Export.Format;
    request.IncludeRecipe = Settings_.Export.IncludeRecipe;
    request.Overwrite = overwrite;
    request.Settings = Render_;
    request.Recipe = request.IncludeRecipe ? std::optional<GenerationRecipe>{Recipe_} : std::nullopt;

    Export_ = ExportJobState::Running;
    ExportProgressCurrent_ = 0;
    ExportProgressTotal_ = 6;
    StatusStringId_ = "status.exportProgress";

    auto result = Exporter_->Export(request, [this](const ExportProgress& progress) {
        ExportProgressCurrent_ = progress.Current;
        ExportProgressTotal_ = progress.Total;
        ExportProgressFace_ = progress.Face;
        StatusStringId_ = "status.exportProgress";
    });

    if (!result.HasValue())
    {
        Error error = result.Error();
        Export_ = ExportJobState::Error;
        StatusStringId_ = "error.exportFailed";
        RecordFailure(error, "error.exportFailed", "Export failed: " + error.Message);
        return Result<None>::Failure(std::move(error));
    }

    Export_ = ExportJobState::Complete;
    LastError_.reset();
    StatusStringId_ = "status.exportComplete";
    AddNotification(
        "status.exportComplete",
        "Exported six cubemap faces to " + PathDisplay(Settings_.Export.OutputFolder) + ".",
        NotificationSeverity::Success);
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::DismissExport()
{
    Export_ = ExportJobState::Idle;
    ExportProgressCurrent_ = 0;
    ExportProgressTotal_ = 0;
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::LoadSettings(const std::filesystem::path& path)
{
    auto loaded = SettingsLoader_.Load(path);
    if (!loaded.HasValue())
    {
        Error error = loaded.Error();
        if (!error.Path.has_value())
        {
            error.Path = path;
        }
        StatusStringId_ = "error.settings";
        RecordFailure(error, "error.settings", "Settings could not be read or saved: " + error.Message);
        return Result<None>::Failure(std::move(error));
    }

    Settings_ = loaded.Value();
    LastError_.reset();
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::SaveSettings(const std::filesystem::path& path, bool overwrite)
{
    auto saved = SettingsSaver_.Save(path, Settings_, overwrite);
    if (!saved.HasValue())
    {
        Error error = saved.Error();
        if (!error.Path.has_value())
        {
            error.Path = path;
        }
        StatusStringId_ = "error.settings";
        RecordFailure(error, "error.settings", "Settings could not be read or saved: " + error.Message);
        return Result<None>::Failure(std::move(error));
    }
    LastError_.reset();
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::RestoreSession(const std::filesystem::path& path)
{
    InvalidateGenerationForExternalChange();
    auto loaded = SessionLoader_.Load(path);
    if (!loaded.HasValue())
    {
        Error error = loaded.Error();
        if (!error.Path.has_value())
        {
            error.Path = path;
        }
        RecordFailure(error, "", "Failed to restore session " + PathDisplay(path) + ": " + error.Message);
        return Result<None>::Failure(std::move(error));
    }

    const SessionState session = loaded.Value();
    std::shared_ptr<const Catalog> restoredCatalog;
    if (!session.ActiveCatalogPath.empty())
    {
        auto catalogResult = CatalogLoader_.Load(session.ActiveCatalogPath);
        if (!catalogResult.HasValue())
        {
            Error error = catalogResult.Error();
            RecordFailure(error, "", "Failed to restore active catalog " + PathDisplay(session.ActiveCatalogPath) + ": " + error.Message);
            return Result<None>::Failure(std::move(error));
        }
        restoredCatalog = std::move(catalogResult).Value();
    }

    Camera_ = session.ViewportCamera;
    ActiveCatalogPath_ = session.ActiveCatalogPath;
    Rotation_ = session.Rotation;
    Render_ = session.Render;
    Recipe_ = session.Recipe;
    BaseRecipe_ = session.Recipe;
    Generation_ = GenerationState::Idle;
    ProtectionUnlocked_ = false;
    NewProceduralDraft_ = false;
    IsDirty_ = false;
    RotationDirty_ = false;
    LastError_.reset();

    if (restoredCatalog != nullptr)
    {
        ActiveCatalog_ = restoredCatalog;
        CatalogState_ = CatalogLoadState::Ready;
        StatusStringId_ = "status.ready";
    }
    else
    {
        ActiveCatalog_ = nullptr;
        CatalogState_ = CatalogLoadState::Empty;
        StatusStringId_ = "status.noCatalog";
    }
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::SaveSession(const std::filesystem::path& path, bool overwrite)
{
    SessionState session;
    session.SchemaVersion = 1;
    session.AlgorithmVersion = Recipe_.AlgorithmVersion;
    session.ViewportCamera = Camera_;
    session.ActiveCatalogPath = ActiveCatalogPath_;
    session.Rotation = Rotation_;
    session.Render = Render_;
    session.Recipe = Recipe_;

    auto saved = SessionSaver_.Save(path, session, overwrite);
    if (!saved.HasValue())
    {
        Error error = saved.Error();
        if (!error.Path.has_value())
        {
            error.Path = path;
        }
        RecordFailure(error, "", "Failed to save session " + PathDisplay(path) + ": " + error.Message);
        return Result<None>::Failure(std::move(error));
    }

    LastError_.reset();
    AddNotification("", "Session saved to " + PathDisplay(path) + ".", NotificationSeverity::Success);
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::DismissError()
{
    LastError_.reset();
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::ClearNotifications()
{
    Notifications_.clear();
    return Result<None>::Success();
}

Result<None> GeneratorPresenter::DismissNotification(std::size_t index)
{
    if (index >= Notifications_.size())
    {
        return Result<None>::Failure(MakeError(ErrorCode::InvalidInput, "Notification index is out of range.", "index"));
    }
    Notifications_.erase(Notifications_.begin() + static_cast<std::ptrdiff_t>(index));
    return Result<None>::Success();
}
} // namespace TheStars
