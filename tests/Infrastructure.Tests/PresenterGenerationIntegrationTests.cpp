#include "Application/Catalog/CatalogPublisher.h"
#include "Application/Export/ExportCoordinator.h"
#include "Application/Export/ICubemapRenderer.h"
#include "Application/Export/IImageEncoder.h"
#include "Application/Generation/GenerationJobQueue.h"
#include "Application/Generator/GeneratorPresenter.h"
#include "Application/Generator/GeneratorStateView.h"
#include "Application/Generator/IFileDialog.h"
#include "Infrastructure/Generation/StandardGenerationExecutor.h"

#include "TheStars/Core/GenerationSettings.h"
#include "TheStars/Core/Image.h"
#include "TheStars/Core/ProceduralCatalogGenerator.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
using namespace TheStars;

static_assert(!std::is_copy_constructible_v<StandardGenerationExecutor>);
static_assert(!std::is_move_constructible_v<GeneratorPresenter>);

int Failures = 0;
int Checks = 0;

void Check(bool condition, const char* message)
{
    ++Checks;
    if (!condition)
    {
        ++Failures;
        std::cerr << "PresenterGenerationIntegrationTests FAIL: " << message << '\n';
    }
}

class MemCatalogRepo final : public ICatalogRepository
{
public:
    Result<Catalog> Load(const std::filesystem::path& path) const override
    {
        const auto it = Stored.find(path.generic_string());
        if (it == Stored.end())
        {
            return Result<Catalog>::Failure(Error{ErrorCode::FileReadFailed, "Missing catalog", path});
        }
        return Result<Catalog>::Success(it->second);
    }

    Result<None> Save(const std::filesystem::path& path, const Catalog& catalog, bool) const override
    {
        Stored[path.generic_string()] = catalog;
        return Result<None>::Success();
    }

    Result<CatalogMetadata> ReadMetadata(const std::filesystem::path& path) const override
    {
        const auto loaded = Load(path);
        if (!loaded.HasValue())
        {
            return Result<CatalogMetadata>::Failure(loaded.Error());
        }
        return Result<CatalogMetadata>::Success(loaded.Value().Metadata());
    }

    Result<std::vector<CatalogMetadataEntry>> Enumerate(const std::filesystem::path&) const override
    {
        return Result<std::vector<CatalogMetadataEntry>>::Success({});
    }

    mutable std::map<std::string, Catalog> Stored;
};

class MemRecipeRepo final : public IRecipeRepository
{
public:
    Result<GenerationRecipe> Load(const std::filesystem::path& path) const override
    {
        return Result<GenerationRecipe>::Failure(Error{ErrorCode::FileReadFailed, "No recipe", path});
    }
    Result<None> Save(const std::filesystem::path&, const GenerationRecipe&, bool) const override
    {
        return Result<None>::Success();
    }
};

class MemSettingsRepo final : public ISettingsRepository
{
public:
    Result<ApplicationSettings> Load(const std::filesystem::path&) const override
    {
        return Result<ApplicationSettings>::Success(ApplicationSettings{});
    }
    Result<None> Save(const std::filesystem::path&, const ApplicationSettings&, bool) const override
    {
        return Result<None>::Success();
    }
};

class MemSessionRepo final : public ISessionRepository
{
public:
    Result<SessionState> Load(const std::filesystem::path&) const override
    {
        return Result<SessionState>::Failure(Error{ErrorCode::FileReadFailed, "No session"});
    }
    Result<None> Save(const std::filesystem::path&, const SessionState&, bool) const override
    {
        return Result<None>::Success();
    }
};

class MemDialogs final : public IFileDialog
{
public:
    Result<std::filesystem::path> OpenFile(const std::string&, const std::string&) const override
    {
        return Result<std::filesystem::path>::Failure(Error{ErrorCode::Cancelled, "Cancelled"});
    }
    Result<std::filesystem::path> SaveFile(const std::string&, const std::string&, const std::string&) const override
    {
        return Result<std::filesystem::path>::Failure(Error{ErrorCode::Cancelled, "Cancelled"});
    }
    Result<std::filesystem::path> ChooseFolder(const std::string&) const override
    {
        return Result<std::filesystem::path>::Failure(Error{ErrorCode::Cancelled, "Cancelled"});
    }
};

