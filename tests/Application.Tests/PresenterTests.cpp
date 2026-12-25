#include "Application/Export/ExportCoordinator.h"
#include "Application/Export/ICubemapRenderer.h"
#include "Application/Export/IImageEncoder.h"
#include "Application/Generator/GeneratorPresenter.h"
#include "Application/Generator/GeneratorStateView.h"
#include "Application/Generator/GeneratorViewState.h"
#include "Application/Generator/IFileDialog.h"

#include "TheStars/Core/Color.h"
#include "TheStars/Core/Error.h"
#include "TheStars/Core/GenerationSettingsValidator.h"
#include "TheStars/Core/Image.h"
#include "TheStars/Core/MathTypes.h"
#include "TheStars/Core/ProceduralCatalogGenerator.h"
#include "TheStars/Core/StarRecord.h"

#include <deque>
#include <filesystem>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace
{
using namespace TheStars;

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

    bool UseRealGenerator = false;
    bool FailGeneration = false;
    bool ThrowInGeneration = false;
    bool FailDelete = false;
    int GenerateCalls = 0;
    std::optional<GenerationRecipe> LastGeneratedRecipe;

    Harness()
        : Exporter(CubeRenderer, Encoder, Recipes)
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
            [this](const GenerationRecipe& recipe) -> Result<Catalog> {
                ++GenerateCalls;
                LastGeneratedRecipe = recipe;
                if (ThrowInGeneration)
                {
                    throw std::runtime_error("Simulated generator crash");
                }
                if (FailGeneration)
                {
                    return Result<Catalog>::Failure(Error{ErrorCode::GenerationFailed, "Injected generation failure", std::nullopt, "seed"});
                }
                if (UseRealGenerator)
                {
                    return ProceduralCatalogGenerator::Generate(recipe);
                }
                return Result<Catalog>::Success(MakeGeneratedFromRecipe(recipe));
            }};
        return std::make_unique<GeneratorPresenter>(std::move(deps));
    }
};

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
        Check(p->Publisher().Snapshot() == nullptr, "Initial CatalogPublisher snapshot is null");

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
        Check(!p->Generate().HasValue() && h.GenerateCalls == 0, "Generate on protected catalog rejected without calling generator");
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
                  h.GenerateCalls == 0 && h.StateView.Project(*p).Generation == GenerationState::Pending &&
                  h.StateView.Project(*p).ActiveCatalog == visibleBefore && h.StateView.Project(*p).LastError.has_value(),
              "Generate with invalid draft fails InvalidSettings without calling generator or losing active catalog");
        Check(h.StateView.Project(*p).LastError->Field == std::optional<std::string>{"generation.count"} &&
                  h.StateView.Project(*p).StatusStringId == "error.invalidSettings",
              "Invalid recipe error preserves C06 field and error.invalidSettings status");

        // Valid pending Generate -> Running -> Idle and publishes new snapshot
        p->SetGenerationSettings(custom);
        const std::uint64_t reqBefore = h.StateView.Project(*p).GenerationRequestId;
        Check(p->Generate().HasValue(), "Generate with valid pending settings succeeds");
        auto afterGen = h.StateView.Project(*p);
        Check(h.GenerateCalls == 1 && h.LastGeneratedRecipe.has_value() && h.LastGeneratedRecipe->Settings.Count == 128,
              "Injected generator called once with complete draft recipe snapshot");
        Check(afterGen.Generation == GenerationState::Idle && afterGen.CatalogState == CatalogLoadState::Ready &&
                  afterGen.ActiveCatalog != visibleBefore && h.Publisher.Snapshot() == afterGen.ActiveCatalog &&
                  afterGen.ActiveStarCount == 128 && afterGen.ActiveHeroCount == 32 &&
                  afterGen.GenerationRequestId == reqBefore + 1 && afterGen.IsDirty && afterGen.ActiveCatalogPath.empty(),
              "Generate success publishes new snapshot, clears save path, marks dirty and returns Running->Idle");
        Check(afterGen.GenerationProgress == 1.0 && afterGen.LastGenerationElapsedMs >= 0.0 &&
                  !afterGen.LastError.has_value() && afterGen.Notifications.back().StringId == "status.generationComplete" &&
                  afterGen.Notifications.back().Text.rfind("Generated 128 stars in ", 0) == 0,
              "Generate success records progress, elapsed ms and exact status.generationComplete prefix");

        // Save generated catalog -> dirty cleared
        const std::filesystem::path generatedSave = dir / "generated.bin";
        Check(p->SaveCatalogAs(generatedSave, false).HasValue() && !h.StateView.Project(*p).IsDirty &&
                  h.StateView.Project(*p).ActiveCatalogPath == generatedSave,
              "SaveCatalogAs of generated catalog saves via CatalogSaver and clears dirty flag");

        // Generation failure and exception preserve previous active catalog and return Running -> Idle
        const auto beforeGenFail = h.StateView.Project(*p).ActiveCatalog;
        GenerationSettings nextSettings = custom;
        nextSettings.Seed = 777;
        p->SetGenerationSettings(nextSettings);
        h.FailGeneration = true;
        auto failedGen = p->Generate();
        Check(!failedGen.HasValue() && failedGen.Error().Code == ErrorCode::GenerationFailed &&
                  h.StateView.Project(*p).Generation == GenerationState::Idle &&
                  h.StateView.Project(*p).ActiveCatalog == beforeGenFail &&
                  h.Publisher.Snapshot() == beforeGenFail &&
                  h.StateView.Project(*p).LastError->Code == ErrorCode::GenerationFailed,
              "Generator failure returns to Idle and preserves active catalog and publisher snapshot");

        h.FailGeneration = false;
        h.ThrowInGeneration = true;
        auto thrownGen = p->Generate();
        Check(!thrownGen.HasValue() && thrownGen.Error().Code == ErrorCode::GenerationFailed &&
                  h.StateView.Project(*p).Generation == GenerationState::Idle &&
                  h.StateView.Project(*p).ActiveCatalog == beforeGenFail,
              "Throwing generator caught inside presenter and returns GenerationFailed without changing catalog");
    }

    // Default generator callback invokes real C17 ProceduralCatalogGenerator
    {
        Harness h;
        auto p = h.MakePresenter();
        GenerationSettings small = SmallValidSettings();
        small.Count = 64;
        small.HeroCount = 16;
        p->SetGenerationSettings(small);
        GeneratorPresenterDependencies deps{
            h.Catalogs, h.Recipes, h.SettingsRepo, h.Sessions, h.Publisher, h.Exporter, h.Dialogs, {}, {}};
        GeneratorPresenter defaultGenPresenter(std::move(deps));
        defaultGenPresenter.SetGenerationSettings(small);
        Check(defaultGenPresenter.Generate().HasValue(), "Default GenerateCatalog callback runs real C17 generator");
        auto view = h.StateView.Project(defaultGenPresenter);
        Check(view.ActiveCatalog != nullptr && view.ActiveCatalog->Size() == 64 &&
                  view.ActiveCatalog->Metadata().HeroCount == 16 &&
                  view.ActiveCatalog->Metadata().Origin == CatalogOrigin::Procedural &&
                  !view.ActiveCatalog->Metadata().ReadOnly,
              "Real C17 generator produced 64 procedural stars and 16 heroes published through CatalogPublisher");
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

    if (Failures != 0)
    {
        std::cerr << Failures << " of " << Checks << " PresenterTests checks failed\n";
        return 1;
    }
    std::cout << "PresenterTests: all " << Checks << " checks passed\n";
    return 0;
}
