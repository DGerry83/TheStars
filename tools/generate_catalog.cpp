#include "Application/Generation/RecipeLoader.h"
#include "Infrastructure/Catalog/StrcCatalogRepository.h"
#include "Infrastructure/Persistence/JsonRecipeRepository.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"

#include "TheStars/Core/Error.h"
#include "TheStars/Core/ProceduralCatalogGenerator.h"

#include <filesystem>
#include <iostream>
#include <string_view>

namespace
{
constexpr const char* UsageLine = "Usage: TheStarsGenerate <recipe.json> <output.bin> [--overwrite]";

void PrintFailure(std::string_view prefix, const TheStars::Error& error)
{
    std::cerr << prefix;
    if (error.Field.has_value() && !error.Field->empty())
    {
        std::cerr << " [" << *error.Field << ']';
    }
    std::cerr << ": " << error.Message << '\n';
}
} // namespace

int main(int argc, char* argv[])
{
    bool overwrite = false;
    if (argc == 4 && std::string_view(argv[3]) == "--overwrite")
    {
        overwrite = true;
    }
    else if (argc != 3)
    {
        std::cerr << UsageLine << '\n';
        return 2;
    }

    if (argv[1][0] == '\0' || argv[2][0] == '\0')
    {
        std::cerr << UsageLine << '\n';
        return 2;
    }

    const std::filesystem::path recipePath(argv[1]);
    const std::filesystem::path outputPath(argv[2]);

    TheStars::WindowsFileSystem fileSystem;
    TheStars::JsonRecipeRepository recipeRepository(fileSystem);
    TheStars::RecipeLoader recipeLoader(recipeRepository);

    auto recipeResult = recipeLoader.Load(recipePath);
    if (!recipeResult.HasValue())
    {
        PrintFailure("Recipe load failed", recipeResult.Error());
        return 1;
    }

    auto existsResult = fileSystem.Exists(outputPath);
    if (!existsResult.HasValue())
    {
        PrintFailure("Output check failed", existsResult.Error());
        return 1;
    }
    if (existsResult.Value() && !overwrite)
    {
        std::cerr << "Output file already exists (pass --overwrite to replace): " << argv[2] << '\n';
        return 1;
    }

    auto generated = TheStars::ProceduralCatalogGenerator::Generate(recipeResult.Value());
    if (!generated.HasValue())
    {
        PrintFailure("Catalog generation failed", generated.Error());
        return 1;
    }

    TheStars::StrcCatalogRepository catalogRepository(fileSystem);
    auto saved = catalogRepository.Save(outputPath, generated.Value(), overwrite);
    if (!saved.HasValue())
    {
        PrintFailure("Catalog save failed", saved.Error());
        return 1;
    }

    std::cout << "Generated " << generated.Value().Size() << " stars to " << argv[2] << '\n';
    return 0;
}
