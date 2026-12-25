#include "Infrastructure/Persistence/JsonSettingsRepository.h"

#include "Application/Persistence/IFileSystem.h"
#include "Application/Settings/ApplicationSettingsValidator.h"

#include <nlohmann/json.hpp>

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

constexpr const char* kAllowedRootKeys[] = {
    "schemaVersion",
    "export.faceSize",
    "export.format",
    "export.includeRecipe",
    "export.outputFolder",
    "application.vsync",
    "application.uiScale",
    "performance.gpuTimings",
    "window.clientWidth",
    "window.clientHeight",
    "window.settingsPanelWidth",
};

Error MakeError(ErrorCode code, std::string field, std::string message, const std::filesystem::path& path)
{
    Error error{code, std::move(message), path};
    error.Field = std::move(field);
    return error;
}

Result<ApplicationSettings> FailSettings(
    ErrorCode code,
    const std::string& field,
    const std::string& message,
    const std::filesystem::path& path)
{
    return Result<ApplicationSettings>::Failure(MakeError(code, field, message, path));
}

bool IsKnownRootKey(std::string_view key)
{
    for (const char* allowed : kAllowedRootKeys)
    {
        if (key == allowed)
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
} // namespace

JsonSettingsRepository::JsonSettingsRepository(IFileSystem& fileSystem) noexcept
    : FileSystem_(&fileSystem)
{
}

Result<ApplicationSettings> JsonSettingsRepository::Load(const std::filesystem::path& path) const
{
    if (path.empty())
    {
        return Result<ApplicationSettings>::Failure(
            Error{ErrorCode::InvalidInput, "File path is empty", path});
    }

    auto readResult = FileSystem_->Read(path);
    if (!readResult.HasValue())
    {
        return Result<ApplicationSettings>::Failure(readResult.Error());
    }

    const std::string text(
        reinterpret_cast<const char*>(readResult.Value().data()),
        readResult.Value().size());

    try
    {
        const json root = json::parse(text, nullptr, true, true);
        if (!root.is_object())
        {
            return FailSettings(ErrorCode::InvalidSettings, "schemaVersion", "Settings root must be a JSON object.", path);
        }

        for (auto it = root.begin(); it != root.end(); ++it)
        {
            if (!IsKnownRootKey(it.key()))
            {
                return FailSettings(ErrorCode::InvalidSettings, it.key(), "Unknown settings root key.", path);
            }
        }
        if (!root.contains("schemaVersion"))
        {
            return FailSettings(ErrorCode::InvalidSettings, "schemaVersion", "Missing required settings schemaVersion key.", path);
        }
        if (!root.at("schemaVersion").is_number_integer())
        {
            return FailSettings(ErrorCode::InvalidSettings, "schemaVersion", "schemaVersion must be an integer.", path);
        }
        if (!IsIntegerValueEqual(root.at("schemaVersion"), 1))
        {
            return FailSettings(ErrorCode::UnsupportedVersion, "schemaVersion",
                                "Unsupported settings schema version; only schema version 1 is supported.", path);
        }

        ApplicationSettings settings;
        if (root.contains("export.faceSize"))
        {
            int value = 0;
            if (!TryReadInt(root, "export.faceSize", value) || value < 0)
            {
                return FailSettings(ErrorCode::InvalidSettings, "export.faceSize", "export.faceSize must be a non-negative 32-bit integer.", path);
            }
            settings.Export.FaceSize = static_cast<std::uint32_t>(value);
        }
        if (root.contains("export.format"))
        {
            if (!TryReadInt(root, "export.format", settings.Export.Format))
            {
                return FailSettings(ErrorCode::InvalidSettings, "export.format", "export.format must be a 32-bit integer.", path);
            }
        }
        if (root.contains("export.includeRecipe"))
        {
            if (!root.at("export.includeRecipe").is_boolean())
            {
                return FailSettings(ErrorCode::InvalidSettings, "export.includeRecipe", "export.includeRecipe must be a boolean.", path);
            }
            settings.Export.IncludeRecipe = root.at("export.includeRecipe").get<bool>();
        }
        if (root.contains("export.outputFolder"))
        {
            const json& value = root.at("export.outputFolder");
            if (!value.is_string())
            {
                return FailSettings(ErrorCode::InvalidSettings, "export.outputFolder", "export.outputFolder must be a string.", path);
            }
            const auto pathValue = PathFromUtf8(value.get<std::string>());
            if (!pathValue.has_value())
            {
                return FailSettings(ErrorCode::InvalidSettings, "export.outputFolder", "export.outputFolder is not a valid UTF-8 path without NUL.", path);
            }
            settings.Export.OutputFolder = pathValue.value();
        }
        if (root.contains("application.vsync"))
        {
            if (!root.at("application.vsync").is_boolean())
            {
                return FailSettings(ErrorCode::InvalidSettings, "application.vsync", "application.vsync must be a boolean.", path);
            }
            settings.Vsync = root.at("application.vsync").get<bool>();
        }
        if (root.contains("application.uiScale"))
        {
            if (!TryReadInt(root, "application.uiScale", settings.UiScale))
            {
                return FailSettings(ErrorCode::InvalidSettings, "application.uiScale", "application.uiScale must be a 32-bit integer.", path);
            }
        }
        if (root.contains("performance.gpuTimings"))
        {
            if (!root.at("performance.gpuTimings").is_boolean())
            {
                return FailSettings(ErrorCode::InvalidSettings, "performance.gpuTimings", "performance.gpuTimings must be a boolean.", path);
            }
            settings.GpuTimings = root.at("performance.gpuTimings").get<bool>();
        }
        if (root.contains("window.clientWidth"))
        {
            if (!TryReadInt(root, "window.clientWidth", settings.Window.ClientWidth))
            {
                return FailSettings(ErrorCode::InvalidSettings, "window.clientWidth", "window.clientWidth must be a 32-bit integer.", path);
            }
        }
        if (root.contains("window.clientHeight"))
        {
            if (!TryReadInt(root, "window.clientHeight", settings.Window.ClientHeight))
            {
                return FailSettings(ErrorCode::InvalidSettings, "window.clientHeight", "window.clientHeight must be a 32-bit integer.", path);
            }
        }
        if (root.contains("window.settingsPanelWidth"))
        {
            if (!TryReadInt(root, "window.settingsPanelWidth", settings.Window.SettingsPanelWidth))
            {
                return FailSettings(ErrorCode::InvalidSettings, "window.settingsPanelWidth", "window.settingsPanelWidth must be a 32-bit integer.", path);
            }
        }

        const ValidationReport report = ApplicationSettingsValidator::Validate(settings);
        if (report.HasErrors())
        {
            Error error = report.Errors.front();
            error.Path = path;
            return Result<ApplicationSettings>::Failure(std::move(error));
        }
        return Result<ApplicationSettings>::Success(settings);
    }
    catch (const nlohmann::json::exception&)
    {
        return FailSettings(ErrorCode::InvalidSettings, "schemaVersion", "Malformed settings JSON document.", path);
    }
}

Result<None> JsonSettingsRepository::Save(
    const std::filesystem::path& path,
    const ApplicationSettings& settings,
    bool overwrite) const
{
    if (path.empty())
    {
        return Result<None>::Failure(
            Error{ErrorCode::InvalidInput, "File path is empty", path});
    }

    const ValidationReport report = ApplicationSettingsValidator::Validate(settings);
    if (report.HasErrors())
    {
        Error error = report.Errors.front();
        error.Path = path;
        return Result<None>::Failure(std::move(error));
    }

    try
    {
        const auto outputFolder = PathToUtf8(settings.Export.OutputFolder);
        if (!outputFolder.has_value())
        {
            return Result<None>::Failure(
                MakeError(ErrorCode::InvalidSettings, "export.outputFolder", "Export output folder is not encodable UTF-8.", path));
        }

        json root;
        root["schemaVersion"] = settings.SchemaVersion;
        root["export.faceSize"] = settings.Export.FaceSize;
        root["export.format"] = settings.Export.Format;
        root["export.includeRecipe"] = settings.Export.IncludeRecipe;
        root["export.outputFolder"] = outputFolder.value();
        root["application.vsync"] = settings.Vsync;
        root["application.uiScale"] = settings.UiScale;
        root["performance.gpuTimings"] = settings.GpuTimings;
        root["window.clientWidth"] = settings.Window.ClientWidth;
        root["window.clientHeight"] = settings.Window.ClientHeight;
        root["window.settingsPanelWidth"] = settings.Window.SettingsPanelWidth;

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
            MakeError(ErrorCode::InvalidSettings, "schemaVersion", "Failed to encode settings JSON.", path));
    }
}
} // namespace TheStars