class MemCubeRenderer final : public ICubemapRenderer
{
public:
    Result<ImagePixels> RenderFace(CubemapFace, std::uint32_t, const RenderSettings&) const override
    {
        return Result<ImagePixels>::Failure(Error{ErrorCode::RenderInitializationFailed, "Unused in generation tests"});
    }
};

class MemImageEncoder final : public IImageEncoder
{
public:
    Result<None> EncodePng(const std::filesystem::path&, const ImagePixels&, bool) const override
    {
        return Result<None>::Failure(Error{ErrorCode::EncodingFailed, "Unused in generation tests"});
    }
};

struct RepoBundle
{
    MemCatalogRepo Catalogs;
    MemRecipeRepo Recipes;
    MemSettingsRepo Settings;
    MemSessionRepo Sessions;
    CatalogPublisher Publisher;
    MemCubeRenderer Cubes;
    MemImageEncoder Encoder;
    ExportCoordinator Exporter{Cubes, Encoder, Recipes};
    MemDialogs Dialogs;

    GeneratorPresenterDependencies MakeDeps(GenerationJobQueue& queue)
    {
        return GeneratorPresenterDependencies{
            Catalogs, Recipes, Settings, Sessions, Publisher, Exporter, Dialogs, {}, queue};
    }
};

GenerationRecipe MakeRecipe(int seed, int count, int heroes)
{
    GenerationRecipe recipe;
    recipe.Settings.Seed = seed;
    recipe.Settings.Count = count;
    recipe.Settings.HeroCount = heroes;
    return recipe;
}

bool PumpUntilGenerationLeavesRunning(GeneratorPresenter& presenter, GeneratorStateView& projector, double timeoutSeconds)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::duration<double>(timeoutSeconds);
    while (std::chrono::steady_clock::now() < deadline)
    {
        presenter.PumpGeneration();
        if (projector.Project(presenter).Generation != GenerationState::Running)
        {
            presenter.PumpGeneration();
            return true;
        }
        std::this_thread::yield();
    }
    presenter.PumpGeneration();
    return projector.Project(presenter).Generation != GenerationState::Running;
}
}

