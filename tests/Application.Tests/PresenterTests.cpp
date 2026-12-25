#include "Application/Export/ExportCoordinator.h"
#include "Application/Export/ICubemapRenderer.h"
#include "Application/Export/IImageEncoder.h"
#include "Application/Generator/GeneratorPresenter.h"
#include "Application/Generator/GeneratorStateView.h"
#include "Application/Generator/GeneratorViewState.h"
#include "Application/Generator/IFileDialog.h"
#include "Application/Generation/IGenerationExecutor.h"

#include "TheStars/Core/Color.h"
#include "TheStars/Core/Error.h"
#include "TheStars/Core/GenerationSettingsValidator.h"
#include "TheStars/Core/Image.h"
#include "TheStars/Core/MathTypes.h"
#include "TheStars/Core/ProceduralCatalogGenerator.h"
#include "TheStars/Core/StarRecord.h"

#include <algorithm>
#include <deque>
#include <filesystem>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
using namespace TheStars;

static_assert(!std::is_copy_constructible_v<GeneratorPresenter>);
static_assert(!std::is_move_constructible_v<GeneratorPresenter>);

int Failures = 0;
int Checks = 0;

void Check(bool condition, const std::string& message)
{
    ++Checks;
    if (!condition)
    {
        ++Failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

StarRecord MakeStar(std::uint64_t id, bool hero = false)
{
    StarRecord star;
    star.Id = SourceRecordId{CatalogOrigin::Procedural, id};
    star.DistancePc = 12.0F;
    star.SpectralType = SpectralType::G;
    star.Flags = hero ? StarFlags::Hero : StarFlags::None;
    star.Direction = Vector3{0.0F, 1.0F, 0.0F};
    star.ApparentMagnitude = hero ? 2.0F : 5.0F;
    star.Color = Color3{1.0F, 0.95F, 0.9F};
    star.TemperatureK = 5800.0F;
    return star;
}

Catalog MakeCatalog(const std::string& name, bool readOnly, int seed = 1, CatalogOrigin origin = CatalogOrigin::Procedural)
{
    CatalogMetadata meta;
    meta.DisplayName = name;
    meta.Origin = origin;
    meta.ReadOnly = readOnly;
    meta.GenerationSeed = seed;
    meta.HeroCount = 1;
    std::vector<StarRecord> stars{MakeStar(101, true), MakeStar(102, false), MakeStar(103, false)};
    stars[0].Id.Origin = origin;
    stars[1].Id.Origin = origin;
    stars[2].Id.Origin = origin;
    return Catalog{CatalogId{0, 0}, meta, std::move(stars), std::nullopt};
}

class FakeCatalogRepository final : public ICatalogRepository
{
public:
    Result<Catalog> Load(const std::filesystem::path& path) const override
    {
        ++LoadCalls;
        auto errIt = LoadErrors.find(path.generic_string());
        if (errIt != LoadErrors.end())
        {
            return Result<Catalog>::Failure(errIt->second);
        }
        auto it = Stored.find(path.generic_string());
        if (it == Stored.end())
        {
            return Result<Catalog>::Failure(Error{ErrorCode::FileReadFailed, "File not found", path});
        }
        return Result<Catalog>::Success(it->second);
    }

    Result<None> Save(const std::filesystem::path& path, const Catalog& catalog, bool overwrite) const override
    {
        SaveCalls.push_back({path, catalog, overwrite});
        if (SaveFailure.has_value())
        {
            return Result<None>::Failure(*SaveFailure);
        }
        if (!overwrite && Stored.find(path.generic_string()) != Stored.end())
        {
            return Result<None>::Failure(Error{ErrorCode::FileWriteFailed, "File exists", path, std::string("overwrite")});
        }
        Stored[path.generic_string()] = catalog;
        return Result<None>::Success();
    }

    Result<CatalogMetadata> ReadMetadata(const std::filesystem::path& path) const override
    {
        auto loaded = Load(path);
        if (!loaded.HasValue())
        {
            return Result<CatalogMetadata>::Failure(loaded.Error());
        }
        return Result<CatalogMetadata>::Success(loaded.Value().Metadata());
    }

    Result<std::vector<CatalogMetadataEntry>> Enumerate(const std::filesystem::path& folder) const override
    {
        if (EnumerateFailure.has_value())
        {
            return Result<std::vector<CatalogMetadataEntry>>::Failure(*EnumerateFailure);
        }
        auto it = Entries.find(folder.generic_string());
        return Result<std::vector<CatalogMetadataEntry>>::Success(
            it != Entries.end() ? it->second : std::vector<CatalogMetadataEntry>{});
    }

    struct SaveRecord
    {
        std::filesystem::path Path;
        Catalog Value;
        bool Overwrite = false;
    };

    mutable std::map<std::string, Catalog> Stored;
    mutable std::map<std::string, Error> LoadErrors;
    mutable std::vector<SaveRecord> SaveCalls;
    mutable std::map<std::string, std::vector<CatalogMetadataEntry>> Entries;
    std::optional<Error> SaveFailure;
    std::optional<Error> EnumerateFailure;
    mutable int LoadCalls = 0;
};

class FakeRecipeRepository final : public IRecipeRepository
{
public:
    Result<GenerationRecipe> Load(const std::filesystem::path& path) const override
    {
        auto errIt = LoadErrors.find(path.generic_string());
        if (errIt != LoadErrors.end())
        {
            return Result<GenerationRecipe>::Failure(errIt->second);
        }
        auto it = Stored.find(path.generic_string());
        if (it == Stored.end())
        {
            return Result<GenerationRecipe>::Failure(Error{ErrorCode::FileReadFailed, "Recipe missing", path});
        }
        return Result<GenerationRecipe>::Success(it->second);
    }

    Result<None> Save(const std::filesystem::path& path, const GenerationRecipe& recipe, bool overwrite) const override
    {
        ++SaveCalls;
        LastSavedOverwrite = overwrite;
        if (SaveFailure.has_value())
        {
            return Result<None>::Failure(*SaveFailure);
        }
        if (!overwrite && Stored.find(path.generic_string()) != Stored.end())
        {
            return Result<None>::Failure(Error{ErrorCode::FileWriteFailed, "Recipe exists", path, std::string("overwrite")});
        }
        Stored[path.generic_string()] = recipe;
        return Result<None>::Success();
    }

    mutable std::map<std::string, GenerationRecipe> Stored;
    std::map<std::string, Error> LoadErrors;
    std::optional<Error> SaveFailure;
    mutable int SaveCalls = 0;
    mutable bool LastSavedOverwrite = false;
};

class FakeSettingsRepository final : public ISettingsRepository
{
public:
    Result<ApplicationSettings> Load(const std::filesystem::path& path) const override
    {
        LoadPaths.push_back(path);
        if (LoadFailure.has_value())
        {
            return Result<ApplicationSettings>::Failure(*LoadFailure);
        }
        return Result<ApplicationSettings>::Success(Stored);
    }

    Result<None> Save(const std::filesystem::path&, const ApplicationSettings& settings, bool overwrite) const override
    {
        ++SaveCalls;
        LastOverwrite = overwrite;
        if (SaveFailure.has_value())
        {
            return Result<None>::Failure(*SaveFailure);
        }
        Stored = settings;
        return Result<None>::Success();
    }

    mutable std::vector<std::filesystem::path> LoadPaths;
    mutable ApplicationSettings Stored{};
    std::optional<Error> LoadFailure;
    std::optional<Error> SaveFailure;
    mutable int SaveCalls = 0;
    mutable bool LastOverwrite = true;
};

class FakeSessionRepository final : public ISessionRepository
{
public:
    Result<SessionState> Load(const std::filesystem::path& path) const override
    {
        LoadPaths.push_back(path);
        if (LoadFailure.has_value())
        {
            return Result<SessionState>::Failure(*LoadFailure);
        }
        return Result<SessionState>::Success(Stored);
    }

    Result<None> Save(const std::filesystem::path&, const SessionState& session, bool overwrite) const override
    {
        ++SaveCalls;
        LastOverwrite = overwrite;
        if (SaveFailure.has_value())
        {
            return Result<None>::Failure(*SaveFailure);
        }
        Stored = session;
        return Result<None>::Success();
    }

    mutable std::vector<std::filesystem::path> LoadPaths;
    mutable SessionState Stored{};
    std::optional<Error> LoadFailure;
    std::optional<Error> SaveFailure;
    mutable int SaveCalls = 0;
    mutable bool LastOverwrite = true;
};

class FakeDialog final : public IFileDialog
{
public:
    Result<std::filesystem::path> OpenFile(const std::string& title, const std::string& filter) const override
    {
        OpenTitles.push_back(title);
        OpenFilters.push_back(filter);
        return NextOpen.empty()
            ? Result<std::filesystem::path>::Failure(Error{ErrorCode::Cancelled, "Dialog cancelled"})
            : PopFront(NextOpen);
    }

    Result<std::filesystem::path> SaveFile(
        const std::string& title,
        const std::string& filter,
        const std::string& suggestedName) const override
    {
        SaveTitles.push_back(title);
        SaveFilters.push_back(filter);
        SuggestedNames.push_back(suggestedName);
        return NextSave.empty()
            ? Result<std::filesystem::path>::Failure(Error{ErrorCode::Cancelled, "Dialog cancelled"})
            : PopFront(NextSave);
    }

    Result<std::filesystem::path> ChooseFolder(const std::string&) const override
    {
        return NextFolder.empty()
            ? Result<std::filesystem::path>::Failure(Error{ErrorCode::Cancelled, "Dialog cancelled"})
            : PopFront(NextFolder);
    }

    static Result<std::filesystem::path> PopFront(std::deque<Result<std::filesystem::path>>& queue)
    {
        Result<std::filesystem::path> next = std::move(queue.front());
        queue.pop_front();
        return next;
    }

    mutable std::deque<Result<std::filesystem::path>> NextOpen;
    mutable std::deque<Result<std::filesystem::path>> NextSave;
    mutable std::deque<Result<std::filesystem::path>> NextFolder;
    mutable std::vector<std::string> OpenTitles;
    mutable std::vector<std::string> OpenFilters;
    mutable std::vector<std::string> SaveTitles;
    mutable std::vector<std::string> SaveFilters;
    mutable std::vector<std::string> SuggestedNames;
};

class FakeCubemapRenderer final : public ICubemapRenderer
{
public:
    Result<ImagePixels> RenderFace(CubemapFace face, std::uint32_t size, const RenderSettings& settings) const override
    {
        LastSettings = settings;
        LastFace = face;
        ++TotalRenderCalls;
        const int callIndex = RenderCalls;
        ++RenderCalls;
        if (FailAtCallIndex >= 0 && callIndex == FailAtCallIndex)
        {
            return Result<ImagePixels>::Failure(Error{ErrorCode::RenderInitializationFailed, "Injected face render failure"});
        }
        ImagePixels pixels;
        pixels.Width = size;
        pixels.Height = size;
        pixels.Pixels.assign(static_cast<std::size_t>(size) * size * 4U, 1.0F);
        return Result<ImagePixels>::Success(std::move(pixels));
    }

    mutable int RenderCalls = 0;
    mutable int TotalRenderCalls = 0;
    mutable int FailAtCallIndex = -1;
    mutable RenderSettings LastSettings{};
    mutable CubemapFace LastFace = CubemapFace::PositiveX;
};

class FakeImageEncoder final : public IImageEncoder
{
public:
    Result<None> EncodePng(const std::filesystem::path& path, const ImagePixels& image, bool overwrite) const override
    {
        ++Calls;
        LastPath = path;
        LastWidth = image.Width;
        LastHeight = image.Height;
        LastOverwrite = overwrite;
        if (FailEncode)
        {
            return Result<None>::Failure(Error{ErrorCode::FileWriteFailed, "Injected PNG encode failure", path});
        }
        return Result<None>::Success();
    }

    mutable int Calls = 0;
    mutable bool FailEncode = false;
    mutable bool LastOverwrite = false;
    mutable std::uint32_t LastWidth = 0;
    mutable std::uint32_t LastHeight = 0;
    mutable std::filesystem::path LastPath;
};

Catalog MakeGeneratedFromRecipe(const GenerationRecipe& recipe)
{
    CatalogMetadata meta;
    meta.DisplayName = "Procedural Sky";
    meta.Origin = CatalogOrigin::Procedural;
    meta.ReadOnly = false;
    meta.GenerationSeed = recipe.Settings.Seed;
    const std::size_t count = static_cast<std::size_t>(recipe.Settings.Count);
    std::vector<StarRecord> stars;
    stars.reserve(count);
    const std::size_t heroes = static_cast<std::size_t>(recipe.Settings.HeroCount);
    for (std::size_t i = 0; i < count; ++i)
    {
        stars.push_back(MakeStar(static_cast<std::uint64_t>(i + 1), i < heroes));
    }
    meta.HeroCount = static_cast<std::uint32_t>(heroes);
    return Catalog{CatalogId{0, 0}, std::move(meta), std::move(stars), static_cast<std::uint32_t>(recipe.AlgorithmVersion)};
}

class FakePresenterExecutor final : public IGenerationExecutor
{
public:
    struct StartedJob
    {
        GenerationJobId Id = 0;
        GenerationRecipe Recipe{};
        GenerationCompletionCallback Callback;
    };

    Result<None> Start(
        GenerationJobId jobId,
        const GenerationRecipe& recipe,
        GenerationCompletionCallback completion) override
    {
        if (Shutdown_)
        {
            return Result<None>::Failure(Error{ErrorCode::InvalidInput, "Fake executor shut down", std::nullopt, std::string("shutdown")});
        }
        if (RejectNextStart_)
        {
            RejectNextStart_ = false;
            return Result<None>::Failure(Error{ErrorCode::GenerationFailed, "Injected Start rejection", std::nullopt, std::string("generation")});
        }
        Jobs.insert_or_assign(jobId, StartedJob{jobId, recipe, std::move(completion)});
        StartIds.push_back(jobId);
        LastStartedRecipe = recipe;
        ++StartCount;
        return Result<None>::Success();
    }

    void Cancel(GenerationJobId jobId) noexcept override
    {
        try
        {
            CancelledIds.push_back(jobId);
        }
        catch (...)
        {
        }
    }

    void Shutdown() noexcept override
    {
        if (!Shutdown_)
        {
            Shutdown_ = true;
            ++ShutdownCalls;
        }
    }

    bool Deliver(GenerationJobId jobId, Result<Catalog> outcome)
    {
        const auto it = Jobs.find(jobId);
        if (it == Jobs.end() || !it->second.Callback)
        {
            return false;
        }
        GenerationCompletionCallback callback = it->second.Callback;
        GenerationRecipe recipe = it->second.Recipe;
        callback(GenerationCompletion{jobId, std::move(recipe), std::move(outcome)});
        return true;
    }

    bool DeliverFromWorkerThread(GenerationJobId jobId, Result<Catalog> outcome)
    {
        bool delivered = false;
        std::thread worker([&]() { delivered = Deliver(jobId, std::move(outcome)); });
        worker.join();
        return delivered;
    }

    std::map<GenerationJobId, StartedJob> Jobs;
    std::vector<GenerationJobId> StartIds;
    std::vector<GenerationJobId> CancelledIds;
    GenerationRecipe LastStartedRecipe{};
    int StartCount = 0;
    int ShutdownCalls = 0;
    bool Shutdown_ = false;
    bool RejectNextStart_ = false;
};

struct Harness
{
    FakeCatalogRepository Catalogs;
    FakeRecipeRepository Recipes;
    FakeSettingsRepository SettingsRepo;
    FakeSessionRepository Sessions;
    FakeDialog Dialogs;
    FakeCubemapRenderer CubeRenderer;
    FakeImageEncoder Encoder;
    CatalogPublisher Publisher;
    ExportCoordinator Exporter;
    GeneratorStateView StateView;
    FakePresenterExecutor Executor;
    GenerationJobQueue Queue;

    bool FailDelete = false;

    Harness()
        : Exporter(CubeRenderer, Encoder, Recipes),
          Queue(Executor, Publisher)
    {
    }

    std::unique_ptr<GeneratorPresenter> MakePresenter()
    {
        GeneratorPresenterDependencies deps{
            Catalogs,
            Recipes,
            SettingsRepo,
            Sessions,
            Publisher,
            Exporter,
            Dialogs,
            [this](const std::filesystem::path& path) -> Result<None> {
                if (FailDelete)
                {
                    return Result<None>::Failure(Error{ErrorCode::FileWriteFailed, "Delete failed", path});
                }
                Catalogs.Stored.erase(path.generic_string());
                return Result<None>::Success();
            },
            Queue};
        return std::make_unique<GeneratorPresenter>(std::move(deps));
    }
};

GenerationRecipe RecipeWithSeedCount(int seed, int count)
{
    GenerationRecipe recipe;
    recipe.Settings.Seed = seed;
    recipe.Settings.Count = count;
    recipe.Settings.HeroCount = 16;
    return recipe;
}

Error CancelledGenerationError()
{
    return Error{ErrorCode::Cancelled, "Generation cancelled.", std::nullopt, std::string("generation")};
}

GenerationSettings SmallValidSettings()
{
    GenerationSettings settings = GenerationRecipe{}.Settings;
    settings.Count = 64;
    settings.HeroCount = 16;
    return settings;
}
} // namespace

int main()
{
    const std::filesystem::path dir = std::filesystem::path("mem");

    // Initial view projection, purity, and load transitions
    {
        Harness h;
        auto p = h.MakePresenter();
        GeneratorViewState v0 = h.StateView.Project(*p);
        Check(v0.CatalogState == CatalogLoadState::Empty && v0.Generation == GenerationState::Idle &&
                  v0.Export == ExportJobState::Idle && v0.ActiveCatalog == nullptr && v0.StatusStringId == "status.noCatalog" &&
                  v0.UiVisible && v0.Notifications.empty() && !v0.LastError.has_value(),
              "Initial view state has Empty/Idle/Idle, no active catalog, default UI visible");
        Check(h.StateView.Project(*p) == v0, "Repeated GeneratorStateView::Project calls are deterministic and equal");
        Check(!v0.LastGenerationElapsedValid && v0.LastGenerationElapsedMs == 0.0,
              "Fresh session projects invalid CPU generation latency before any completed generation");
        Check(p->Publisher().Snapshot() == nullptr, "Initial CatalogPublisher snapshot is null");
        Check(v0.Render.SizeMode == StarSizeMode::Legacy && v0.Render.LegacyPixelSigma == 0.5F &&
                  v0.Camera.VerticalFovDegrees == 60.0F,
              "Fresh presenter view projects Legacy 0.5 px default and initial 60 degree camera FOV");

        const std::filesystem::path skyPath = dir / "real_sky.bin";
        h.Catalogs.Stored[skyPath.generic_string()] = MakeCatalog("HYG Real Sky", true, 42, CatalogOrigin::Hyg);
        Check(p->LoadCatalog(skyPath).HasValue(), "LoadCatalog valid read-only sky succeeds");
        v0 = h.StateView.Project(*p);
        Check(v0.CatalogState == CatalogLoadState::Ready && v0.ActiveCatalog != nullptr && v0.ActiveStarCount == 3 &&
                  v0.ActiveHeroCount == 1 && v0.ActiveDisplayName == "HYG Real Sky" && v0.ActiveCatalogPath == skyPath &&
                  !v0.IsDirty && v0.ReadOnly && !v0.CanGenerate,
              "LoadCatalog publishes snapshot through publisher and view reflects read-only metadata");
        Check(p->Publisher().Snapshot() == v0.ActiveCatalog, "CatalogPublisher holds exact same published snapshot pointer as view ActiveCatalog");
        Check(v0.ActiveCatalog->Id().High != 0 || v0.ActiveCatalog->Id().Low != 0, "Publisher assigned nonzero ID to loaded catalog");
        Check(!v0.Notifications.empty() && v0.Notifications.back().StringId == "status.catalogLoaded" &&
                  v0.Notifications.back().Text == "Loaded HYG Real Sky (3 stars).",
              "Load success adds exact status.catalogLoaded notification text");

        const auto beforeFailedLoad = v0;
        Check(!p->LoadCatalog(dir / "missing.bin").HasValue(), "LoadCatalog missing path returns failure");
        v0 = h.StateView.Project(*p);
        Check(v0.CatalogState == CatalogLoadState::Error, "Load failure transitions Loading -> CatalogState::Error");
        Check(v0.ActiveCatalog == beforeFailedLoad.ActiveCatalog && p->Publisher().Snapshot() == beforeFailedLoad.ActiveCatalog,
              "Load failure preserves previous active catalog and publisher snapshot");
        Check(v0.ActiveCatalogPath == skyPath && v0.LastError.has_value() &&
                  v0.LastError->Code == ErrorCode::FileReadFailed && !v0.Notifications.empty() &&
                  v0.Notifications.back().StringId == "error.catalogLoad",
              "Load failure records actionable LastError and error.catalogLoad notification");
        Check(p->DismissError().HasValue() && h.StateView.Project(*p).LastError == std::nullopt &&
                  !h.StateView.Project(*p).Notifications.empty(),
              "DismissError clears LastError while notifications remain until dismissed");
        const std::size_t countBeforeOneDismiss = h.StateView.Project(*p).Notifications.size();
        Check(p->DismissNotification(0).HasValue() &&
                  h.StateView.Project(*p).Notifications.size() == countBeforeOneDismiss - 1,
              "DismissNotification(index) removes exactly one entry");
        Check(!p->DismissNotification(9999).HasValue(), "Out-of-range DismissNotification returns failure without mutating list");
        Check(p->ClearNotifications().HasValue() && h.StateView.Project(*p).Notifications.empty(),
              "ClearNotifications empties notification list");

        Check(p->LoadCatalog(skyPath).HasValue(), "Retry LoadCatalog from Error state succeeds");
        Check(h.StateView.Project(*p).CatalogState == CatalogLoadState::Ready, "Error -> Loading -> Ready recovery");
    }

    // Read-only protection, unlock/protect, save/save-as/delete guards
    {
        Harness h;
        auto p = h.MakePresenter();
        const std::filesystem::path roPath = dir / "readonly.bin";
        h.Catalogs.Stored[roPath.generic_string()] = MakeCatalog("Protected Sky", true);
        p->LoadCatalog(roPath);

        GenerationSettings edited = SmallValidSettings();
        const auto notificationsBefore = h.StateView.Project(*p).Notifications.size();
        auto editResult = p->SetGenerationSettings(edited);
        Check(!editResult.HasValue() && editResult.Error().Field == std::optional<std::string>{"readOnly"},
              "SetGenerationSettings on protected catalog returns InvalidInput/readOnly failure");
        Check(h.StateView.Project(*p).Recipe == GenerationRecipe{} && h.StateView.Project(*p).Generation == GenerationState::Idle,
              "Protected generation edit leaves Recipe and Generation state unchanged");
        Check(h.StateView.Project(*p).Notifications.size() == notificationsBefore, "Protected generation edit adds no notification spam");
        Check(!p->Generate().HasValue() && h.Executor.StartCount == 0, "Generate on protected catalog rejected without calling generator");
        Check(!p->LoadRecipe(dir / "recipe.json").HasValue(), "LoadRecipe on protected catalog rejected");
        Check(h.Dialogs.OpenTitles.empty(), "Protected LoadRecipe rejected without opening dialog");

        RenderSettings render = h.StateView.Project(*p).Render;
        render.Exposure = 4.0F;
        Check(p->SetRenderSettings(render).HasValue() && h.StateView.Project(*p).Render.Exposure == 4.0F,
              "SetRenderSettings allowed on read-only catalog");

        Check(!p->SaveActiveCatalog(true).HasValue() && h.Catalogs.SaveCalls.empty(),
              "SaveActiveCatalog on protected catalog rejected before repository write");
        const std::filesystem::path copyPath = dir / "protected_copy.bin";
        Check(p->SaveCatalogAs(copyPath, false).HasValue(), "SaveCatalogAs to a new path allowed for read-only catalog copy");
        Check(p->ProtectActiveCatalog().HasValue() && h.StateView.Project(*p).ReadOnly,
              "ProtectActiveCatalog keeps effective read-only true");
        Check(p->UnlockActiveCatalog().HasValue() && !h.StateView.Project(*p).ReadOnly &&
                  h.StateView.Project(*p).ProtectionUnlocked,
              "UnlockActiveCatalog disables effective read-only protection");
        Check(p->SaveActiveCatalog(true).HasValue() && !h.Catalogs.SaveCalls.empty() &&
                  h.Catalogs.SaveCalls.back().Path == copyPath,
              "SaveActiveCatalog succeeds after unlock and writes to ActiveCatalogPath");

        Check(p->RefreshCatalogList(dir / "catalogs").HasValue(), "RefreshCatalogList on empty folder returns success");
        h.Catalogs.Entries[dir.generic_string()] = {
            CatalogMetadataEntry{dir / "z.bin", MakeCatalog("Z", false).Metadata()},
            CatalogMetadataEntry{dir / "a.bin", MakeCatalog("A", false).Metadata()}};
        Check(p->RefreshCatalogList(dir).HasValue(), "RefreshCatalogList succeeds for populated folder");
        auto viewAfterBrowse = h.StateView.Project(*p);
        Check(viewAfterBrowse.CatalogEntries.size() == 2 &&
                  viewAfterBrowse.CatalogEntries[0].Path == dir / "a.bin" &&
                  viewAfterBrowse.CatalogBrowseFolder == dir,
              "CatalogBrowser entries exposed in view state path-sorted by real CatalogBrowser");
        h.Catalogs.EnumerateFailure = Error{ErrorCode::FileReadFailed, "Folder unreadable"};
        Check(!p->RefreshCatalogList(dir).HasValue() && h.StateView.Project(*p).CatalogEntries.size() == 2,
              "Failed RefreshCatalogList preserves previous entries");

        // Delete failures preserve catalog; success clears presenter active catalog
        Check(p->DeleteActiveCatalog().HasValue(), "DeleteActiveCatalog removes saved file via injected callback");
        Check(h.StateView.Project(*p).ActiveCatalog == nullptr && h.StateView.Project(*p).CatalogState == CatalogLoadState::Empty &&
                  h.Catalogs.Stored.find(copyPath.generic_string()) == h.Catalogs.Stored.end(),
              "Successful delete clears presenter active catalog and removes stored file");
        h.Catalogs.Stored[roPath.generic_string()] = MakeCatalog("Protected Sky", true);
        p->LoadCatalog(roPath);
        h.FailDelete = true;
        Check(!p->DeleteActiveCatalog().HasValue() && h.StateView.Project(*p).ActiveCatalog != nullptr &&
                  h.Catalogs.Stored.find(roPath.generic_string()) != h.Catalogs.Stored.end(),
              "Failed delete preserves previous active catalog and file entry");
    }

    // New procedural sky per C33-D1 MODIFY ruling and Generate transitions
    {
        Harness h;
        auto p = h.MakePresenter();
        const std::filesystem::path skyPath = dir / "real_sky.bin";
        h.Catalogs.Stored[skyPath.generic_string()] = MakeCatalog("Real Sky", true, 7, CatalogOrigin::Hyg);
        p->LoadCatalog(skyPath);
        const std::shared_ptr<const Catalog> visibleBefore = h.StateView.Project(*p).ActiveCatalog;

        Check(p->NewProceduralSky().HasValue(), "NewProceduralSky action succeeds");
        const auto afterNew = h.StateView.Project(*p);
        Check(afterNew.ActiveCatalog == visibleBefore && h.Publisher.Snapshot() == visibleBefore &&
                  afterNew.CatalogState == CatalogLoadState::Ready,
              "C33-D1 MODIFY: NewProceduralSky preserves presenter and publisher visible catalog until Generate");
        Check(afterNew.Recipe == GenerationRecipe{} && afterNew.Rotation == EulerDegrees{0.0F, 0.0F, 0.0F} &&
                  afterNew.ActiveCatalogPath.empty() && !afterNew.ProtectionUnlocked && !afterNew.ReadOnly &&
                  afterNew.Generation == GenerationState::Pending && afterNew.GenerationPending &&
                  afterNew.CanGenerate,
              "NewProceduralSky resets defaults, path, protection and marks generation Pending with read-only disabled");

        // Edit generation settings -> Pending; revert to base -> Idle
        GenerationSettings defaultSettings = GenerationRecipe{}.Settings;
        GenerationSettings custom = defaultSettings;
        custom.Count = 128;
        custom.HeroCount = 32;
        Check(p->SetGenerationSettings(custom).HasValue(), "SetGenerationSettings on new procedural draft succeeds");
        Check(h.StateView.Project(*p).Generation == GenerationState::Pending &&
                  h.StateView.Project(*p).Recipe.Settings.Count == 128 &&
                  h.StateView.Project(*p).ActiveCatalog == visibleBefore,
              "Generation settings edit marks Pending without changing visible catalog");
        Check(p->SetGenerationSettings(defaultSettings).HasValue() &&
                  h.StateView.Project(*p).Generation == GenerationState::Idle &&
                  !h.StateView.Project(*p).GenerationPending,
              "Returning generation settings to base recipe transitions Pending -> Idle");

        // Invalid draft settings retained for UI display, Generate guarded
        GenerationSettings invalidSettings = custom;
        invalidSettings.Count = 0;
        p->SetGenerationSettings(invalidSettings);
        auto invalidView = h.StateView.Project(*p);
        Check(invalidView.Generation == GenerationState::Pending && !invalidView.RecipeValid &&
                  !invalidView.CanGenerate && invalidView.Recipe.Settings.Count == 0,
              "Invalid draft settings stored so UI can mark invalid and CanGenerate=false");
        auto genFailInvalid = p->Generate();
        Check(!genFailInvalid.HasValue() && genFailInvalid.Error().Code == ErrorCode::InvalidSettings &&
                  h.Executor.StartCount == 0 && h.StateView.Project(*p).Generation == GenerationState::Pending &&
                  h.StateView.Project(*p).ActiveCatalog == visibleBefore && h.StateView.Project(*p).LastError.has_value(),
              "Generate with invalid draft fails InvalidSettings without submitting or losing active catalog");
        Check(h.StateView.Project(*p).LastError->Field == std::optional<std::string>{"generation.count"} &&
                  h.StateView.Project(*p).StatusStringId == "error.invalidSettings",
              "Invalid recipe error preserves C06 field and error.invalidSettings status");

        // Valid pending Generate -> Running on submit -> Pump applies published success -> Idle
        p->SetGenerationSettings(custom);
        const std::uint64_t reqBefore = h.StateView.Project(*p).GenerationRequestId;
        Check(p->Generate().HasValue(), "Generate with valid pending settings submits successfully");
        const GenerationJobId firstJobId = h.Executor.StartIds.back();
        auto runningGen = h.StateView.Project(*p);
        Check(h.Executor.StartCount == 1 && h.Executor.LastStartedRecipe.Settings.Count == 128 &&
                  h.Executor.LastStartedRecipe.Settings.HeroCount == 32,
              "Queue Submit called executor Start once with complete draft recipe snapshot");
        Check(runningGen.Generation == GenerationState::Running && runningGen.ActiveCatalog == visibleBefore &&
                  h.Publisher.Snapshot() == visibleBefore && runningGen.GenerationRequestId == firstJobId &&
                  firstJobId == reqBefore + 1 && runningGen.StatusStringId == "generation.generating" &&
                  runningGen.GenerationProgress == 0.0 && runningGen.CanGenerate && runningGen.CanCancel,
              "Generate returns Running immediately after submit while active catalog and publisher stay on prior sky");
        Check(h.Executor.Deliver(firstJobId, Result<Catalog>::Success(MakeGeneratedFromRecipe(h.Executor.Jobs.at(firstJobId).Recipe))) &&
                  h.StateView.Project(*p).ActiveCatalog == visibleBefore && h.StateView.Project(*p).Generation == GenerationState::Running,
              "Worker completion callback before Pump only buffers in queue and does not mutate presenter/publisher");
        p->PumpGeneration();
        auto afterGen = h.StateView.Project(*p);
        Check(afterGen.Generation == GenerationState::Idle && afterGen.CatalogState == CatalogLoadState::Ready &&
                  afterGen.ActiveCatalog != visibleBefore && h.Publisher.Snapshot() == afterGen.ActiveCatalog &&
                  afterGen.ActiveStarCount == 128 && afterGen.ActiveHeroCount == 32 &&
                  afterGen.GenerationRequestId == firstJobId && afterGen.IsDirty && afterGen.ActiveCatalogPath.empty(),
              "Pump applies newest success snapshot, clears save path, marks dirty and returns Running->Idle");
        Check(afterGen.GenerationProgress == 1.0 && afterGen.LastGenerationElapsedValid &&
                  afterGen.LastGenerationElapsedMs >= 0.0 &&
                  !afterGen.LastError.has_value() && !afterGen.CanCancel && afterGen.StatusStringId == "status.generationComplete" &&
                  afterGen.Notifications.back().StringId == "status.generationComplete" &&
                  afterGen.Notifications.back().Text.rfind("Generated 128 stars in ", 0) == 0,
              "Generate success records progress 1, elapsed ms and exact status.generationComplete prefix");

        // Save generated catalog -> dirty cleared
        const std::filesystem::path generatedSave = dir / "generated.bin";
        Check(p->SaveCatalogAs(generatedSave, false).HasValue() && !h.StateView.Project(*p).IsDirty &&
                  h.StateView.Project(*p).ActiveCatalogPath == generatedSave,
              "SaveCatalogAs of generated catalog saves via CatalogSaver and clears dirty flag");

        // Generation failure preserves previous active catalog; Idle vs Pending per unapplied draft
        const auto beforeGenFail = h.StateView.Project(*p).ActiveCatalog;
        GenerationSettings nextSettings = custom;
        nextSettings.Seed = 777;
        p->SetGenerationSettings(nextSettings);
        Check(p->Generate().HasValue(), "Failure test job submitted");
        const GenerationJobId failJobId = h.Executor.StartIds.back();
        h.Executor.Deliver(failJobId, Result<Catalog>::Failure(Error{
            ErrorCode::GenerationFailed, "Injected generation failure", std::nullopt, std::string("seed")}));
        p->PumpGeneration();
        const auto afterFailPending = h.StateView.Project(*p);
        Check(afterFailPending.Generation == GenerationState::Pending && afterFailPending.GenerationPending &&
                  afterFailPending.ActiveCatalog == beforeGenFail &&
                  h.Publisher.Snapshot() == beforeGenFail &&
                  afterFailPending.LastError.has_value() &&
                  afterFailPending.LastError->Code == ErrorCode::GenerationFailed &&
                  afterFailPending.LastError->Field == std::optional<std::string>{"seed"} &&
                  afterFailPending.StatusStringId == "status.generationPending" &&
                  afterFailPending.ActiveCatalogPath == generatedSave &&
                  !afterFailPending.IsDirty,
              "Executor failure with edited draft preserves catalog/path/dirty and returns Pending with actionable error");

        GenerationSettings revertCustom = custom;
        p->SetGenerationSettings(revertCustom);
        Check(h.StateView.Project(*p).Generation == GenerationState::Idle, "Revert to base draft clears unapplied Pending");
        p->Generate();
        const GenerationJobId failJob2 = h.Executor.StartIds.back();
        h.Executor.Deliver(failJob2, Result<Catalog>::Failure(Error{
            ErrorCode::GenerationFailed, "Injected idle failure", std::nullopt, std::string("seed")}));
        p->PumpGeneration();
        const auto afterFailIdle = h.StateView.Project(*p);
        Check(afterFailIdle.Generation == GenerationState::Idle && afterFailIdle.ActiveCatalog == beforeGenFail &&
                  afterFailIdle.LastError.has_value() && afterFailIdle.LastError->Code == ErrorCode::GenerationFailed &&
                  afterFailIdle.StatusStringId == "status.ready",
              "Failure with no unapplied draft returns Running -> Idle and preserves catalog");
    }

    // Real C17 result delivered through executor callback and owner pump
    {
        Harness h;
        auto p = h.MakePresenter();
        GenerationSettings small = SmallValidSettings();
        small.Count = 64;
        small.HeroCount = 16;
        p->SetGenerationSettings(small);
        Check(p->Generate().HasValue(), "Submit job for real C17 result");
        const GenerationJobId jobId = h.Executor.StartIds.back();
        auto realResult = ProceduralCatalogGenerator::Generate(h.Executor.Jobs.at(jobId).Recipe);
        Check(realResult.HasValue() && h.Executor.Deliver(jobId, std::move(realResult)),
              "Compute direct C17 reference catalog and deliver via executor callback");
        p->PumpGeneration();
        auto view = h.StateView.Project(*p);
        Check(view.ActiveCatalog != nullptr && view.ActiveCatalog->Size() == 64 &&
                  view.ActiveCatalog->Metadata().HeroCount == 16 &&
                  view.ActiveCatalog->Metadata().Origin == CatalogOrigin::Procedural &&
                  !view.ActiveCatalog->Metadata().ReadOnly,
              "C17 generator catalog applied through queue pump and publisher");
    }

    // Recipe load/save, round-trip, dialog cancel/error semantics
    {
        Harness h;
        auto p = h.MakePresenter();
        const std::filesystem::path recipePath = dir / "my.recipe.json";
        GenerationSettings settings = SmallValidSettings();
        p->SetGenerationSettings(settings);
        Check(p->SaveRecipe(recipePath, false).HasValue() && h.Recipes.Stored.count(recipePath.generic_string()) == 1 &&
                  h.Recipes.LastSavedOverwrite == false,
              "SaveRecipe saves complete recipe through RecipeSaver with overwrite policy");
        Check(h.StateView.Project(*p).Notifications.back().StringId == "status.recipeSaved" &&
                  h.StateView.Project(*p).Notifications.back().Text == "Generation recipe saved to " + recipePath.string() + ".",
              "Recipe save notification uses status.recipeSaved and exact template");

        GenerationSettings changed = settings;
        changed.Seed = 555;
        p->SetGenerationSettings(changed);
        const std::size_t recipeSavesBeforeInvalid = h.Recipes.SaveCalls;
        p->SetGenerationSettings(GenerationSettings{}); // defaults
        GenerationSettings invalid = settings;
        invalid.MinMagnitude = 2.5F;
        invalid.MaxMagnitude = 3.0F; // separation 0.5 < 1.17
        p->SetGenerationSettings(invalid);
        Check(!p->SaveRecipe(recipePath, true).HasValue() && h.Recipes.SaveCalls == recipeSavesBeforeInvalid &&
                  h.Recipes.Stored[recipePath.generic_string()].Settings == settings,
              "Invalid recipe SaveRecipe rejected before repository Save preserving previous stored recipe");
        Check(h.StateView.Project(*p).StatusStringId == "error.recipeSave" && h.StateView.Project(*p).LastError.has_value(),
              "Failed recipe save records LastError and status");

        Check(p->LoadRecipe(recipePath).HasValue() && h.StateView.Project(*p).Recipe.Settings == settings &&
                  h.StateView.Project(*p).Generation == GenerationState::Pending,
              "LoadRecipe round-trips saved recipe and marks Pending relative to base recipe");
        GenerationSettings beforeFailedRecipeLoad = h.StateView.Project(*p).Recipe.Settings;
        Check(!p->LoadRecipe(dir / "missing_recipe.json").HasValue() &&
                  h.StateView.Project(*p).Recipe.Settings == beforeFailedRecipeLoad &&
                  h.StateView.Project(*p).LastError.has_value(),
              "Failed LoadRecipe preserves previous recipe settings and records error");

        // Dialog cancel -> Cancelled failure, zero state/error mutation
        const GeneratorViewState beforeDialog = h.StateView.Project(*p);
        auto cancelledLoad = p->LoadCatalogFromDialog();
        auto cancelledView = h.StateView.Project(*p);
        Check(!cancelledLoad.HasValue() && cancelledLoad.Error().Code == ErrorCode::Cancelled &&
                  cancelledView == beforeDialog,
              "LoadCatalogFromDialog Cancelled leaves entire view state byte-value equal");
        auto cancelledSaveAs = p->SaveCatalogAsDialog();
        auto cancelledRecipeDlg = p->LoadRecipeFromDialog();
        Check(!cancelledSaveAs.HasValue() && cancelledSaveAs.Error().Code == ErrorCode::Cancelled &&
                  !cancelledRecipeDlg.HasValue() && cancelledRecipeDlg.Error().Code == ErrorCode::Cancelled &&
                  h.StateView.Project(*p) == beforeDialog,
              "All dialog Cancelled results leave view state completely unchanged without LastError");

        h.Dialogs.NextOpen.push_back(Result<std::filesystem::path>::Success(recipePath));
        Check(p->LoadRecipeFromDialog().HasValue() && !h.Dialogs.OpenFilters.empty(),
              "LoadRecipeFromDialog uses OpenFile filter and loads chosen recipe");
        h.Dialogs.NextSave.push_back(Result<std::filesystem::path>::Success(recipePath));
        Check(p->SaveRecipeDialog(true).HasValue() && h.Recipes.LastSavedOverwrite,
              "SaveRecipeDialog uses SaveFile and forwards overwrite flag");
    }

    // Export synchronous states, progress, overwrite, failure and precondition guards
    {
        Harness h;
        auto p = h.MakePresenter();
        auto invalidBeforeLoad = p->StartExport(false);
        Check(!invalidBeforeLoad.HasValue() && h.StateView.Project(*p).Export == ExportJobState::Error &&
                  h.CubeRenderer.RenderCalls == 0 && h.StateView.Project(*p).LastError.has_value(),
              "StartExport without active catalog fails preconditions without calling exporter");

        const std::filesystem::path catPath = dir / "export_sky.bin";
        h.Catalogs.Stored[catPath.generic_string()] = MakeCatalog("Export Sky", false);
        p->LoadCatalog(catPath);
        Check(p->DismissExport().HasValue() && h.StateView.Project(*p).Export == ExportJobState::Idle,
              "DismissExport resets Error -> Idle");

        ExportDefaults exportOpts = h.StateView.Project(*p).Settings.Export;
        exportOpts.FaceSize = 256U;
        exportOpts.Format = 0;
        exportOpts.IncludeRecipe = true;
        exportOpts.OutputFolder = dir / "exports" / "faces";
        Check(p->SetExportOptions(exportOpts).HasValue(), "SetExportOptions accepts valid export defaults");

        RenderSettings rs = h.StateView.Project(*p).Render;
        rs.Exposure = 6.0F;
        p->SetRenderSettings(rs);

        Check(p->StartExport(false).HasValue(), "StartExport with valid preconditions completes synchronously");
        auto exportView = h.StateView.Project(*p);
        Check(exportView.Export == ExportJobState::Complete && exportView.CanExport &&
                  h.CubeRenderer.RenderCalls == 6 && h.Encoder.Calls == 6 && h.Encoder.LastOverwrite == false &&
                  h.Encoder.LastWidth == 256U && h.Encoder.LastHeight == 256U &&
                  h.CubeRenderer.LastSettings.Exposure == 6.0F && h.Recipes.SaveCalls == 1 &&
                  h.Recipes.LastSavedOverwrite == false && exportView.ExportProgressCurrent == 6 &&
                  exportView.ExportProgressTotal == 6 &&
                  exportView.Notifications.back().StringId == "status.exportComplete" &&
                  exportView.Notifications.back().Text == "Exported six cubemap faces to " + exportOpts.OutputFolder.string() + ".",
              "Export Complete state, 6 face renders/encodes/recipe save, settings snapshot, progress 6/6 and exact text");
        Check(exportView.ActiveCatalog != nullptr, "Export leaves active catalog intact");

        Check(p->StartExport(true).HasValue() && h.Encoder.LastOverwrite && h.StateView.Project(*p).Export == ExportJobState::Complete,
              "StartExport(overwrite=true) allowed directly from Complete and forwards overwrite flag");
        Check(p->DismissExport().HasValue() && h.StateView.Project(*p).Export == ExportJobState::Idle &&
                  h.StateView.Project(*p).ExportProgressCurrent == 0,
              "DismissExport from Complete -> Idle and zero progress");

        // Face failure transitions Running -> Error and preserves active catalog
        const std::shared_ptr<const Catalog> catBefore = h.StateView.Project(*p).ActiveCatalog;
        h.CubeRenderer.FailAtCallIndex = h.CubeRenderer.RenderCalls + 2; // 3rd face fails
        auto failedExport = p->StartExport(true);
        Check(!failedExport.HasValue() && h.StateView.Project(*p).Export == ExportJobState::Error &&
                  h.StateView.Project(*p).LastError.has_value() &&
                  h.StateView.Project(*p).Notifications.back().StringId == "error.exportFailed" &&
                  h.StateView.Project(*p).ActiveCatalog == catBefore,
              "Face failure transitions Export Running->Error with error notification and preserves active catalog");
        h.CubeRenderer.FailAtCallIndex = -1;
        Check(p->StartExport(true).HasValue() && h.StateView.Project(*p).Export == ExportJobState::Complete,
              "Next StartExport request allowed directly from Error -> Complete");

        h.Encoder.FailEncode = true;
        Check(!p->StartExport(true).HasValue() && h.StateView.Project(*p).Export == ExportJobState::Error,
              "PNG encoder failure transitions Export to Error");
        h.Encoder.FailEncode = false;
        p->DismissExport();

        ExportDefaults badFolder = exportOpts;
        badFolder.OutputFolder.clear();
        Check(p->SetExportOptions(badFolder).HasValue(), "Empty export folder accepted as draft option");
        const int rendersBeforeBadFolder = h.CubeRenderer.TotalRenderCalls;
        Check(!p->StartExport(false).HasValue() && h.StateView.Project(*p).Export == ExportJobState::Error &&
                  h.CubeRenderer.TotalRenderCalls == rendersBeforeBadFolder,
              "Empty export folder fails precondition without rendering faces");
        Check(!p->SetExportOptions([&] { ExportDefaults o = badFolder; o.FaceSize = 999U; return o; }()).HasValue(),
              "SetExportOptions rejects invalid face size enum via validator");

        // Invalid render draft blocks export via precondition validation
        p->SetExportOptions(exportOpts);
        RenderSettings badRender = rs;
        badRender.Exposure = 50.0F;
        p->SetRenderSettings(badRender);
        Check(!h.StateView.Project(*p).RenderSettingsValid && !h.StateView.Project(*p).CanExport &&
                  !p->StartExport(false).HasValue(),
              "Invalid render draft sets RenderSettingsValid=false, CanExport=false and blocks export");
    }

    // Session restore/save atomicity, fallback pattern, settings use cases, camera/UI visibility
    {
        Harness h;
        auto p = h.MakePresenter();
        const std::filesystem::path catPath = dir / "session_sky.bin";
        h.Catalogs.Stored[catPath.generic_string()] = MakeCatalog("Session Sky", false);
        p->LoadCatalog(catPath);

        ViewportCameraState cam{-45.0F, 20.0F, 70.0F};
        p->SetViewportCamera(cam);
        p->SetRotation(EulerDegrees{10.0F, 20.0F, 30.0F});
        RenderSettings render = h.StateView.Project(*p).Render;
        render.Exposure = 2.25F;
        p->SetRenderSettings(render);
        p->SetGenerationSettings(SmallValidSettings());

        const std::filesystem::path sessionPath = dir / "session.json";
        Check(p->SaveSession(sessionPath, false).HasValue() && h.Sessions.SaveCalls == 1 && !h.Sessions.LastOverwrite,
              "SaveSession writes valid SessionState through SessionSaver with overwrite=false");

        ViewportCameraState otherCam{50.0F, -10.0F, 30.0F};
        p->SetViewportCamera(otherCam);
        RenderSettings changedRender = render;
        changedRender.Exposure = 7.0F;
        p->SetRenderSettings(changedRender);
        Check(p->RestoreSession(sessionPath).HasValue(), "RestoreSession restores valid session and active catalog");
        auto restored = h.StateView.Project(*p);
        Check(restored.Camera == cam && restored.Render == render && restored.Rotation == EulerDegrees{10.0F, 20.0F, 30.0F} &&
                  restored.ActiveCatalogPath == catPath && restored.ActiveCatalog != nullptr &&
                  restored.CatalogState == CatalogLoadState::Ready && restored.Generation == GenerationState::Idle,
              "Restored session fields and active catalog snapshot match saved state");

        const auto snapshotBeforeBadSession = h.StateView.Project(*p);
        h.Sessions.LoadFailure = Error{ErrorCode::FileReadFailed, "Missing session"};
        Check(!p->RestoreSession(sessionPath).HasValue(), "RestoreSession repository failure returns failure");
        auto afterBadSession = h.StateView.Project(*p);
        Check(afterBadSession.Camera == snapshotBeforeBadSession.Camera &&
                  afterBadSession.Render == snapshotBeforeBadSession.Render &&
                  afterBadSession.Recipe == snapshotBeforeBadSession.Recipe &&
                  afterBadSession.ActiveCatalog == snapshotBeforeBadSession.ActiveCatalog &&
                  afterBadSession.ActiveCatalogPath == snapshotBeforeBadSession.ActiveCatalogPath,
              "Failed session repository load preserves all session draft fields and active catalog");
        h.Sessions.LoadFailure.reset();

        // Session file valid but ActiveCatalogPath missing -> atomic no partial commit, then documented fallback works
        SessionState sessionWithMissingCat = SessionState{};
        sessionWithMissingCat.ActiveCatalogPath = dir / "deleted_missing_cat.bin";
        sessionWithMissingCat.Render.Exposure = 1.25F;
        sessionWithMissingCat.ViewportCamera = ViewportCameraState{11.0F, 22.0F, 33.0F};
        h.Sessions.Stored = sessionWithMissingCat;

        auto stateBeforeAtomicFail = h.StateView.Project(*p);
        Check(!p->RestoreSession(sessionPath).HasValue(), "RestoreSession fails when session ActiveCatalogPath cannot load");
        auto afterAtomicFail = h.StateView.Project(*p);
        Check(afterAtomicFail.Camera == stateBeforeAtomicFail.Camera &&
                  afterAtomicFail.Render == stateBeforeAtomicFail.Render &&
                  afterAtomicFail.ActiveCatalogPath == stateBeforeAtomicFail.ActiveCatalogPath &&
                  afterAtomicFail.ActiveCatalog == stateBeforeAtomicFail.ActiveCatalog &&
                  h.Publisher.Snapshot() == stateBeforeAtomicFail.ActiveCatalog,
              "Atomic restore load-before-commit prevents partial session commit when active catalog missing");

        const std::filesystem::path fallbackPath = dir / "fallback_realsky.bin";
        h.Catalogs.Stored[fallbackPath.generic_string()] = MakeCatalog("Bundled Real Sky", true);
        if (!p->RestoreSession(sessionPath))
        {
            Check(p->LoadCatalog(fallbackPath).HasValue(), "Documented C34 fallback pattern loads bundled real-sky catalog after restore failure");
        }
        Check(h.StateView.Project(*p).ActiveDisplayName == "Bundled Real Sky" &&
                  h.StateView.Project(*p).CatalogState == CatalogLoadState::Ready,
              "Fallback catalog loaded and view Ready");

        // SaveSession with invalid draft fails validation without repo write
        p->SetGenerationSettings(GenerationSettings{}); // valid defaults
        GenerationSettings badDraft = SmallValidSettings();
        badDraft.Count = 0;
        // Protect guard doesn't apply to non-readonly fallback? Fallback is read-only so unlock first for draft test:
        p->UnlockActiveCatalog();
        p->SetGenerationSettings(badDraft);
        const int sessionSavesBefore = h.Sessions.SaveCalls;
        Check(!p->SaveSession(sessionPath, true).HasValue() && h.Sessions.SaveCalls == sessionSavesBefore,
              "SaveSession with invalid draft recipe rejected by SessionSaver validation without writing repo");

        // Application settings use cases
        ApplicationSettings appSettings = h.StateView.Project(*p).Settings;
        appSettings.UiScale = 150;
        appSettings.Vsync = false;
        Check(p->SetApplicationSettings(appSettings).HasValue() &&
                  h.StateView.Project(*p).Settings.UiScale == 150,
              "SetApplicationSettings validates and updates settings");
        ApplicationSettings badAppSettings = appSettings;
        badAppSettings.UiScale = 110;
        Check(!p->SetApplicationSettings(badAppSettings).HasValue() &&
                  h.StateView.Project(*p).Settings.UiScale == 150,
              "Invalid ApplicationSettings rejected without changing stored settings");
        const std::filesystem::path settingsPath = dir / "settings.json";
        Check(p->SaveSettings(settingsPath, false).HasValue() && !h.SettingsRepo.LastOverwrite &&
                  h.SettingsRepo.Stored.UiScale == 150,
              "SaveSettings persists ApplicationSettings through SettingsSaver");
        appSettings.UiScale = 125;
        p->SetApplicationSettings(appSettings);
        Check(p->LoadSettings(settingsPath).HasValue() && h.StateView.Project(*p).Settings.UiScale == 150,
              "LoadSettings restores persisted ApplicationSettings");
        h.SettingsRepo.LoadFailure = Error{ErrorCode::FileReadFailed, "Missing settings file"};
        Check(!p->LoadSettings(settingsPath).HasValue() && h.StateView.Project(*p).Settings.UiScale == 150 &&
                  h.StateView.Project(*p).LastError.has_value(),
              "Failed LoadSettings preserves existing Settings values and records error");

        Check(p->SetUiVisible(false).HasValue() && !h.StateView.Project(*p).UiVisible &&
                  p->ToggleUiVisible().HasValue() && h.StateView.Project(*p).UiVisible,
              "SetUiVisible and ToggleUiVisible update view UiVisible flag");
    }

    // C36: overlapping Generate, supersession, stale/duplicate drops, owner-thread completion
    {
        Harness h;
        auto p = h.MakePresenter();
        const std::filesystem::path basePath = dir / "async_base.bin";
        h.Catalogs.Stored[basePath.generic_string()] = MakeCatalog("Async Base", false);
        p->LoadCatalog(basePath);
        const auto baseCatalog = h.StateView.Project(*p).ActiveCatalog;

        const auto r1 = RecipeWithSeedCount(3101, 64);
        const auto r2 = RecipeWithSeedCount(3102, 80);
        const auto r3 = RecipeWithSeedCount(3103, 96);
        p->SetGenerationSettings(r1.Settings);
        const auto r1Queue = p->Generate();
        const GenerationJobId job1 = h.Executor.StartIds.at(0);
        Check(r1Queue.HasValue() && h.Queue.ActiveJobId() == job1 &&
                  h.StateView.Project(*p).GenerationRequestId == job1,
              "Generate submits to GenerationJobQueue and stores returned queue job ID");

        Check(h.Executor.DeliverFromWorkerThread(job1, Result<Catalog>::Success(MakeGeneratedFromRecipe(r1))),
              "Deliver job 1 completion from spawned worker thread");
        const auto prePump = h.StateView.Project(*p);
        Check(prePump.Generation == GenerationState::Running && prePump.ActiveCatalog == baseCatalog &&
                  h.Publisher.Snapshot() == baseCatalog && prePump.StatusStringId == "generation.generating",
              "Worker-thread completion callback does not mutate presenter or publisher before owner Pump");
        p->PumpGeneration();
        const auto afterJob1 = h.StateView.Project(*p);
        Check(afterJob1.Generation == GenerationState::Idle && afterJob1.ActiveCatalog != baseCatalog &&
                  afterJob1.ActiveCatalog->Metadata().GenerationSeed == 3101 &&
                  afterJob1.ActiveCatalog->Size() == 64 && h.Publisher.Snapshot() == afterJob1.ActiveCatalog,
              "Owner-thread PumpGeneration applies job 1 success via queue listener and publisher");

        p->SetGenerationSettings(r2.Settings);
        p->Generate();
        const GenerationJobId job2 = h.Executor.StartIds.at(1);
        Check(p->SetGenerationSettings(r3.Settings).HasValue() &&
                  h.StateView.Project(*p).Generation == GenerationState::Running,
              "Draft edit while job 2 running keeps Generation Running");
        Check(p->Generate().HasValue(), "Overlapping Generate while Running is accepted for supersession");
        const GenerationJobId job3 = h.Executor.StartIds.at(2);
        Check(job3 != job2 && job3 > job2 && h.StateView.Project(*p).GenerationRequestId == job3 &&
                  h.Queue.ActiveJobId() == job3 && h.StateView.Project(*p).Generation == GenerationState::Running &&
                  h.StateView.Project(*p).CanGenerate,
              "Superseding job 3 becomes active queue job and Generate stays available");

        const auto beforeStale = h.StateView.Project(*p);
        h.Executor.Deliver(job2, Result<Catalog>::Success(MakeGeneratedFromRecipe(r2)));
        p->PumpGeneration();
        h.Executor.Deliver(job2, Result<Catalog>::Failure(Error{ErrorCode::GenerationFailed, "stale fail"}));
        p->PumpGeneration();
        h.Executor.Deliver(job2, Result<Catalog>::Failure(CancelledGenerationError()));
        p->PumpGeneration();
        h.Executor.Deliver(job1, Result<Catalog>::Success(MakeGeneratedFromRecipe(r1)));
        p->PumpGeneration();
        Check(h.StateView.Project(*p) == beforeStale && h.Publisher.Snapshot() == beforeStale.ActiveCatalog,
              "Late stale success/failure/cancel and duplicate old completions leave entire view and publisher unchanged");

        p->PumpGeneration();
        h.Executor.Deliver(job3, Result<Catalog>::Success(MakeGeneratedFromRecipe(r3)));
        p->PumpGeneration();
        const auto afterJob3 = h.StateView.Project(*p);
        Check(afterJob3.Generation == GenerationState::Idle && afterJob3.ActiveCatalog != nullptr &&
                  afterJob3.ActiveCatalog->Metadata().GenerationSeed == 3103 &&
                  afterJob3.ActiveCatalog->Size() == 96 && afterJob3.Recipe.Settings.Seed == 3103 &&
                  h.Publisher.Snapshot() == afterJob3.ActiveCatalog,
              "Newest job 3 catalog becomes active and published");
        const auto dupBefore = afterJob3;
        h.Executor.Deliver(job3, Result<Catalog>::Success(MakeGeneratedFromRecipe(r2)));
        p->PumpGeneration();
        Check(h.StateView.Project(*p) == dupBefore,
              "Duplicate late completion for already-completed current job dropped without changing view");
    }

    // C36: edits during running work, BaseRecipe update to submitted recipe, LoadRecipe during run, invalid supersede guard
    {
        Harness h;
        auto p = h.MakePresenter();
        const std::filesystem::path basePath = dir / "edit_base.bin";
        h.Catalogs.Stored[basePath.generic_string()] = MakeCatalog("Edit Base", false);
        p->LoadCatalog(basePath);

        const auto r1 = RecipeWithSeedCount(3201, 64);
        const auto r2 = RecipeWithSeedCount(3202, 64);
        p->SetGenerationSettings(r1.Settings);
        p->Generate();
        const GenerationJobId job1 = h.Executor.StartIds.at(0);
        p->SetGenerationSettings(r2.Settings);
        const auto editingView = h.StateView.Project(*p);
        Check(editingView.Generation == GenerationState::Running && !editingView.GenerationPending &&
                  editingView.Recipe.Settings.Seed == 3202 && editingView.StatusStringId == "generation.generating" &&
                  editingView.CanGenerate,
              "Editing generation settings during running work keeps Running and updates draft recipe");
        h.Executor.Deliver(job1, Result<Catalog>::Success(MakeGeneratedFromRecipe(r1)));
        p->PumpGeneration();
        const auto afterEditSuccess = h.StateView.Project(*p);
        Check(afterEditSuccess.Generation == GenerationState::Pending && afterEditSuccess.GenerationPending &&
                  afterEditSuccess.ActiveCatalog->Metadata().GenerationSeed == 3201 &&
                  afterEditSuccess.Recipe.Settings.Seed == 3202 &&
                  afterEditSuccess.StatusStringId == "status.generationComplete" &&
                  !afterEditSuccess.Notifications.empty() &&
                  afterEditSuccess.Notifications.back().StringId == "status.generationComplete",
              "Accepted success with edited draft keeps edits, sets base to submitted recipe, shows Pending + complete status");
        p->SetGenerationSettings(r1.Settings);
        Check(h.StateView.Project(*p).Generation == GenerationState::Idle &&
                  h.StateView.Project(*p).StatusStringId == "status.ready",
              "BaseRecipe updated to SubmittedRecipe: reverting draft to r1 yields Idle instead of Pending");
        p->SetGenerationSettings(r2.Settings);

        const auto r3 = RecipeWithSeedCount(3203, 64);
        p->SetGenerationSettings(r3.Settings);
        p->Generate();
        const GenerationJobId job2 = h.Executor.StartIds.at(1);
        p->SetGenerationSettings(RecipeWithSeedCount(3209, 64).Settings);
        p->SetGenerationSettings(r3.Settings);
        h.Executor.Deliver(job2, Result<Catalog>::Success(MakeGeneratedFromRecipe(r3)));
        p->PumpGeneration();
        Check(h.StateView.Project(*p).Generation == GenerationState::Idle &&
                  h.StateView.Project(*p).ActiveCatalog->Metadata().GenerationSeed == 3203,
              "Draft edited back to submitted recipe during run finishes Idle");

        const std::filesystem::path loadedRecipePath = dir / "loaded_during_run.recipe.json";
        GenerationRecipe recipeToLoad = RecipeWithSeedCount(3250, 80);
        h.Recipes.Stored[loadedRecipePath.generic_string()] = recipeToLoad;
        p->Generate();
        const GenerationJobId job3 = h.Executor.StartIds.at(2);
        Check(p->LoadRecipe(loadedRecipePath).HasValue() &&
                  h.StateView.Project(*p).Generation == GenerationState::Running &&
                  h.StateView.Project(*p).Recipe == recipeToLoad,
              "LoadRecipe during running job edits draft and keeps Running");
        Check(p->CancelGeneration().HasValue() && h.StateView.Project(*p).Generation == GenerationState::Pending,
              "Explicit cancel after draft edit leaves unapplied draft Pending");
        (void)job3;

        const auto r4 = RecipeWithSeedCount(3260, 64);
        p->SetGenerationSettings(r4.Settings);
        p->Generate();
        const GenerationJobId job4 = h.Executor.StartIds.at(3);
        const int startCountBeforeInvalid = h.Executor.StartCount;
        p->SetGenerationSettings(RecipeWithSeedCount(3261, 0).Settings);
        const auto badGen = p->Generate();
        Check(!badGen.HasValue() && badGen.Error().Code == ErrorCode::InvalidSettings &&
                  h.Executor.StartCount == startCountBeforeInvalid &&
                  h.StateView.Project(*p).CanCancel &&
                  h.StateView.Project(*p).Generation == GenerationState::Running &&
                  h.Queue.ActiveJobId() == job4,
              "Rejected invalid Generate during Running does not cancel or submit and leaves prior job running");
        p->SetGenerationSettings(r4.Settings);
        h.Executor.Deliver(job4, Result<Catalog>::Success(MakeGeneratedFromRecipe(r4)));
        p->PumpGeneration();
        Check(h.StateView.Project(*p).ActiveCatalog->Metadata().GenerationSeed == 3260 &&
                  !h.StateView.Project(*p).LastError.has_value(),
              "Prior job completes and clears transient invalid-draft error after recovery");
    }

    // C36: explicit Cancel quiet / idle no-op / worker Cancelled outcome quiet
    {
        Harness h;
        auto p = h.MakePresenter();
        const std::filesystem::path basePath = dir / "cancel_base.bin";
        h.Catalogs.Stored[basePath.generic_string()] = MakeCatalog("Cancel Base", false);
        p->LoadCatalog(basePath);
        const auto baseView = h.StateView.Project(*p);
        const auto rCancel = RecipeWithSeedCount(3301, 64);
        p->SetGenerationSettings(rCancel.Settings);
        p->Generate();
        const GenerationJobId job1 = h.Executor.StartIds.at(0);
        Check(p->CancelGeneration().HasValue(), "Explicit CancelGeneration returns Success");
        const auto afterCancel = h.StateView.Project(*p);
        Check(afterCancel.Generation == GenerationState::Pending && afterCancel.GenerationPending &&
                  !afterCancel.CanCancel && afterCancel.CanGenerate &&
                  afterCancel.StatusStringId == "status.generationCancelled" &&
                  !afterCancel.LastError.has_value() &&
                  afterCancel.ActiveCatalog == baseView.ActiveCatalog &&
                  afterCancel.IsDirty == baseView.IsDirty &&
                  h.Publisher.Snapshot() == baseView.ActiveCatalog &&
                  !afterCancel.Notifications.empty() &&
                  afterCancel.Notifications.back().StringId == "status.generationCancelled" &&
                  afterCancel.Notifications.back().Severity == NotificationSeverity::Info &&
                  afterCancel.Notifications.back().Text == "Generation cancelled." &&
                  std::find(h.Executor.CancelledIds.begin(), h.Executor.CancelledIds.end(), job1) != h.Executor.CancelledIds.end(),
              "Explicit Cancel is quiet Info, reports status.generationCancelled, leaves draft Pending and preserves catalog");

        h.Executor.Deliver(job1, Result<Catalog>::Failure(CancelledGenerationError()));
        p->PumpGeneration();
        Check(h.StateView.Project(*p) == afterCancel,
              "Late cancelled completion after explicit CancelCurrent does not change view or notifications");

        const auto idleBeforeCancel = afterCancel;
        Check(p->CancelGeneration().HasValue() && h.StateView.Project(*p) == idleBeforeCancel,
              "CancelGeneration with no active job is a quiet no-op");

        GenerationSettings baseSettings = baseView.Recipe.Settings;
        p->SetGenerationSettings(baseSettings);
        Check(h.StateView.Project(*p).Generation == GenerationState::Idle, "Draft reverted to base before clean cancel test");
        p->Generate();
        const GenerationJobId job2 = h.Executor.StartIds.at(1);
        (void)job2;
        p->CancelGeneration();
        Check(h.StateView.Project(*p).Generation == GenerationState::Idle &&
                  h.StateView.Project(*p).StatusStringId == "status.generationCancelled",
              "Explicit Cancel with draft equal to base returns to Idle and still reports generationCancelled");

        p->SetGenerationSettings(rCancel.Settings);
        p->Generate();
        const GenerationJobId job3 = h.Executor.StartIds.at(2);
        h.Executor.Deliver(job3, Result<Catalog>::Failure(CancelledGenerationError()));
        Check(h.StateView.Project(*p).Generation == GenerationState::Running,
              "Worker Cancelled outcome buffered until Pump");
        p->PumpGeneration();
        const auto afterWorkerCancel = h.StateView.Project(*p);
        Check(afterWorkerCancel.Generation == GenerationState::Pending &&
                  afterWorkerCancel.StatusStringId == "status.generationCancelled" &&
                  !afterWorkerCancel.LastError.has_value() &&
                  afterWorkerCancel.ActiveCatalog == baseView.ActiveCatalog &&
                  afterWorkerCancel.Notifications.back().Severity == NotificationSeverity::Info,
              "Worker Cancelled outcome handled quietly with Info notification and no error modal");
    }

    // C36: invalidation on New/Load/Delete/RestoreSession including failed attempts
    {
        auto expectLateJobDropped = [&](Harness& h, GeneratorPresenter& p, GenerationJobId staleJobId, const char* label) {
            const auto before = h.StateView.Project(p);
            const auto notificationsBefore = before.Notifications.size();
            h.Executor.Deliver(staleJobId, Result<Catalog>::Success(MakeGeneratedFromRecipe(RecipeWithSeedCount(3999, 96))));
            p.PumpGeneration();
            const auto after = h.StateView.Project(p);
            Check(after.ActiveCatalog == before.ActiveCatalog && after.ActiveCatalogPath == before.ActiveCatalogPath &&
                      after.LastError == before.LastError && after.StatusStringId == before.StatusStringId &&
                      after.Generation == before.Generation && after.Notifications.size() == notificationsBefore &&
                      h.Queue.ActiveJobId() == 0,
                  label);
        };

        {
            Harness h;
            auto p = h.MakePresenter();
            const std::filesystem::path catPath = dir / "inv_cat.bin";
            h.Catalogs.Stored[catPath.generic_string()] = MakeCatalog("Inv Cat", false);
            p->LoadCatalog(catPath);
            p->SetGenerationSettings(RecipeWithSeedCount(3401, 64).Settings);
            p->Generate();
            const auto j = h.Executor.StartIds.at(0);
            Check(p->NewProceduralSky().HasValue() && h.Queue.ActiveJobId() == 0 && !h.StateView.Project(*p).CanCancel &&
                      h.StateView.Project(*p).Generation == GenerationState::Pending,
                  "NewProceduralSky during running work cancels queue job and sets Pending draft");
            expectLateJobDropped(h, *p, j, "Late success after NewProceduralSky cannot overwrite active state");

            p->SetGenerationSettings(RecipeWithSeedCount(3402, 64).Settings);
            p->Generate();
            const auto j2 = h.Executor.StartIds.at(1);
            Check(p->LoadCatalog(catPath).HasValue() && h.Queue.ActiveJobId() == 0 &&
                      h.StateView.Project(*p).ActiveCatalogPath == catPath &&
                      h.StateView.Project(*p).Generation == GenerationState::Idle,
                  "Successful LoadCatalog during running work invalidates job and returns Generation Idle");
            expectLateJobDropped(h, *p, j2, "Late success after LoadCatalog cannot overwrite loaded catalog");

            const std::filesystem::path otherPath = dir / "inv_other.bin";
            h.Catalogs.Stored[otherPath.generic_string()] = MakeCatalog("Inv Other", false);
            p->LoadCatalog(otherPath);
            p->SetGenerationSettings(RecipeWithSeedCount(3403, 64).Settings);
            p->Generate();
            const auto j3 = h.Executor.StartIds.at(2);
            Check(!p->LoadCatalog(dir / "missing_during_run.bin").HasValue() && h.Queue.ActiveJobId() == 0 &&
                      h.StateView.Project(*p).ActiveCatalogPath == otherPath &&
                      h.StateView.Project(*p).LastError.has_value() &&
                      h.StateView.Project(*p).LastError->Code == ErrorCode::FileReadFailed,
                  "Failed LoadCatalog during running work cancels job, preserves catalog and records load error");
            expectLateJobDropped(h, *p, j3, "Late success after failed LoadCatalog cannot overwrite state or error");

            const std::filesystem::path delPath = dir / "inv_delete.bin";
            h.Catalogs.Stored[delPath.generic_string()] = MakeCatalog("Inv Delete", false);
            p->LoadCatalog(delPath);
            p->SetGenerationSettings(RecipeWithSeedCount(3404, 64).Settings);
            p->Generate();
            const auto j4 = h.Executor.StartIds.at(3);
            h.FailDelete = true;
            Check(!p->DeleteActiveCatalog().HasValue() && h.Queue.ActiveJobId() == 0 &&
                      h.StateView.Project(*p).ActiveCatalog != nullptr &&
                      h.StateView.Project(*p).ActiveCatalogPath == delPath,
                  "Failed DeleteActiveCatalog during running work cancels job and preserves catalog");
            expectLateJobDropped(h, *p, j4, "Late success after failed DeleteActiveCatalog cannot overwrite catalog");
            h.FailDelete = false;

            p->Generate();
            const auto j5 = h.Executor.StartIds.at(4);
            Check(p->DeleteActiveCatalog().HasValue() && h.Queue.ActiveJobId() == 0 &&
                      h.StateView.Project(*p).ActiveCatalog == nullptr,
                  "Successful DeleteActiveCatalog during running work cancels job and clears active catalog");
            const auto afterDelete = h.StateView.Project(*p);
            h.Executor.Deliver(j5, Result<Catalog>::Success(MakeGeneratedFromRecipe(RecipeWithSeedCount(3998, 80))));
            p->PumpGeneration();
            Check(h.StateView.Project(*p).ActiveCatalog == nullptr &&
                      h.StateView.Project(*p).Notifications.size() == afterDelete.Notifications.size(),
                  "Late success after DeleteActiveCatalog cannot recreate active catalog");

            const std::filesystem::path sessionCatPath = dir / "inv_session_cat.bin";
            h.Catalogs.Stored[sessionCatPath.generic_string()] = MakeCatalog("Session Inv Cat", false);
            SessionState sess;
            sess.ActiveCatalogPath = sessionCatPath;
            sess.ViewportCamera = ViewportCameraState{5.0F, -3.0F, 50.0F};
            h.Sessions.Stored = sess;
            p->Generate();
            const auto j6 = h.Executor.StartIds.at(5);
            Check(p->RestoreSession((dir / "session_invalid_test.json")).HasValue() && h.Queue.ActiveJobId() == 0 &&
                      h.StateView.Project(*p).ActiveCatalogPath == sessionCatPath,
                  "Successful RestoreSession during running work invalidates job");
            expectLateJobDropped(h, *p, j6, "Late success after RestoreSession cannot overwrite restored catalog");

            SessionState badSess;
            badSess.ActiveCatalogPath = dir / "missing_session_cat.bin";
            h.Sessions.Stored = badSess;
            p->LoadCatalog(sessionCatPath);
            p->SetGenerationSettings(RecipeWithSeedCount(3405, 64).Settings);
            p->Generate();
            const auto j7 = h.Executor.StartIds.at(6);
            Check(!p->RestoreSession((dir / "session_invalid_test.json")).HasValue() && h.Queue.ActiveJobId() == 0 &&
                      h.StateView.Project(*p).ActiveCatalogPath == sessionCatPath,
                  "Failed RestoreSession during running work cancels job and preserves prior catalog");
            expectLateJobDropped(h, *p, j7, "Late success after failed RestoreSession cannot overwrite catalog");
        }
    }

    // C36: Start rejection preserves prior running job; idempotent ShutdownGeneration & destructor join
    {
        Harness h;
        {
            auto p = h.MakePresenter();
            p->SetGenerationSettings(RecipeWithSeedCount(3501, 64).Settings);
            p->Generate();
            const GenerationJobId job1 = h.Executor.StartIds.at(0);
            h.Executor.RejectNextStart_ = true;
            p->SetGenerationSettings(RecipeWithSeedCount(3502, 64).Settings);
            const auto rejected = p->Generate();
            Check(!rejected.HasValue() && h.Queue.ActiveJobId() == job1 &&
                      h.StateView.Project(*p).GenerationRequestId == job1 &&
                      h.StateView.Project(*p).Generation == GenerationState::Running &&
                      h.Executor.StartCount == 1,
                  "Rejected executor Start during supersession leaves prior running job and request ID intact");
            h.Executor.Deliver(job1, Result<Catalog>::Success(MakeGeneratedFromRecipe(RecipeWithSeedCount(3501, 64))));
            p->PumpGeneration();
            Check(h.StateView.Project(*p).Generation == GenerationState::Pending &&
                      h.StateView.Project(*p).ActiveCatalog != nullptr &&
                      h.StateView.Project(*p).ActiveCatalog->Metadata().GenerationSeed == 3501 &&
                      h.StateView.Project(*p).Recipe.Settings.Seed == 3502 &&
                      !h.StateView.Project(*p).LastError.has_value(),
                  "Prior job 1 still completes and publishes its recipe after rejected supersede rollback; draft 3502 stays Pending");

            p->SetGenerationSettings(RecipeWithSeedCount(3503, 64).Settings);
            p->Generate();
            const GenerationJobId job3 = h.Executor.StartIds.at(1);
            p->ShutdownGeneration();
            p->ShutdownGeneration();
            Check(h.Executor.ShutdownCalls == 1 && h.Queue.IsShutdown() && h.Queue.ActiveJobId() == 0 &&
                      h.StateView.Project(*p).Generation == GenerationState::Idle && !h.StateView.Project(*p).CanCancel,
                  "Explicit ShutdownGeneration is idempotent, shuts down queue and joins executor once");
            const auto afterShutdown = h.StateView.Project(*p);
            h.Executor.Deliver(job3, Result<Catalog>::Success(MakeGeneratedFromRecipe(RecipeWithSeedCount(3503, 64))));
            p->PumpGeneration();
            Check(h.StateView.Project(*p) == afterShutdown && !p->Generate().HasValue(),
                  "No completion applied after ShutdownGeneration and further Generate rejected");
        }
        Check(h.Executor.ShutdownCalls == 1, "Presenter destructor after explicit Shutdown does not double-shutdown executor");
    }

    {
        Harness h;
        {
            auto p = h.MakePresenter();
            p->SetGenerationSettings(RecipeWithSeedCount(3601, 64).Settings);
            p->Generate();
            Check(h.Queue.ActiveJobId() != 0, "Destructor test job running before presenter destruction");
        }
        Check(h.Executor.ShutdownCalls == 1 && h.Queue.IsShutdown() && h.Queue.ActiveJobId() == 0,
              "Presenter destructor without explicit Shutdown cancels, removes listener and joins queue executor");
    }

    // CE regression: rotation + explicit unlock persistence, CatalogId/dirty/list cache, failure preservation
    {
        Harness h;
        auto p = h.MakePresenter();
        const std::filesystem::path folder = dir / "catalog_folder";
        const std::filesystem::path copyPath = folder / "sky_copy.bin";
        const std::filesystem::path otherPath = folder / "other.bin";

        Catalog rawSky = MakeCatalog("Sky Copy", true, 42, CatalogOrigin::Hyg);
        CatalogMetadata skyMeta = rawSky.Metadata();
        skyMeta.Rotation = EulerDegrees{290.0F, 0.0F, 23.33F};
        skyMeta.SourceName = "HYG provenance";
        skyMeta.DataLicense = "CC BY-SA 4.0";
        Catalog skyWithMeta(CatalogId{}, skyMeta, rawSky.Stars(), std::optional<std::uint32_t>{7});
        h.Catalogs.Stored[copyPath.generic_string()] = skyWithMeta;
        h.Catalogs.Stored[otherPath.generic_string()] = MakeCatalog("Other Sky", false, 77);
        h.Catalogs.Entries[folder.generic_string()] = {
            CatalogMetadataEntry{copyPath, skyWithMeta.Metadata()},
            CatalogMetadataEntry{otherPath, MakeCatalog("Other Sky", false, 77).Metadata()}};

        Check(p->LoadCatalog(copyPath).HasValue(), "CE load read-only RealSky-like copy succeeds");
        Check(p->RefreshCatalogList(folder).HasValue(), "CE populate catalog list cache before save");
        p->SetRotation(skyWithMeta.Metadata().Rotation);
        const auto beforeEdit = h.StateView.Project(*p);
        const CatalogId priorCatalogId = beforeEdit.ActiveCatalog->Id();
        const auto priorStars = beforeEdit.ActiveCatalog->Stars();
        Check(beforeEdit.ActiveCatalog->Id().High != 0 || beforeEdit.ActiveCatalog->Id().Low != 0,
              "CE loaded catalog has nonzero runtime CatalogId");

        Check(p->UnlockActiveCatalog().HasValue() && h.StateView.Project(*p).ProtectionUnlocked,
              "CE explicit UnlockActiveCatalog sets transient unlock");
        Check(p->SetRotation(EulerDegrees{0.0F, 0.0F, 0.0F}).HasValue(), "CE set rotation to zero through presenter");
        const auto afterRotEdit = h.StateView.Project(*p);
        Check(afterRotEdit.IsDirty, "CE rotation edit marks combined view dirty (pre-fix fails here)");
        Check(afterRotEdit.ProtectionUnlocked && !afterRotEdit.ReadOnly, "CE unlocked state remains active before save");

        const auto saveRes = p->SaveActiveCatalog(true);
        Check(saveRes.HasValue(), "CE unlocked SaveActiveCatalog succeeds");
        const auto storedIt = h.Catalogs.Stored.find(copyPath.generic_string());
        Check(storedIt != h.Catalogs.Stored.end(), "CE saved catalog stored in repository");
        CatalogMetadata expectedMeta = skyMeta;
        expectedMeta.Rotation = EulerDegrees{0.0F, 0.0F, 0.0F};
        expectedMeta.ReadOnly = false;
        const auto afterSave = h.StateView.Project(*p);
        Check(storedIt != h.Catalogs.Stored.end() && storedIt->second.Metadata().Rotation == EulerDegrees{0.0F, 0.0F, 0.0F},
              "CE saved repository catalog has zero rotation metadata (pre-fix stale rotation)");
        Check(storedIt != h.Catalogs.Stored.end() && !storedIt->second.Metadata().ReadOnly,
              "CE unlocked save persists ReadOnly=false (pre-fix retains ReadOnly=true)");
        Check(storedIt != h.Catalogs.Stored.end() && storedIt->second.Stars() == priorStars &&
                  storedIt->second.Metadata().DisplayName == skyMeta.DisplayName,
              "CE saved repository star records unchanged");
        Check(afterSave.ActiveCatalog != nullptr && afterSave.ActiveCatalog->Metadata().Rotation == EulerDegrees{0.0F, 0.0F, 0.0F} &&
                  !afterSave.ActiveCatalog->Metadata().ReadOnly &&
                  afterSave.ActiveCatalog->Metadata() == expectedMeta &&
                  afterSave.ActiveCatalog->Stars() == priorStars &&
                  afterSave.ActiveCatalog->RecipeVersion() == std::optional<std::uint32_t>{7} &&
                  afterSave.ActiveCatalog->Id() == priorCatalogId,
              "CE published active snapshot merges rotation and ReadOnly with identical CatalogId/stars/metadata");
        Check(afterSave.ActiveCatalog == h.Publisher.Snapshot() &&
                  h.Publisher.Snapshot() != nullptr &&
                  (afterSave.ActiveCatalog->Metadata().Rotation == EulerDegrees{0.0F, 0.0F, 0.0F}),
              "CE presenter ActiveCatalog and Publisher snapshot are the published post-save snapshot");
        Check(!afterSave.IsDirty && !afterSave.ProtectionUnlocked && !afterSave.ReadOnly &&
                  afterSave.StatusStringId == "status.catalogSaved",
              "CE successful unlocked save clears dirty flags, resets temporary unlock, keeps editable catalog");
        Check(afterSave.CatalogEntries.size() == 2,
              "CE catalog list entry count unchanged after save");
        const auto listCopyIt = std::find_if(afterSave.CatalogEntries.begin(), afterSave.CatalogEntries.end(),
            [&](const CatalogMetadataEntry& e) { return e.Path == copyPath; });
        const auto listOtherIt = std::find_if(afterSave.CatalogEntries.begin(), afterSave.CatalogEntries.end(),
            [&](const CatalogMetadataEntry& e) { return e.Path == otherPath; });
        Check(listCopyIt != afterSave.CatalogEntries.end() && listCopyIt->Metadata == expectedMeta,
              "CE matching path cached catalog-list metadata updated to saved values (CE-D4)");
        Check(listOtherIt != afterSave.CatalogEntries.end() &&
                  listOtherIt->Metadata == h.Catalogs.Entries[folder.generic_string()][1].Metadata,
              "CE non-matching cached catalog-list entry untouched (CE-D4)");

        Check(p->LoadCatalog(otherPath).HasValue() &&
                  h.StateView.Project(*p).ActiveCatalog->Metadata().DisplayName == "Other Sky",
              "CE switch away to another catalog succeeds");
        Check(p->LoadCatalog(copyPath).HasValue(), "CE switch back reloads saved catalog from repository");
        const auto afterReload = h.StateView.Project(*p);
        Check(afterReload.ActiveCatalog != nullptr &&
                  afterReload.ActiveCatalog->Metadata().Rotation == EulerDegrees{0.0F, 0.0F, 0.0F} &&
                  !afterReload.ActiveCatalog->Metadata().ReadOnly &&
                  afterReload.ActiveCatalog->Stars() == priorStars &&
                  afterReload.ActiveCatalog->Metadata() == expectedMeta &&
                  !afterReload.IsDirty && !afterReload.ReadOnly && !afterReload.ProtectionUnlocked,
              "CE switch back reload preserves saved zero rotation, ReadOnly=false, records, clean state");
    }

    {
        Harness h;
        auto p = h.MakePresenter();
        const std::filesystem::path roPath = dir / "ce_protected.bin";
        Catalog raw = MakeCatalog("Protected Sky", true, 9, CatalogOrigin::Hyg);
        CatalogMetadata meta = raw.Metadata();
        meta.Rotation = EulerDegrees{12.0F, 34.0F, 56.0F};
        h.Catalogs.Stored[roPath.generic_string()] = Catalog(CatalogId{}, meta, raw.Stars(), std::nullopt);
        p->LoadCatalog(roPath);

        const auto baseView = h.StateView.Project(*p);
        p->SetRotation(EulerDegrees{1.0F, 2.0F, 3.0F});
        Check(h.StateView.Project(*p).IsDirty, "CE protected rotation edit marks dirty");
        const auto protSave = p->SaveActiveCatalog(true);
        Check(!protSave.HasValue() && protSave.Error().Field == std::optional<std::string>{"readOnly"} &&
                  h.Catalogs.SaveCalls.empty(),
              "CE protected in-place Save remains rejected before repository write");
        const auto afterRejected = h.StateView.Project(*p);
        Check(afterRejected.ActiveCatalog == baseView.ActiveCatalog && h.Publisher.Snapshot() == baseView.ActiveCatalog &&
                  afterRejected.ActiveCatalogPath == roPath && !afterRejected.ProtectionUnlocked && afterRejected.IsDirty,
              "CE protected Save rejection preserves active/publisher/path/protection/dirty");

        const std::filesystem::path protAsPath = dir / "ce_prot_copy.bin";
        Check(p->SaveCatalogAs(protAsPath, false).HasValue(), "CE protected Save As to new path succeeds");
        const auto protStored = h.Catalogs.Stored.find(protAsPath.generic_string());
        const auto afterProtAs = h.StateView.Project(*p);
        Check(protStored != h.Catalogs.Stored.end() &&
                  protStored->second.Metadata().Rotation == EulerDegrees{1.0F, 2.0F, 3.0F} &&
                  protStored->second.Metadata().ReadOnly,
              "CE protected Save As writes current rotation while retaining ReadOnly=true (pre-fix fails rotation)");
        Check(afterProtAs.ActiveCatalog != nullptr && afterProtAs.ActiveCatalog->Metadata().ReadOnly &&
                  afterProtAs.ActiveCatalog->Metadata().Rotation == EulerDegrees{1.0F, 2.0F, 3.0F} &&
                  afterProtAs.ReadOnly && !afterProtAs.ProtectionUnlocked && !afterProtAs.IsDirty &&
                  afterProtAs.ActiveCatalogPath == protAsPath,
              "CE protected Save As publishes ReadOnly copy, resets path and dirty state");

        Check(p->UnlockActiveCatalog().HasValue() && p->SetRotation(EulerDegrees{7.0F, 8.0F, 9.0F}).HasValue(),
              "CE unlock and edit rotation on protected copy");
        const std::filesystem::path unlockedAsPath = dir / "ce_unlocked_copy.bin";
        Check(p->SaveCatalogAs(unlockedAsPath, false).HasValue(), "CE unlocked Save As succeeds");
        const auto unlStored = h.Catalogs.Stored.find(unlockedAsPath.generic_string());
        const auto afterUnlAs = h.StateView.Project(*p);
        Check(unlStored != h.Catalogs.Stored.end() &&
                  !unlStored->second.Metadata().ReadOnly &&
                  unlStored->second.Metadata().Rotation == EulerDegrees{7.0F, 8.0F, 9.0F} &&
                  !afterUnlAs.ReadOnly && !afterUnlAs.ProtectionUnlocked && !afterUnlAs.IsDirty,
              "CE unlocked Save As clears persisted ReadOnly and resets temporary unlock");

        // Revert rotation vs unsaved-generated catalog dirty independence (CE-D2)
        p->NewProceduralSky();
        const auto rGen = RecipeWithSeedCount(4501, 64);
        p->SetGenerationSettings(rGen.Settings);
        Check(p->Generate().HasValue(), "CE generated dirty test submits job");
        const GenerationJobId genJob = h.Executor.StartIds.back();
        h.Executor.Deliver(genJob, Result<Catalog>::Success(MakeGeneratedFromRecipe(rGen)));
        p->PumpGeneration();
        const auto afterGenView = h.StateView.Project(*p);
        Check(afterGenView.IsDirty && afterGenView.ActiveCatalog != nullptr, "CE unsaved generated catalog starts dirty");
        p->SetRotation(EulerDegrees{5.0F, 6.0F, 7.0F});
        Check(h.StateView.Project(*p).IsDirty, "CE rotating unsaved generated catalog keeps dirty");
        p->SetRotation(afterGenView.ActiveCatalog->Metadata().Rotation);
        Check(h.StateView.Project(*p).IsDirty,
              "CE reverting rotation to active metadata clears only rotation dirty and never unsaved-generated dirty");

        // Clean loaded catalog rotation revert clears combined dirty when no catalog dirty exists
        const std::filesystem::path cleanRotPath = dir / "ce_clean_rot.bin";
        CatalogMetadata cleanMeta = MakeCatalog("Clean Rot", false).Metadata();
        cleanMeta.Rotation = EulerDegrees{10.0F, 20.0F, 30.0F};
        h.Catalogs.Stored[cleanRotPath.generic_string()] = MakeCatalog("Clean Rot", false);
        h.Catalogs.Stored[cleanRotPath.generic_string()] = Catalog(CatalogId{}, cleanMeta,
            MakeCatalog("Clean Rot", false).Stars(), std::nullopt);
        p->LoadCatalog(cleanRotPath);
        Check(!h.StateView.Project(*p).IsDirty, "CE loaded clean catalog not dirty");
        p->SetRotation(EulerDegrees{11.0F, 20.0F, 30.0F});
        Check(h.StateView.Project(*p).IsDirty, "CE non-zero rotation delta marks clean catalog dirty");
        p->SetRotation(EulerDegrees{10.0F, 20.0F, 30.0F});
        Check(!h.StateView.Project(*p).IsDirty, "CE reverting rotation on clean catalog clears rotation dirty");
        p->SetRotation(EulerDegrees{15.0F, 20.0F, 30.0F});
        p->NewProceduralSky();
        Check(!h.StateView.Project(*p).IsDirty, "CE NewProceduralSky resets rotation dirty state");
    }

    {
        Harness h;
        auto p = h.MakePresenter();
        const std::filesystem::path roPath = dir / "ce_repo_fail.bin";
        CatalogMetadata meta = MakeCatalog("RO Fail", true).Metadata();
        meta.Rotation = EulerDegrees{20.0F, 30.0F, 40.0F};
        h.Catalogs.Stored[roPath.generic_string()] = Catalog(CatalogId{}, meta,
            MakeCatalog("RO Fail", true).Stars(), std::nullopt);
        p->LoadCatalog(roPath);
        p->UnlockActiveCatalog();
        p->SetRotation(EulerDegrees{50.0F, 60.0F, 70.0F});
        const auto beforeRepoFail = h.StateView.Project(*p);
        const auto pubBefore = p->Publisher().Snapshot();
        const std::size_t entriesBefore = beforeRepoFail.CatalogEntries.size();

        h.Catalogs.SaveFailure = Error{ErrorCode::FileWriteFailed, "Injected disk write failure"};
        const auto repoFailRes = p->SaveActiveCatalog(true);
        const auto afterRepoFail = h.StateView.Project(*p);
        Check(!repoFailRes.HasValue() && repoFailRes.Error().Code == ErrorCode::FileWriteFailed,
              "CE repository save failure propagates FileWriteFailed");
        Check(afterRepoFail.ActiveCatalog == beforeRepoFail.ActiveCatalog &&
                  p->Publisher().Snapshot() == pubBefore &&
                  afterRepoFail.ActiveCatalogPath == beforeRepoFail.ActiveCatalogPath &&
                  afterRepoFail.ProtectionUnlocked == beforeRepoFail.ProtectionUnlocked &&
                  afterRepoFail.IsDirty == beforeRepoFail.IsDirty &&
                  afterRepoFail.CatalogEntries.size() == entriesBefore &&
                  afterRepoFail.StatusStringId == "error.catalogSave" &&
                  afterRepoFail.LastError.has_value() && !afterRepoFail.Notifications.empty() &&
                  afterRepoFail.Notifications.back().Severity == NotificationSeverity::Error,
              "CE repository failure preserves active/publisher/path/protection/dirty and records actionable error");
        h.Catalogs.SaveFailure.reset();

        // Publication failure after repository write via invalid rotation bypassing non-validating fake repo (CE-D3)
        p->SetRotation(EulerDegrees{-5.0F, 0.0F, 0.0F});
        const auto beforePubFail = h.StateView.Project(*p);
        const auto pubSnapBefore = p->Publisher().Snapshot();
        const int repoSavesBeforePubFail = static_cast<int>(h.Catalogs.SaveCalls.size());
        const std::filesystem::path newUnpubPath = dir / "ce_unpub_as.bin";
        const auto pubFailAs = p->SaveCatalogAs(newUnpubPath, false);
        const auto afterPubFail = h.StateView.Project(*p);
        Check(!pubFailAs.HasValue() && pubFailAs.Error().Code == ErrorCode::ValidationFailed &&
                  pubFailAs.Error().Message.find("publication failed") != std::string::npos &&
                  static_cast<int>(h.Catalogs.SaveCalls.size()) == repoSavesBeforePubFail + 1,
              "CE publication failure after successful repository write returns ValidationFailed (pre-fix returns success)");
        Check(afterPubFail.ActiveCatalog == beforePubFail.ActiveCatalog && p->Publisher().Snapshot() == pubSnapBefore,
              "CE publication failure preserves active catalog pointer and publisher snapshot");
        Check(afterPubFail.ActiveCatalogPath == beforePubFail.ActiveCatalogPath &&
                  afterPubFail.ProtectionUnlocked == beforePubFail.ProtectionUnlocked &&
                  afterPubFail.IsDirty == beforePubFail.IsDirty &&
                  afterPubFail.CatalogEntries == beforePubFail.CatalogEntries,
              "CE publication failure preserves path, temporary unlock, dirty flags and list cache");
        Check(afterPubFail.StatusStringId == "error.catalogSave" &&
                  afterPubFail.LastError.has_value() &&
                  afterPubFail.LastError->Message.find("publication failed") != std::string::npos &&
                  afterPubFail.LastError->Message.find("file") != std::string::npos,
              "CE publication failure reports error.catalogSave and file-written/publication-failed diagnostic");

        // Real-style validating repository failure on invalid rotation (Save active path, not fake non-validating store)
        h.Catalogs.SaveFailure = Error{ErrorCode::InvalidField, "Rotation X invalid"};
        const auto saveFail2 = p->SaveActiveCatalog(true);
        h.Catalogs.SaveFailure.reset();
        Check(!saveFail2.HasValue() && h.StateView.Project(*p).ActiveCatalog == pubSnapBefore &&
                  h.StateView.Project(*p).ActiveCatalogPath == beforePubFail.ActiveCatalogPath,
              "CE subsequent validating failure still preserves state and publisher");
        (void)saveFail2;
    }

    if (Failures != 0)
    {
        std::cerr << Failures << " of " << Checks << " PresenterTests checks failed\n";
        return 1;
    }
    std::cout << "PresenterTests: all " << Checks << " checks passed\n";
    return 0;
}
