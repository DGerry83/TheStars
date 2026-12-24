#include "Application/Generation/IRecipeRepository.h"
#include "Application/Generation/RecipeLoader.h"
#include "Application/Generation/RecipeSaver.h"

#include "TheStars/Core/Error.h"
#include "TheStars/Core/GenerationSettings.h"
#include "TheStars/Core/Result.h"

#include <filesystem>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{
using namespace TheStars;

int Failures = 0;
int Checks = 0;

void Check(bool condition, const char* message)
{
    ++Checks;
    if (!condition)
    {
        ++Failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

struct RecordedSave
{
    std::filesystem::path Path;
    GenerationRecipe Recipe;
    bool Overwrite = false;
};

class FakeRecipeRepository final : public IRecipeRepository
{
public:
    Result<GenerationRecipe> Load(const std::filesystem::path& path) const override
    {
        LoadCalls.push_back(path);
        if (LoadFailure.has_value())
        {
            return Result<GenerationRecipe>::Failure(*LoadFailure);
        }
        return Result<GenerationRecipe>::Success(ValueToReturn);
    }

    Result<None> Save(
        const std::filesystem::path& path,
        const GenerationRecipe& recipe,
        bool overwrite) const override
    {
        SaveCalls.push_back(RecordedSave{path, recipe, overwrite});
        if (SaveFailure.has_value())
        {
            return Result<None>::Failure(*SaveFailure);
        }
        return Result<None>::Success();
    }

    mutable std::vector<std::filesystem::path> LoadCalls;
    mutable std::vector<RecordedSave> SaveCalls;
    GenerationRecipe ValueToReturn{};
    std::optional<Error> LoadFailure;
    std::optional<Error> SaveFailure;
};
} // namespace

int main()
{
    const std::filesystem::path dir = std::filesystem::path("virtual") / "recipes";
    const std::filesystem::path pathA = dir / "a.recipe.json";
    const std::filesystem::path pathB = dir / "b.recipe.json";

    {
        FakeRecipeRepository repo;
        repo.ValueToReturn = GenerationRecipe{};
        RecipeLoader loader(repo);
        auto loaded = loader.Load(pathA);
        Check(loaded.HasValue() && loaded.Value() == GenerationRecipe{}, "Loader returns valid repository recipe unchanged");
        Check(repo.LoadCalls.size() == 1 && repo.LoadCalls[0] == pathA, "Loader calls repository Load with exact path");

        repo.ValueToReturn.Settings.Count = 0;
        auto invalidCount = loader.Load(pathA);
        Check(!invalidCount.HasValue() && invalidCount.Error().Code == ErrorCode::InvalidSettings,
              "Loader revalidates C06 and rejects invalid Count from fake repository");
        Check(invalidCount.Error().Field == std::optional<std::string>{"generation.count"},
              "Loader C06 failure preserves field generation.count");
        Check(invalidCount.Error().Path == std::optional<std::filesystem::path>{pathA},
              "Loader C06 failure sets Path on error");

        repo.ValueToReturn = GenerationRecipe{};
        repo.ValueToReturn.Settings.MinMagnitude = 3.0F;
        repo.ValueToReturn.Settings.MaxMagnitude = 4.0F;
        auto invalidCross = loader.Load(pathA);
        Check(!invalidCross.HasValue() && invalidCross.Error().Code == ErrorCode::InvalidSettings &&
                  invalidCross.Error().Field == std::optional<std::string>{"generation.maxMagnitude"},
              "Loader rejects cross-field magnitude separation failure via C06");

        const Error repoError{ErrorCode::FileReadFailed, "Fake read failed", pathB, std::nullopt, std::nullopt, 5};
        repo.LoadFailure = repoError;
        auto failedLoad = loader.Load(pathB);
        Check(!failedLoad.HasValue() && failedLoad.Error() == repoError,
              "Loader propagates repository Load error unchanged");
    }

    {
        FakeRecipeRepository repo;
        RecipeSaver saver(repo);
        const GenerationRecipe recipe{};

        auto defaultSave = saver.Save(pathA, recipe);
        Check(defaultSave.HasValue() && repo.SaveCalls.size() == 1,
              "Saver default Save succeeds and calls repository once");
        Check(repo.SaveCalls.back().Overwrite == true && repo.SaveCalls.back().Recipe == recipe &&
                  repo.SaveCalls.back().Path == pathA,
              "Saver default overwrite=true is forwarded to repository");

        auto noOverwrite = saver.Save(pathB, recipe, false);
        Check(noOverwrite.HasValue() && repo.SaveCalls.size() == 2 && repo.SaveCalls.back().Overwrite == false,
              "Saver explicit overwrite=false is forwarded to repository");

        const std::size_t beforeInvalid = repo.SaveCalls.size();
        GenerationRecipe badCount = recipe;
        badCount.Settings.Count = 0;
        auto failedCount = saver.Save(pathA, badCount);
        Check(!failedCount.HasValue() && failedCount.Error().Code == ErrorCode::InvalidSettings &&
                  failedCount.Error().Field == std::optional<std::string>{"generation.count"},
              "Saver rejects invalid Count before repository call");
        Check(repo.SaveCalls.size() == beforeInvalid, "Invalid save never calls repository Save");

        GenerationRecipe badHero = recipe;
        badHero.Settings.Count = 100;
        badHero.Settings.HeroCount = 30;
        auto failedHero = saver.Save(pathA, badHero);
        Check(!failedHero.HasValue() && failedHero.Error().Code == ErrorCode::InvalidSettings &&
                  failedHero.Error().Field == std::optional<std::string>{"generation.heroCount"},
              "Saver rejects HeroCount > Count/4 via C06");
        Check(repo.SaveCalls.size() == beforeInvalid, "Cross-field invalid save never calls repository Save");

        GenerationRecipe badSchema = recipe;
        badSchema.SchemaVersion = 2;
        auto failedSchema = saver.Save(pathA, badSchema);
        Check(!failedSchema.HasValue() && failedSchema.Error().Code == ErrorCode::InvalidSettings &&
                  failedSchema.Error().Field == std::optional<std::string>{"recipe.schemaVersion"},
              "Saver rejects non-v1 recipe SchemaVersion via C06");

        GenerationRecipe nonFinite = recipe;
        nonFinite.Settings.Clustering = std::numeric_limits<float>::quiet_NaN();
        auto failedNaN = saver.Save(pathA, nonFinite);
        Check(!failedNaN.HasValue() && failedNaN.Error().Code == ErrorCode::InvalidSettings,
              "Saver rejects non-finite float setting before save");

        const Error writeError{ErrorCode::FileWriteFailed, "Disk full", pathA, std::string("overwrite"), std::nullopt, 112};
        repo.SaveFailure = writeError;
        auto failedRepoSave = saver.Save(pathA, recipe, false);
        Check(!failedRepoSave.HasValue() && failedRepoSave.Error() == writeError,
              "Saver propagates repository Save error unchanged");
        Check(repo.SaveCalls.size() == beforeInvalid + 1 && repo.SaveCalls.back().Overwrite == false,
              "Valid save with overwrite=false reaches repository once");
    }

    if (Failures != 0)
    {
        std::cerr << Failures << " of " << Checks << " RecipeTests checks failed\n";
        return 1;
    }
    std::cout << "RecipeTests: all " << Checks << " checks passed\n";
    return 0;
}
