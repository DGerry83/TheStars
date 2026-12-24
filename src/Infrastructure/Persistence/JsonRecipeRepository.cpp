#include "Infrastructure/Persistence/JsonRecipeRepository.h"

#include "Application/Persistence/IFileSystem.h"

#include "TheStars/Core/GenerationSettingsValidator.h"

#include <nlohmann/json.hpp>

#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <optional>
#include <string>
#include <utility>

namespace TheStars
{
namespace
{
using nlohmann::json;

struct IntField
{
    const char* Key;
    int GenerationSettings::* Member;
};

struct FloatField
{
    const char* Key;
    float GenerationSettings::* Member;
};

constexpr IntField kIntFields[] = {
    {"generation.algorithmVersion", &GenerationSettings::AlgorithmVersion},
    {"generation.seed", &GenerationSettings::Seed},
    {"generation.count", &GenerationSettings::Count},
    {"generation.heroCount", &GenerationSettings::HeroCount},
};

constexpr FloatField kFloatFields[] = {
    {"generation.minMagnitude", &GenerationSettings::MinMagnitude},
    {"generation.maxMagnitude", &GenerationSettings::MaxMagnitude},
    {"generation.mainSequenceStrength", &GenerationSettings::MainSequenceStrength},
    {"generation.redGiantFrequency", &GenerationSettings::RedGiantFrequency},
    {"generation.colorSaturation", &GenerationSettings::ColorSaturation},
    {"generation.magnitudeBias", &GenerationSettings::MagnitudeBias},
    {"generation.populationBias", &GenerationSettings::PopulationBias},
    {"generation.clustering", &GenerationSettings::Clustering},
    {"generation.discFlatness", &GenerationSettings::DiscFlatness},
    {"generation.discFalloff", &GenerationSettings::DiscFalloff},
    {"generation.bandBoost", &GenerationSettings::BandBoost},
    {"generation.bandSharpness", &GenerationSettings::BandSharpness},
    {"generation.bulgeIntensity", &GenerationSettings::BulgeIntensity},
    {"generation.bulgeWidth", &GenerationSettings::BulgeWidth},
    {"generation.bulgeHeight", &GenerationSettings::BulgeHeight},
    {"generation.bulgeSoftness", &GenerationSettings::BulgeSoftness},
    {"generation.bulgeNoiseScale", &GenerationSettings::BulgeNoiseScale},
    {"generation.bulgeNoiseStrength", &GenerationSettings::BulgeNoiseStrength},
};

Error MakeError(
    ErrorCode code,
    std::string field,
    std::string message,
    const std::filesystem::path& path)
{
    Error error{code, std::move(message), path};
    error.Field = std::move(field);
    return error;
}

Result<GenerationRecipe> FailRecipe(
    ErrorCode code,
    const std::string& field,
    const std::string& message,
    const std::filesystem::path& path)
{
    return Result<GenerationRecipe>::Failure(MakeError(code, field, message, path));
}

bool IsKnownSettingsKey(const std::string& key)
{
    for (const IntField& field : kIntFields)
    {
        if (key == field.Key)
        {
            return true;
        }
    }
    for (const FloatField& field : kFloatFields)
    {
        if (key == field.Key)
        {
            return true;
        }
    }
    return false;
}

std::optional<std::uint64_t> IntegerValue(const json& value)
{
    if (!value.is_number_integer())
    {
        return std::nullopt;
    }
    if (value.is_number_unsigned())
    {
        return value.get<std::uint64_t>();
    }
    const auto signedValue = value.get<std::int64_t>();
    return static_cast<std::uint64_t>(signedValue);
}

bool TryReadInt(const json& obj, const char* key, int& out)
{
    const json& value = obj.at(key);
    if (!value.is_number_integer())
    {
        return false;
    }
    if (value.is_number_unsigned())
    {
        const std::uint64_t u = value.get<std::uint64_t>();
        if (u > static_cast<std::uint64_t>(std::numeric_limits<int>::max()))
        {
            return false;
        }
        out = static_cast<int>(u);
        return true;
    }
    const std::int64_t s = value.get<std::int64_t>();
    if (s < static_cast<std::int64_t>(std::numeric_limits<int>::min())
        || s > static_cast<std::int64_t>(std::numeric_limits<int>::max()))
    {
        return false;
    }
    out = static_cast<int>(s);
    return true;
}

bool TryReadFloat(const json& obj, const char* key, float& out)
{
    const json& value = obj.at(key);
    if (!value.is_number() || value.is_boolean())
    {
        return false;
    }
    double d = 0.0;
    try
    {
        d = value.get<double>();
    }
    catch (const nlohmann::json::exception&)
    {
        return false;
    }
    constexpr double MaxFloat = static_cast<double>(std::numeric_limits<float>::max());
    if (!std::isfinite(d) || d < -MaxFloat || d > MaxFloat)
    {
        return false;
    }
    const float f = static_cast<float>(d);
    if (!std::isfinite(f))
    {
        return false;
    }
    out = f;
    return true;
}

json FloatToJson(float value)
{
    char buffer[64];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    std::string text(buffer, result.ptr);
    if (text.find_first_of(".eE") == std::string::npos)
    {
        text += ".0";
    }
    return json::parse(text);
}

Result<None> ValidateRecipeOrError(const GenerationRecipe& recipe, const std::filesystem::path& path)
{
    const ValidationReport report = GenerationSettingsValidator::Validate(recipe);
    if (report.HasErrors())
    {
        Error error = report.Errors.front();
        error.Path = path;
        return Result<None>::Failure(std::move(error));
    }
    return Result<None>::Success();
}
} // namespace

JsonRecipeRepository::JsonRecipeRepository(IFileSystem& fileSystem) noexcept
    : FileSystem_(&fileSystem)
{
}

Result<GenerationRecipe> JsonRecipeRepository::Load(const std::filesystem::path& path) const
{
    auto readResult = FileSystem_->Read(path);
    if (!readResult.HasValue())
    {
        return Result<GenerationRecipe>::Failure(readResult.Error());
    }

    const std::string text(
        reinterpret_cast<const char*>(readResult.Value().data()),
        readResult.Value().size());

    try
    {
        const json root = json::parse(text, nullptr, true, true);

        if (!root.is_object())
        {
            return FailRecipe(ErrorCode::InvalidSettings, "recipe", "Recipe root must be a JSON object.", path);
        }

        for (auto it = root.begin(); it != root.end(); ++it)
        {
            const std::string key = it.key();
            if (key != "schemaVersion" && key != "algorithmVersion" && key != "settings")
            {
                return FailRecipe(ErrorCode::InvalidSettings, key, "Unknown root recipe field.", path);
            }
        }
        for (const char* requiredKey : {"schemaVersion", "algorithmVersion", "settings"})
        {
            if (!root.contains(requiredKey))
            {
                return FailRecipe(ErrorCode::InvalidSettings, requiredKey, "Missing required root recipe field.", path);
            }
        }

        if (!root.at("schemaVersion").is_number_integer())
        {
            return FailRecipe(ErrorCode::InvalidSettings, "schemaVersion", "schemaVersion must be an integer.", path);
        }
        const std::optional<std::uint64_t> schemaInt = IntegerValue(root.at("schemaVersion"));
        if (!schemaInt.has_value() || schemaInt.value() != 1ULL)
        {
            return FailRecipe(ErrorCode::UnsupportedVersion, "recipe.schemaVersion",
                              "Unsupported recipe schema version; only schema version 1 is supported.", path);
        }

        if (!root.at("algorithmVersion").is_number_integer())
        {
            return FailRecipe(ErrorCode::InvalidSettings, "algorithmVersion", "algorithmVersion must be an integer.", path);
        }
        const std::optional<std::uint64_t> rootAlgoInt = IntegerValue(root.at("algorithmVersion"));
        if (!rootAlgoInt.has_value() || rootAlgoInt.value() != 1ULL)
        {
            return FailRecipe(ErrorCode::UnsupportedVersion, "recipe.algorithmVersion",
                              "Unsupported recipe algorithm version; only algorithm version 1 is supported.", path);
        }

        if (!root.at("settings").is_object())
        {
            return FailRecipe(ErrorCode::InvalidSettings, "settings", "settings must be a JSON object.", path);
        }
        const json& settingsJson = root.at("settings");
        for (auto it = settingsJson.begin(); it != settingsJson.end(); ++it)
        {
            if (!IsKnownSettingsKey(it.key()))
            {
                return FailRecipe(ErrorCode::InvalidSettings, it.key(), "Unknown generation settings field.", path);
            }
        }
        for (const IntField& field : kIntFields)
        {
            if (!settingsJson.contains(field.Key))
            {
                return FailRecipe(ErrorCode::InvalidSettings, field.Key, "Missing required generation settings field.", path);
            }
        }
        for (const FloatField& field : kFloatFields)
        {
            if (!settingsJson.contains(field.Key))
            {
                return FailRecipe(ErrorCode::InvalidSettings, field.Key, "Missing required generation settings field.", path);
            }
        }

        GenerationRecipe recipe;
        int settingsAlgo = 0;
        if (!TryReadInt(settingsJson, "generation.algorithmVersion", settingsAlgo))
        {
            return FailRecipe(ErrorCode::InvalidSettings, "generation.algorithmVersion",
                              "generation.algorithmVersion must be a 32-bit integer.", path);
        }
        if (settingsAlgo != 1)
        {
            return FailRecipe(ErrorCode::UnsupportedVersion, "recipe.algorithmVersion",
                              "Unsupported settings algorithm version; only algorithm version 1 is supported.", path);
        }
        recipe.AlgorithmVersion = static_cast<int>(rootAlgoInt.value());
        recipe.SchemaVersion = static_cast<int>(schemaInt.value());
        recipe.Settings.AlgorithmVersion = settingsAlgo;
        if (recipe.AlgorithmVersion != recipe.Settings.AlgorithmVersion)
        {
            return FailRecipe(ErrorCode::UnsupportedVersion, "recipe.algorithmVersion",
                              "Recipe algorithm version does not match settings algorithm version.", path);
        }

        for (const IntField& field : kIntFields)
        {
            if (field.Member == &GenerationSettings::AlgorithmVersion)
            {
                continue;
            }
            if (!TryReadInt(settingsJson, field.Key, recipe.Settings.*(field.Member)))
            {
                return FailRecipe(ErrorCode::InvalidSettings, field.Key,
                                  "Integer setting must be a 32-bit integer value.", path);
            }
        }
        for (const FloatField& field : kFloatFields)
        {
            if (!TryReadFloat(settingsJson, field.Key, recipe.Settings.*(field.Member)))
            {
                return FailRecipe(ErrorCode::InvalidSettings, field.Key,
                                  "Float setting must be a finite number value.", path);
            }
        }

        const Result<None> validation = ValidateRecipeOrError(recipe, path);
        if (!validation.HasValue())
        {
            return Result<GenerationRecipe>::Failure(validation.Error());
        }
        return Result<GenerationRecipe>::Success(recipe);
    }
    catch (const nlohmann::json::exception&)
    {
        return FailRecipe(ErrorCode::InvalidSettings, "schemaVersion", "Malformed recipe JSON document.", path);
    }
}

Result<None> JsonRecipeRepository::Save(
    const std::filesystem::path& path,
    const GenerationRecipe& recipe,
    bool overwrite) const
{
    const Result<None> validation = ValidateRecipeOrError(recipe, path);
    if (!validation.HasValue())
    {
        return validation;
    }

    try
    {
        json root;
        root["schemaVersion"] = recipe.SchemaVersion;
        root["algorithmVersion"] = recipe.AlgorithmVersion;
        for (const IntField& field : kIntFields)
        {
            root["settings"][field.Key] = recipe.Settings.*(field.Member);
        }
        for (const FloatField& field : kFloatFields)
        {
            root["settings"][field.Key] = FloatToJson(recipe.Settings.*(field.Member));
        }

        std::string text = root.dump(2);
        text.push_back('\n');

        ByteSpanOwner bytes(text.size());
        std::memcpy(bytes.data(), text.data(), text.size());
        return FileSystem_->WriteAtomic(path, bytes, overwrite);
    }
    catch (const nlohmann::json::exception&)
    {
        return Result<None>::Failure(
            MakeError(ErrorCode::InvalidSettings, "schemaVersion", "Failed to encode recipe JSON.", path));
    }
}
} // namespace TheStars
