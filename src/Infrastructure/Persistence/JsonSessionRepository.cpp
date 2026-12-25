#include "Infrastructure/Persistence/JsonSessionRepository.h"

#include "Application/Persistence/IFileSystem.h"
#include "Application/Session/SessionStateValidator.h"

#include "TheStars/Core/GenerationSettings.h"
#include "TheStars/Core/RenderSettings.h"
#include "TheStars/Core/SettingDescriptor.h"

#include <nlohmann/json.hpp>

#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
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

struct RenderFloatField
{
    const char* Key;
    float RenderSettings::* Member;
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

constexpr RenderFloatField kRenderFloatFields[] = {
    {"render.exposure", &RenderSettings::Exposure},
    {"render.angularSigma", &RenderSettings::AngularSigma},
    {"render.legacyPixelSigma", &RenderSettings::LegacyPixelSigma},
    {"render.bloomThreshold", &RenderSettings::BloomThreshold},
    {"render.bloomIntensity", &RenderSettings::BloomIntensity},
    {"render.extinctionPreview", &RenderSettings::ExtinctionPreview},
    {"render.dimmingPreview", &RenderSettings::DimmingPreview},
};

constexpr const char* kRenderEnumKeys[] = {
    "render.starSizeMode",
    "render.bloomMode",
    "render.toneMapping",
    "render.outputTransform",
};

constexpr const char* kAllowedRootKeys[] = {
    "schemaVersion",
    "algorithmVersion",
    "camera",
    "activeCatalogPath",
    "rotation",
    "renderSettings",
    "recipe",
};

constexpr const char* kRequiredRootKeys[] = {
    "schemaVersion",
    "algorithmVersion",
    "camera",
    "activeCatalogPath",
    "renderSettings",
    "recipe",
};

constexpr const char* kCameraKeys[] = {"yawDegrees", "pitchDegrees", "verticalFovDegrees"};
constexpr const char* kRotationKeys[] = {"x", "y", "z"};
constexpr const char* kRecipeRootKeys[] = {"schemaVersion", "algorithmVersion", "settings"};

Error MakeError(ErrorCode code, std::string field, std::string message, const std::filesystem::path& path)
{
    Error error{code, std::move(message), path};
    error.Field = std::move(field);
    return error;
}

Result<SessionState> FailSession(
    ErrorCode code,
    const std::string& field,
    const std::string& message,
    const std::filesystem::path& path)
{
    return Result<SessionState>::Failure(MakeError(code, field, message, path));
}

template <std::size_t N>
bool KeyInList(std::string_view key, const char* const (&list)[N])
{
    for (const char* item : list)
    {
        if (key == item)
        {
            return true;
        }
    }
    return false;
}

bool IsKnownSettingsKey(std::string_view key)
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

bool IsKnownRenderKey(std::string_view key)
{
    for (const RenderFloatField& field : kRenderFloatFields)
    {
        if (key == field.Key)
        {
            return true;
        }
    }
    for (const char* enumKey : kRenderEnumKeys)
    {
        if (key == enumKey)
        {
            return true;
        }
    }
    return false;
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

bool IsIntegerValueEqual(const json& value, std::int64_t expected)
{
    if (!value.is_number_integer())
    {
        return false;
    }
    if (value.is_number_unsigned())
    {
        return value.get<std::uint64_t>() == static_cast<std::uint64_t>(expected);
    }
    return value.get<std::int64_t>() == expected;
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

std::optional<std::filesystem::path> PathFromUtf8(const std::string& utf8)
{
    if (utf8.find('\0') != std::string::npos)
    {
        return std::nullopt;
    }
    try
    {
        std::u8string u8(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size());
        return std::filesystem::path(u8);
    }
    catch (const std::exception&)
    {
        return std::nullopt;
    }
}

std::optional<std::string> PathToUtf8(const std::filesystem::path& path)
{
    try
    {
        const std::u8string u8 = path.u8string();
        return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
    }
    catch (const std::exception&)
    {
        return std::nullopt;
    }
}

int GenerationDescriptorCount()
{
    int count = 0;
    for (const SettingDescriptor& descriptor : AllSettingDescriptors())
    {
        if (std::string_view(descriptor.Id).rfind("generation.", 0) == 0)
        {
            ++count;
        }
    }
    return count;
}

json BuildRecipeJson(const GenerationRecipe& recipe)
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
    return root;
}

Result<GenerationRecipe> ReadRecipeJson(const json& root, const std::filesystem::path& path)
{
    if (!root.is_object())
    {
        return Result<GenerationRecipe>::Failure(
            MakeError(ErrorCode::InvalidSettings, "recipe", "Session recipe must be a JSON object.", path));
    }
    for (auto it = root.begin(); it != root.end(); ++it)
    {
        if (!KeyInList(it.key(), kRecipeRootKeys))
        {
            return Result<GenerationRecipe>::Failure(
                MakeError(ErrorCode::InvalidSettings, "recipe." + it.key(), "Unknown recipe field in session.", path));
        }
    }
    for (const char* key : kRecipeRootKeys)
    {
        if (!root.contains(key))
        {
            return Result<GenerationRecipe>::Failure(
                MakeError(ErrorCode::InvalidSettings, "recipe." + std::string(key), "Missing recipe field in session.", path));
        }
    }

    if (!root.at("schemaVersion").is_number_integer())
    {
        return Result<GenerationRecipe>::Failure(
            MakeError(ErrorCode::InvalidSettings, "recipe.schemaVersion", "Recipe schemaVersion must be an integer.", path));
    }
    if (!IsIntegerValueEqual(root.at("schemaVersion"), 1))
    {
        return Result<GenerationRecipe>::Failure(
            MakeError(ErrorCode::UnsupportedVersion, "recipe.schemaVersion", "Unsupported recipe schema version; only version 1 is supported.", path));
    }

    if (!root.at("algorithmVersion").is_number_integer())
    {
        return Result<GenerationRecipe>::Failure(
            MakeError(ErrorCode::InvalidSettings, "recipe.algorithmVersion", "Recipe algorithmVersion must be an integer.", path));
    }
    if (!IsIntegerValueEqual(root.at("algorithmVersion"), 1))
    {
        return Result<GenerationRecipe>::Failure(
            MakeError(ErrorCode::UnsupportedVersion, "recipe.algorithmVersion", "Unsupported recipe algorithm version; only version 1 is supported.", path));
    }

    const json& settingsJson = root.at("settings");
    if (!settingsJson.is_object())
    {
        return Result<GenerationRecipe>::Failure(
            MakeError(ErrorCode::InvalidSettings, "recipe.settings", "Recipe settings must be a JSON object.", path));
    }
    for (auto it = settingsJson.begin(); it != settingsJson.end(); ++it)
    {
        if (!IsKnownSettingsKey(it.key()))
        {
            return Result<GenerationRecipe>::Failure(
                MakeError(ErrorCode::InvalidSettings, it.key(), "Unknown generation settings key in recipe.", path));
        }
    }
    for (const IntField& field : kIntFields)
    {
        if (!settingsJson.contains(field.Key))
        {
            return Result<GenerationRecipe>::Failure(
                MakeError(ErrorCode::InvalidSettings, field.Key, "Missing generation settings key in recipe.", path));
        }
    }
    for (const FloatField& field : kFloatFields)
    {
        if (!settingsJson.contains(field.Key))
        {
            return Result<GenerationRecipe>::Failure(
                MakeError(ErrorCode::InvalidSettings, field.Key, "Missing generation settings key in recipe.", path));
        }
    }

    GenerationRecipe recipe;
    int settingsAlgo = 0;
    if (!TryReadInt(settingsJson, "generation.algorithmVersion", settingsAlgo))
    {
        return Result<GenerationRecipe>::Failure(
            MakeError(ErrorCode::InvalidSettings, "generation.algorithmVersion", "generation.algorithmVersion must be a 32-bit integer.", path));
    }
    if (settingsAlgo != 1)
    {
        return Result<GenerationRecipe>::Failure(
            MakeError(ErrorCode::UnsupportedVersion, "recipe.algorithmVersion", "Unsupported settings algorithm version; only version 1 is supported.", path));
    }

    recipe.SchemaVersion = 1;
    recipe.AlgorithmVersion = 1;
    recipe.Settings.AlgorithmVersion = settingsAlgo;

    for (const IntField& field : kIntFields)
    {
        if (field.Member == &GenerationSettings::AlgorithmVersion)
        {
            continue;
        }
        if (!TryReadInt(settingsJson, field.Key, recipe.Settings.*(field.Member)))
        {
            return Result<GenerationRecipe>::Failure(
                MakeError(ErrorCode::InvalidSettings, field.Key, "Integer generation setting must be a 32-bit integer.", path));
        }
    }
    for (const FloatField& field : kFloatFields)
    {
        if (!TryReadFloat(settingsJson, field.Key, recipe.Settings.*(field.Member)))
        {
            return Result<GenerationRecipe>::Failure(
                MakeError(ErrorCode::InvalidSettings, field.Key, "Float generation setting must be a finite number.", path));
        }
    }
    return Result<GenerationRecipe>::Success(recipe);
}
} // namespace

JsonSessionRepository::JsonSessionRepository(IFileSystem& fileSystem) noexcept
    : FileSystem_(&fileSystem)
{
}

Result<SessionState> JsonSessionRepository::Load(const std::filesystem::path& path) const
{
    if (path.empty())
    {
        return Result<SessionState>::Failure(
            Error{ErrorCode::InvalidInput, "File path is empty", path});
    }

    auto readResult = FileSystem_->Read(path);
    if (!readResult.HasValue())
    {
        return Result<SessionState>::Failure(readResult.Error());
    }

    const std::string text(
        reinterpret_cast<const char*>(readResult.Value().data()),
        readResult.Value().size());

    try
    {
        const json root = json::parse(text, nullptr, true, true);
        if (!root.is_object())
        {
            return FailSession(ErrorCode::InvalidSettings, "schemaVersion", "Session root must be a JSON object.", path);
        }
        for (auto it = root.begin(); it != root.end(); ++it)
        {
            if (!KeyInList(it.key(), kAllowedRootKeys))
            {
                return FailSession(ErrorCode::InvalidSettings, it.key(), "Unknown session root key.", path);
            }
        }
        for (const char* key : kRequiredRootKeys)
        {
            if (!root.contains(key))
            {
                return FailSession(ErrorCode::InvalidSettings, key, "Missing required session root key.", path);
            }
        }

        if (!root.at("schemaVersion").is_number_integer())
        {
            return FailSession(ErrorCode::InvalidSettings, "schemaVersion", "Session schemaVersion must be an integer.", path);
        }
        if (!IsIntegerValueEqual(root.at("schemaVersion"), 1))
        {
            return FailSession(ErrorCode::UnsupportedVersion, "schemaVersion",
                               "Unsupported session schema version; only schema version 1 is supported.", path);
        }

        if (!root.at("algorithmVersion").is_number_integer())
        {
            return FailSession(ErrorCode::InvalidSettings, "algorithmVersion", "Session algorithmVersion must be an integer.", path);
        }
        if (!IsIntegerValueEqual(root.at("algorithmVersion"), 1))
        {
            return FailSession(ErrorCode::UnsupportedVersion, "algorithmVersion",
                               "Unsupported session algorithm version; only algorithm version 1 is supported.", path);
        }

        SessionState session;
        session.SchemaVersion = 1;
        session.AlgorithmVersion = 1;

        const json& cameraJson = root.at("camera");
        if (!cameraJson.is_object())
        {
            return FailSession(ErrorCode::InvalidSettings, "camera", "Session camera must be a JSON object.", path);
        }
        for (auto it = cameraJson.begin(); it != cameraJson.end(); ++it)
        {
            if (!KeyInList(it.key(), kCameraKeys))
            {
                return FailSession(ErrorCode::InvalidSettings, "camera." + it.key(), "Unknown session camera key.", path);
            }
        }
        for (const char* key : kCameraKeys)
        {
            if (!cameraJson.contains(key))
            {
                return FailSession(ErrorCode::InvalidSettings, "camera." + std::string(key), "Missing session camera key.", path);
            }
        }
        if (!TryReadFloat(cameraJson, "yawDegrees", session.ViewportCamera.YawDegrees))
        {
            return FailSession(ErrorCode::InvalidSettings, "camera.yawDegrees", "camera.yawDegrees must be a finite number.", path);
        }
        if (!TryReadFloat(cameraJson, "pitchDegrees", session.ViewportCamera.PitchDegrees))
        {
            return FailSession(ErrorCode::InvalidSettings, "camera.pitchDegrees", "camera.pitchDegrees must be a finite number.", path);
        }
        if (!TryReadFloat(cameraJson, "verticalFovDegrees", session.ViewportCamera.VerticalFovDegrees))
        {
            return FailSession(ErrorCode::InvalidSettings, "camera.verticalFovDegrees", "camera.verticalFovDegrees must be a finite number.", path);
        }

        const json& pathJson = root.at("activeCatalogPath");
        if (!pathJson.is_string())
        {
            return FailSession(ErrorCode::InvalidSettings, "activeCatalogPath", "activeCatalogPath must be a string.", path);
        }
        const auto catalogPath = PathFromUtf8(pathJson.get<std::string>());
        if (!catalogPath.has_value())
        {
            return FailSession(ErrorCode::InvalidSettings, "activeCatalogPath", "activeCatalogPath must be valid UTF-8 without NUL.", path);
        }
        session.ActiveCatalogPath = catalogPath.value();

        if (root.contains("rotation"))
        {
            const json& rotationJson = root.at("rotation");
            if (!rotationJson.is_object())
            {
                return FailSession(ErrorCode::InvalidSettings, "rotation", "Session rotation must be a JSON object.", path);
            }
            for (auto it = rotationJson.begin(); it != rotationJson.end(); ++it)
            {
                if (!KeyInList(it.key(), kRotationKeys))
                {
                    return FailSession(ErrorCode::InvalidSettings, "rotation." + it.key(), "Unknown session rotation key.", path);
                }
            }
            for (const char* key : kRotationKeys)
            {
                if (!rotationJson.contains(key))
                {
                    return FailSession(ErrorCode::InvalidSettings, "rotation." + std::string(key), "Missing session rotation key.", path);
                }
            }
            if (!TryReadFloat(rotationJson, "x", session.Rotation.X))
            {
                return FailSession(ErrorCode::InvalidSettings, "rotation.x", "Rotation x must be a finite number.", path);
            }
            if (!TryReadFloat(rotationJson, "y", session.Rotation.Y))
            {
                return FailSession(ErrorCode::InvalidSettings, "rotation.y", "Rotation y must be a finite number.", path);
            }
            if (!TryReadFloat(rotationJson, "z", session.Rotation.Z))
            {
                return FailSession(ErrorCode::InvalidSettings, "rotation.z", "Rotation z must be a finite number.", path);
            }
        }

        const json& renderJson = root.at("renderSettings");
        if (!renderJson.is_object())
        {
            return FailSession(ErrorCode::InvalidSettings, "renderSettings", "renderSettings must be a JSON object.", path);
        }
        for (auto it = renderJson.begin(); it != renderJson.end(); ++it)
        {
            if (!IsKnownRenderKey(it.key()))
            {
                return FailSession(ErrorCode::InvalidSettings, it.key(), "Unknown render settings key.", path);
            }
        }
        for (const RenderFloatField& field : kRenderFloatFields)
        {
            if (!renderJson.contains(field.Key))
            {
                return FailSession(ErrorCode::InvalidSettings, field.Key, "Missing render settings key.", path);
            }
            if (!TryReadFloat(renderJson, field.Key, session.Render.*(field.Member)))
            {
                return FailSession(ErrorCode::InvalidSettings, field.Key, "Render float setting must be a finite number.", path);
            }
        }
        for (const char* enumKey : kRenderEnumKeys)
        {
            if (!renderJson.contains(enumKey))
            {
                return FailSession(ErrorCode::InvalidSettings, enumKey, "Missing render enum setting key.", path);
            }
        }
        int sizeModeInt = 0;
        int bloomInt = 0;
        int toneMapInt = 0;
        int outputInt = 0;
        if (!TryReadInt(renderJson, "render.starSizeMode", sizeModeInt))
        {
            return FailSession(ErrorCode::InvalidSettings, "render.starSizeMode", "render.starSizeMode must be a 32-bit integer.", path);
        }
        if (!TryReadInt(renderJson, "render.bloomMode", bloomInt))
        {
            return FailSession(ErrorCode::InvalidSettings, "render.bloomMode", "render.bloomMode must be a 32-bit integer.", path);
        }
        if (!TryReadInt(renderJson, "render.toneMapping", toneMapInt))
        {
            return FailSession(ErrorCode::InvalidSettings, "render.toneMapping", "render.toneMapping must be a 32-bit integer.", path);
        }
        if (!TryReadInt(renderJson, "render.outputTransform", outputInt))
        {
            return FailSession(ErrorCode::InvalidSettings, "render.outputTransform", "render.outputTransform must be a 32-bit integer.", path);
        }
        session.Render.SizeMode = static_cast<StarSizeMode>(sizeModeInt);
        session.Render.Bloom = static_cast<BloomMode>(bloomInt);
        session.Render.Tonemapping = static_cast<ToneMapping>(toneMapInt);
        session.Render.Output = static_cast<OutputTransform>(outputInt);

        auto recipeResult = ReadRecipeJson(root.at("recipe"), path);
        if (!recipeResult.HasValue())
        {
            return Result<SessionState>::Failure(recipeResult.Error());
        }
        session.Recipe = std::move(recipeResult).Value();

        if (session.AlgorithmVersion != session.Recipe.AlgorithmVersion)
        {
            return FailSession(ErrorCode::UnsupportedVersion, "recipe.algorithmVersion",
                               "Session algorithmVersion does not match recipe algorithm version.", path);
        }

        const ValidationReport report = SessionStateValidator::Validate(session);
        if (report.HasErrors())
        {
            Error error = report.Errors.front();
            error.Path = path;
            return Result<SessionState>::Failure(std::move(error));
        }
        return Result<SessionState>::Success(session);
    }
    catch (const nlohmann::json::exception&)
    {
        return FailSession(ErrorCode::InvalidSettings, "schemaVersion", "Malformed session JSON document.", path);
    }
}

Result<None> JsonSessionRepository::Save(
    const std::filesystem::path& path,
    const SessionState& session,
    bool overwrite) const
{
    if (path.empty())
    {
        return Result<None>::Failure(
            Error{ErrorCode::InvalidInput, "File path is empty", path});
    }

    if (GenerationDescriptorCount() != 22)
    {
        return Result<None>::Failure(
            MakeError(ErrorCode::InvalidSettings, "generation", "Expected exactly 22 generation descriptors.", path));
    }

    const ValidationReport report = SessionStateValidator::Validate(session);
    if (report.HasErrors())
    {
        Error error = report.Errors.front();
        error.Path = path;
        return Result<None>::Failure(std::move(error));
    }

    try
    {
        const auto catalogPath = PathToUtf8(session.ActiveCatalogPath);
        if (!catalogPath.has_value())
        {
            return Result<None>::Failure(
                MakeError(ErrorCode::InvalidSettings, "activeCatalogPath", "Active catalog path is not encodable UTF-8.", path));
        }

        json root;
        root["schemaVersion"] = session.SchemaVersion;
        root["algorithmVersion"] = session.AlgorithmVersion;

        json camera;
        camera["yawDegrees"] = FloatToJson(session.ViewportCamera.YawDegrees);
        camera["pitchDegrees"] = FloatToJson(session.ViewportCamera.PitchDegrees);
        camera["verticalFovDegrees"] = FloatToJson(session.ViewportCamera.VerticalFovDegrees);
        root["camera"] = std::move(camera);

        root["activeCatalogPath"] = catalogPath.value();

        json rotation;
        rotation["x"] = FloatToJson(session.Rotation.X);
        rotation["y"] = FloatToJson(session.Rotation.Y);
        rotation["z"] = FloatToJson(session.Rotation.Z);
        root["rotation"] = std::move(rotation);

        json render;
        for (const RenderFloatField& field : kRenderFloatFields)
        {
            render[field.Key] = FloatToJson(session.Render.*(field.Member));
        }
        render["render.starSizeMode"] = static_cast<int>(session.Render.SizeMode);
        render["render.bloomMode"] = static_cast<int>(session.Render.Bloom);
        render["render.toneMapping"] = static_cast<int>(session.Render.Tonemapping);
        render["render.outputTransform"] = static_cast<int>(session.Render.Output);
        root["renderSettings"] = std::move(render);

        root["recipe"] = BuildRecipeJson(session.Recipe);

        std::string text = root.dump(2);
        text.push_back('\n');
        ByteSpanOwner bytes(text.size());
        if (!text.empty())
        {
            std::memcpy(bytes.data(), text.data(), text.size());
        }
        return FileSystem_->WriteAtomic(path, bytes, overwrite);
    }
    catch (const nlohmann::json::exception&)
    {
        return Result<None>::Failure(
            MakeError(ErrorCode::InvalidSettings, "schemaVersion", "Failed to encode session JSON.", path));
    }
}
} // namespace TheStars