int main()
{
    GeneratorStateView projector;

    {
        RepoBundle repos;
        StandardGenerationExecutor executor;
        GenerationJobQueue queue(executor, repos.Publisher);
        GeneratorPresenter presenter(repos.MakeDeps(queue));

        const GenerationRecipe recipeA = MakeRecipe(8101, 5000, 64);
        const auto directA = ProceduralCatalogGenerator::Generate(recipeA);
        Check(directA.HasValue(), "Direct reference A generated");

        presenter.SetGenerationSettings(recipeA.Settings);
        Check(presenter.Generate().HasValue(), "Real executor presenter Generate submits recipe A");
        const std::uint64_t jobA = projector.Project(presenter).GenerationRequestId;
        Check(projector.Project(presenter).Generation == GenerationState::Running &&
                  projector.Project(presenter).CanCancel && projector.Project(presenter).CanGenerate &&
                  projector.Project(presenter).GenerationProgress == 0.0,
              "Immediately after async Generate before Pump, state is Running with CanGenerate/CanCancel");
        Check(PumpUntilGenerationLeavesRunning(presenter, projector, 20.0), "Real job A completed before timeout");
        const auto viewA = projector.Project(presenter);
        Check(viewA.Generation == GenerationState::Idle && viewA.ActiveCatalog != nullptr &&
                  viewA.ActiveCatalog->Stars() == directA.Value().Stars() &&
                  viewA.ActiveCatalog->Size() == directA.Value().Size() &&
                  viewA.ActiveCatalog->Metadata().GenerationSeed == recipeA.Settings.Seed &&
                  presenter.Publisher().Snapshot() == viewA.ActiveCatalog &&
                  viewA.StatusStringId == "status.generationComplete" &&
                  viewA.LastGenerationElapsedMs > 0.0 && viewA.GenerationProgress == 1.0 &&
                  viewA.GenerationRequestId == jobA,
              "Real executor catalog matches direct Generate A canonical records and publishes via queue on owner thread");
        std::cout << "integrationParityAElapsedMs=" << viewA.LastGenerationElapsedMs << '\n';

        const GenerationRecipe recipeB = MakeRecipe(8102, 5000, 64);
        const auto directB = ProceduralCatalogGenerator::Generate(recipeB);
        presenter.SetGenerationSettings(recipeB.Settings);
        Check(presenter.Generate().HasValue() && PumpUntilGenerationLeavesRunning(presenter, projector, 20.0),
              "Second different-seed real job completed");
        const auto viewB = projector.Project(presenter);
        Check(directB.HasValue() && viewB.ActiveCatalog != nullptr &&
                  viewB.ActiveCatalog->Stars() != directA.Value().Stars() &&
                  viewB.ActiveCatalog->Stars() == directB.Value().Stars(),
              "AC8: different seed produces controlled canonical difference matching direct generation");

        const std::filesystem::path priorPath = "mem/integration_prior.bin";
        repos.Catalogs.Stored[priorPath.generic_string()] = directA.Value();
        Check(presenter.LoadCatalog(priorPath).HasValue(), "Loaded prior catalog before stress supersession");
        const auto priorSnapshot = viewA.ActiveCatalog;

        const GenerationRecipe bigA = MakeRecipe(8201, 500000, 1024);
        const GenerationRecipe newestB = MakeRecipe(8202, 50000, 128);
        const auto directNewestB = ProceduralCatalogGenerator::Generate(newestB);
        presenter.SetGenerationSettings(bigA.Settings);
        Check(presenter.Generate().HasValue(), "Big 500k job A submitted");
        const std::uint64_t bigJobId = projector.Project(presenter).GenerationRequestId;
        presenter.SetGenerationSettings(newestB.Settings);
        Check(presenter.Generate().HasValue(), "Newest job B submitted immediately while 500k job A running");
        const std::uint64_t newestJobId = projector.Project(presenter).GenerationRequestId;
        const auto tSup0 = std::chrono::steady_clock::now();
        int sawBigAActive = 0;
        const auto loopDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (projector.Project(presenter).Generation == GenerationState::Running &&
               std::chrono::steady_clock::now() < loopDeadline)
        {
            presenter.PumpGeneration();
            const auto mid = projector.Project(presenter);
            if (mid.ActiveCatalog != nullptr && mid.ActiveCatalog->Metadata().GenerationSeed == bigA.Settings.Seed)
            {
                ++sawBigAActive;
            }
            std::this_thread::yield();
        }
        Check(PumpUntilGenerationLeavesRunning(presenter, projector, 5.0), "Superseding real jobs drained before timeout");
        const double supersedeMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - tSup0).count();
        const auto afterStress = projector.Project(presenter);
        Check(sawBigAActive == 0 && newestJobId > bigJobId &&
                  afterStress.GenerationRequestId == newestJobId &&
                  afterStress.Generation == GenerationState::Idle &&
                  afterStress.ActiveCatalog != nullptr &&
                  directNewestB.HasValue() &&
                  afterStress.ActiveCatalog->Stars() == directNewestB.Value().Stars() &&
                  afterStress.ActiveCatalog->Metadata().GenerationSeed == newestB.Settings.Seed &&
                  queue.ActiveJobId() == 0,
              "Real 500k running job superseded: stale 500k never published, only newest job canonical catalog active");
        std::cout << "integration500kSupersedeDrainMs=" << supersedeMs << '\n';
        (void)priorSnapshot;
    }

    {
        RepoBundle repos;
        std::mutex gateMutex;
        std::condition_variable gateCv;
        bool gateEntered = false;
        bool releaseGate = false;

        StandardGenerationExecutor executor([&](const GenerationRecipe& recipe, const std::atomic<bool>& flag) -> Result<Catalog> {
            if (recipe.Settings.Seed == 8301)
            {
                std::unique_lock<std::mutex> lock(gateMutex);
                gateEntered = true;
                gateCv.notify_all();
                gateCv.wait_for(lock, std::chrono::seconds(10), [&] { return releaseGate; });
            }
            return ProceduralCatalogGenerator::Generate(recipe, &flag);
        });
        GenerationJobQueue queue(executor, repos.Publisher);
        GeneratorPresenter presenter(repos.MakeDeps(queue));

        const auto priorRecipe = MakeRecipe(8300, 1000, 32);
        const auto priorCatalog = ProceduralCatalogGenerator::Generate(priorRecipe);
        Check(priorCatalog.HasValue(), "Prior reference catalog generated for gate test");
        const std::filesystem::path priorPath = "mem/gated_prior.bin";
        repos.Catalogs.Stored[priorPath.generic_string()] = priorCatalog.Value();
        presenter.LoadCatalog(priorPath);
        const auto priorSnapshot = projector.Project(presenter).ActiveCatalog;

        const GenerationRecipe gatedRecipe = MakeRecipe(8301, 2000, 32);
        presenter.SetGenerationSettings(gatedRecipe.Settings);
        Check(presenter.Generate().HasValue(), "Gated job submitted to real StandardGenerationExecutor");
        {
            std::unique_lock<std::mutex> lock(gateMutex);
            const bool enteredOk = gateCv.wait_for(lock, std::chrono::seconds(5), [&] { return gateEntered; });
            Check(enteredOk, "Worker entered custom generation gate");
        }

        bool stayedRunningAndUnchanged = true;
        for (int i = 0; i < 25; ++i)
        {
            presenter.PumpGeneration();
            presenter.SetViewportCamera(ViewportCameraState{static_cast<float>(i), 1.0F, 60.0F});
            const auto v = projector.Project(presenter);
            if (v.Generation != GenerationState::Running || v.ActiveCatalog != priorSnapshot || !v.CanCancel || !v.CanGenerate)
            {
                stayedRunningAndUnchanged = false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        Check(stayedRunningAndUnchanged,
              "Across 25 owner pumps/camera updates while worker blocked, presenter stays responsive Running and old catalog visible");

        presenter.SetGenerationSettings(MakeRecipe(8302, 2000, 32).Settings);
        presenter.CancelGeneration();
        const auto cancelled = projector.Project(presenter);
        Check(!cancelled.LastError.has_value() && cancelled.StatusStringId == "status.generationCancelled" &&
                  cancelled.Generation == GenerationState::Pending && cancelled.ActiveCatalog == priorSnapshot &&
                  cancelled.Camera.YawDegrees == 24.0F,
              "Explicit cancel during blocked real work is quiet, leaves draft Pending and keeps camera edits and catalog");

        {
            std::lock_guard<std::mutex> lock(gateMutex);
            releaseGate = true;
        }
        gateCv.notify_all();
        for (int i = 0; i < 50; ++i)
        {
            presenter.PumpGeneration();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        const auto settled = projector.Project(presenter);
        Check(settled.ActiveCatalog == priorSnapshot &&
                  settled.StatusStringId == "status.generationCancelled" &&
                  settled.Generation == GenerationState::Pending &&
                  queue.ActiveJobId() == 0,
              "After gate release and worker exit, cancelled job never overwrites active catalog or cancel status");

        presenter.ShutdownGeneration();
        Check(queue.IsShutdown() && presenter.Publisher().Snapshot() != nullptr, "Presenter ShutdownGeneration shuts down queue cleanly");
    }

    if (Failures != 0)
    {
        std::cerr << "PresenterGenerationIntegrationTests FAILED " << Failures << " of " << Checks << '\n';
        return 1;
    }
    std::cout << "PresenterGenerationIntegrationTests passed: checks=" << Checks << '\n';
    return 0;
}
